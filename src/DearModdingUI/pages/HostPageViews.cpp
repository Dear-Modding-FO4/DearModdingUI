#include <DearModdingUI/pages/HostPageViews.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Faq.h>
#include <DearModdingUI/pages/Changelog.h>
#include <DearModdingUI/pages/Health.h>
#include <DearModdingUI/pages/Home.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/settings/HostSettingsView.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <DearModdingUI/controls/LinkRow.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/controls/FieldRow.h>
#include <DearModdingUI/controls/Section.h>
#include <DearModdingUI/host/Status.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/Theme.h>

#include <Support/Revision.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <format>
#include <optional>
#include <ranges>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		[[nodiscard]] Support::Message ModCount(uint64_t a_count)
		{
			return Support::Message::Plural({ "$DMUI_Count_Mods", "{} mod", "{} mods" }, a_count, a_count);
		}

		[[nodiscard]] Support::Message PageCount(uint64_t a_count)
		{
			return Support::Message::Plural({ "$DMUI_Count_Pages", "{} page", "{} pages" }, a_count, a_count);
		}

		[[nodiscard]] Support::Message ActionCount(uint64_t a_count)
		{
			return Support::Message::Plural({ "$DMUI_Count_Actions", "{} action", "{} actions" }, a_count, a_count);
		}

		// Sections directly under a page's title sit flush with it.
		[[nodiscard]] std::optional<size_t> DrawPageTitle(
			const TitleRowOptions& a_options) noexcept
		{
			const auto pressed = DrawTitleRow(a_options);
			MarkSectionContentStart();
			return pressed;
		}

		template <class DrawValue>
		void DrawHostDetailRow(
			const char* a_id,
			const char* a_label,
			const char* a_description,
			DrawValue&& a_drawValue) noexcept
		{
			if (!FieldRow::Begin({ .id = a_id, .label = a_label, .help = a_description }))
				return;
			a_drawValue();
			(void)FieldRow::End();
		}

		[[nodiscard]] constexpr bool NeedsAttention(DMUI_Severity a_severity) noexcept
		{
			return a_severity == DMUI_SEVERITY_WARNING ||
				a_severity == DMUI_SEVERITY_ERROR;
		}

		[[nodiscard]] size_t CountClientsNeedingAttention(
			const std::vector<RegisteredClient>& a_clients,
			std::span<const ClientStatus> a_statuses,
			std::span<const ClientDiagnosticSnapshot> a_diagnostics) noexcept
		{
			const auto reportedProblems = [&](DMUI_ClientHandle a_client) {
				const auto reported = std::ranges::find(
					a_diagnostics, a_client, &ClientDiagnosticSnapshot::client);
				return reported == a_diagnostics.end() ?
					std::ptrdiff_t{} :
					std::ranges::count_if(
						reported->records, &NeedsAttention, &ClientDiagnosticRecord::severity);
			};
			const auto registered = std::ranges::count_if(
				a_clients,
				[&](const RegisteredClient& a_client) {
					return NeedsAttention(EffectiveClientStatusSeverity(
							a_client.callbackFailed,
							FindClientStatus(a_statuses, a_client.handle))) ||
						reportedProblems(a_client.handle) != 0;
				});
			// Refused mods share the invalid handle, with one record each.
			return static_cast<size_t>(
				registered + reportedProblems(DMUI_INVALID_CLIENT_HANDLE));
		}

		// Transient statuses expire by the second.
		struct HostPageInputs
		{
			HostStateRevision host;
			uint64_t health{};
			uint64_t settings{};
			int64_t second{};

			[[nodiscard]] bool operator==(const HostPageInputs&) const noexcept = default;
		};

		[[nodiscard]] HostPageInputs CurrentHostPageInputs() noexcept
		{
			return {
				CurrentHostStateRevision(),
				HostSubsystemHealthRegistry().Revision(),
				HostSettings::Revision(),
				std::chrono::duration_cast<std::chrono::seconds>(
					std::chrono::steady_clock::now().time_since_epoch()).count()
			};
		}

		struct HomeModel
		{
			std::string registry;
			std::string summary;
			DMUI_Severity severity{ DMUI_SEVERITY_INFO };
			std::vector<HomeFaqEntry> faq;
			// Views into faq; the model rebuilds in place.
			std::vector<FaqRowEntry> faqRows;
		};

		void BuildHome(HomeModel& a_model)
		{
			const auto& clients = RegisteredClients();
			const auto statuses =
				RollupClientStatuses(CurrentClientStatuses());
			const auto health = HostSubsystemHealthRegistry().Snapshots();
			const auto attention =
				CountClientsNeedingAttention(
					clients, statuses, CurrentClientDiagnostics());
			a_model.registry = Localization::Render(Support::Message::Join(
				{ ModCount(clients.size()),
					PageCount(OrderedPages().size()),
					ActionCount(OrderedActions().size()) },
				Support::kDetailSeparator));
			a_model.summary = BuildHomeHealthSummary(health, attention);
			a_model.severity = HealthStatusSeverity(
				HomeHealthSeverity(health, attention));
			a_model.faq = BuildHomeFaq(
				FormatHotkeyChord(HostSettings::Current().menuToggleKey));
			a_model.faqRows.clear();
			for (const auto& entry : a_model.faq)
				a_model.faqRows.push_back({ entry.question, entry.answer });
		}

		[[nodiscard]] const std::vector<LinkRowEntry>& HomeQuickLinkRows()
		{
			static const auto rows = [] {
				std::vector<LinkRowEntry> result;
				for (const auto& link : HomeQuickLinks())
				{
					result.push_back({
						link.label,
						{
							DMUI_EXTERNAL_TARGET_URI,
							std::string{ link.url }
						},
						link.note,
						FindPhosphorSlugGlyphOrZero(link.iconName),
						link.enabled,
						DMUI_LINK_ACTION_COPY_TARGET
					});
				}
				return result;
			}();
			return rows;
		}

		[[nodiscard]] std::optional<HostPageKind> DrawHome() noexcept
		{
			std::optional<HostPageKind> opened;
			static Support::Derived<HostPageInputs, HomeModel> cache;
			const auto& model = cache.Get(CurrentHostPageInputs(), &BuildHome);
			(void)DrawPageTitle({
				.title = HostPageName(HostPageKind::kHome),
				.titleScale = Theme::kFeatureTitleScale,
				.summary = HostPageSummary(HostPageKind::kHome)
			});

			{
				const SectionScope section{ {
					.id = "About",
					.title = Localization::Text("$DMUI_Home_AboutHeader", "About"),
					.glyph = FindPhosphorSlugGlyphOrZero("info")
				} };
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				ImGui::TextWrapped("%s", HomeAboutText().data());
			}
			{
				const SectionScope section{ {
					.id = "Overview",
					.title = Localization::Text("$DMUI_Home_OverviewHeader", "Overview"),
					.glyph = FindPhosphorSlugGlyphOrZero(kHostHomePage.iconName)
				} };
				char identity[128]{};
				std::snprintf(
					identity,
					sizeof(identity),
					"%.*s %.*s",
					static_cast<int>(kHostDisplayName.size()),
					kHostDisplayName.data(),
					static_cast<int>(kHostVersion.size()),
					kHostVersion.data());
				DrawBulletText(identity);
				DrawBulletText(model.registry.c_str());
				ImGui::PushStyleColor(ImGuiCol_Text, Theme::StatusTextColor(model.severity));
				DrawBulletText(model.summary.c_str());
				ImGui::PopStyleColor();
			}
			{
				const SectionScope section{ {
					.id = "QuickLinks",
					.title = Localization::Text("$DMUI_Home_QuickLinksHeader", "Quick Links"),
					.glyph = FindPhosphorSlugGlyphOrZero("link")
				} };
				// One column of the row, so the links share the rest evenly.
				const auto& links = HomeQuickLinkRows();
				const auto gap = ImGui::GetStyle().ItemSpacing.x;
				const auto columns = static_cast<float>(links.size() + 1);
				if (DrawButton({
						.id = "Changelog",
						.label = Localization::Text("$DMUI_Home_WhatsNew", "What's new"),
						.glyph = FindPhosphorSlugGlyphOrZero(kHostChangelogPage.iconName),
						.width = (ImGui::GetContentRegionAvail().x - gap * (columns - 1.0f)) / columns
					}))
					opened = HostPageKind::kChangelog;
				ImGui::SameLine();
				(void)DrawLinkRow("##DearModdingUI.HomeQuickLinks", links);
			}
			const SectionScope section{ {
				.id = "Faq",
				.title = Localization::Text("$DMUI_Home_FaqHeader", "FAQ"),
				.glyph = PhosphorGlyph::kQuestion
			} };
			DrawFaq("##DearModdingUI.HomeFaq", model.faqRows);
			return opened;
		}

		struct HealthSubsystemView
		{
			std::string id;
			HealthSubsystemRow row;
		};

		struct HealthClientView
		{
			const RegisteredClient* client{};
			std::string id;
			std::string description;
			std::string status;
			DMUI_Severity severity{ DMUI_SEVERITY_INFO };
		};

		struct HealthClientGroup
		{
			std::string heading;
			char32_t glyph{};
			std::vector<HealthClientView> clients;
		};

		struct HealthModel
		{
			std::vector<HealthSubsystemView> subsystems;
			std::vector<HealthClientGroup> clientGroups;
			std::vector<HealthDiagnosticSection> diagnostics;
		};

		void BuildHealth(HealthModel& a_model)
		{
			const auto& clients = RegisteredClients();
			const auto& pages = OrderedPages();
			const auto& actions = OrderedActions();
			const auto statuses =
				RollupClientStatuses(CurrentClientStatuses());

			a_model.subsystems.clear();
			for (auto& row : BuildHealthSubsystemRows(
					HostSubsystemHealthRegistry().Snapshots()))
			{
				auto id = "Subsystem/" + row.identity;
				a_model.subsystems.push_back({ std::move(id), std::move(row) });
			}

			a_model.clientGroups.clear();
			for (auto& section : BuildHealthClientSections(clients))
			{
				auto& group = a_model.clientGroups.emplace_back(
					std::move(section.heading), section.glyph);
				for (const auto* client : section.clients)
				{
					const auto* status = FindClientStatus(statuses, client->handle);
					const auto actionCount = static_cast<uint64_t>(
						std::ranges::count(actions, client->handle, &RegisteredAction::client));
					group.clients.push_back({
						client,
						"Client/" + client->id,
						Localization::Render(Support::Message::Join(
							{ Support::Message::Text(std::format(
									"v{}.{}",
									client->version >> 16,
									client->version & 0xFFFFu)),
								PageCount(static_cast<uint64_t>(
									std::ranges::count(pages, client->handle, &RegisteredPage::client))),
								actionCount != 0 ? ActionCount(actionCount) : Support::Message{} },
							Support::kDetailSeparator)),
						std::string{ ClientStatusLabel(client->callbackFailed, status) },
						EffectiveClientStatusSeverity(client->callbackFailed, status)
					});
				}
			}

			a_model.diagnostics =
				BuildHealthDiagnosticSections(clients, CurrentClientDiagnostics());
		}

		void CopyHealthReport()
		{
			const auto report = BuildHealthDiagnosticsReport(
				kHostDisplayName,
				kHostVersion,
				HostSubsystemHealthRegistry().Snapshots(),
				RegisteredClients(),
				RollupClientStatuses(CurrentClientStatuses()),
				CurrentClientDiagnostics());
			ImGui::SetClipboardText(report.c_str());
		}

		void DrawHealthProblems(
			std::span<const HealthDiagnosticSection> a_sections,
			HostPageViewState& a_state) noexcept
		{
			const SectionScope problems{ {
				.id = "Problems",
				.title = Localization::Text(
					"$DMUI_Health_ReportedProblemsHeader", "Reported problems"),
				.glyph = FindPhosphorSlugGlyphOrZero("warning-circle")
			} };
			if (a_sections.empty())
			{
				DrawBulletText(Localization::Text(
				"$DMUI_Health_NoDiagnostics",
				"No client diagnostics have been reported."));
				return;
			}
			ImGui::Indent();
			for (const auto& section : a_sections)
			{
				auto expanded = a_state.diagnosticExpansion.try_emplace(
					section.clientId,
					false).first;
				const auto textColor = ImGui::GetColorU32(ImGuiCol_Text);
				{
					const Theme::FontGuard font{ Theme::FontRole::kBody };
					(void)DrawSelectableRow({
						.id = section.clientId.c_str(),
						.label = section.disclosureLabel.c_str(),
						.expanded = &expanded->second,
						.textColor = textColor,
						.hoveredTextColor = textColor
					});
				}
				if (!expanded->second)
					continue;
				ImGui::Indent();
				ImGui::PushID(section.clientId.c_str());
				for (size_t index = 0; index < section.rows.size(); ++index)
				{
					const auto& row = section.rows[index];
					char id[32]{};
					std::snprintf(id, sizeof(id), "Diagnostic/%zu", index);
					DrawHostDetailRow(
						id,
						row.summary.c_str(),
						row.description.c_str(),
						[&]() noexcept {
							ImGui::TextColored(
								Theme::StatusTextColor(row.severity),
								"%s",
								row.occurrenceLabel.c_str());
						});
				}
				if (!section.droppedReportLabel.empty())
					ImGui::TextDisabled(
						"%s",
						section.droppedReportLabel.c_str());
				ImGui::PopID();
				ImGui::Unindent();
				ImGui::Spacing();
			}
			ImGui::Unindent();
		}

		void DrawHealth(HostPageViewState& a_state) noexcept
		{
			static Support::Derived<HostPageInputs, HealthModel> cache;
			const auto& model = cache.Get(CurrentHostPageInputs(), &BuildHealth);
			constexpr auto extentPolicy =
				TitleRowButtonExtentPolicy::kTitleBar;
			const auto extent = ResolveTitleRowButtonExtent(
				extentPolicy,
				ImGui::GetFontSize(),
				TitleBarButtonPadding());
			const std::array buttons{
				TitleRowButton{
					"##DearModdingUI.CopyHealthReport",
					extent,
					PhosphorGlyph::kClipboardText,
					Localization::Text("$DMUI_Health_CopyReport", "Copy report"),
					Localization::Text(
						"$DMUI_Health_CopyReportTooltip",
						"Copy a diagnostics report to the clipboard.")
				}
			};
			if (DrawPageTitle({
					.title = HostPageName(HostPageKind::kHealth),
					.titleScale = Theme::kFeatureTitleScale,
					.buttons = buttons,
					.buttonExtentPolicy = extentPolicy,
					.summary = HostPageSummary(HostPageKind::kHealth)
				}))
				CopyHealthReport();

			DrawHealthProblems(model.diagnostics, a_state);
			{
				const SectionScope subsystems{ {
					.id = "Subsystems",
					.title = Localization::Text(
						"$DMUI_Health_HostSubsystemsHeader", "Host subsystems"),
					.glyph = FindPhosphorSlugGlyphOrZero(kHostHealthPage.iconName)
				} };
				if (model.subsystems.empty())
					DrawBulletText(Localization::Text(
						"$DMUI_Health_NoSubsystemObservations",
						"No host subsystem observations are available."));
				else
				{
					for (const auto& subsystem : model.subsystems)
					{
						DrawHostDetailRow(
							subsystem.id.c_str(),
							subsystem.row.displayName.c_str(),
							subsystem.row.reason.c_str(),
							[&]() noexcept {
								ImGui::TextColored(
									Theme::StatusTextColor(
										HealthStatusSeverity(subsystem.row.severity)),
									"%s",
									subsystem.row.stateLabel.c_str());
							});
					}
				}
			}

			for (size_t sectionIndex = 0;
				sectionIndex < model.clientGroups.size();
				++sectionIndex)
			{
				const auto& section = model.clientGroups[sectionIndex];
				const SectionScope group{ {
					.id = section.heading.c_str(),
					.title = section.heading.c_str(),
					.glyph = section.glyph
				} };
				if (section.clients.empty())
				{
					DrawBulletText(Localization::Text(
					"$DMUI_Health_NoClientMods",
					"No client mods registered this session."));
					continue;
				}
				ImGui::PushID(static_cast<int>(sectionIndex));
				for (const auto& row : section.clients)
				{
					DrawHostDetailRow(
						row.id.c_str(),
						row.client->displayName.c_str(),
						row.description.c_str(),
						[&]() noexcept {
							ImGui::TextColored(
								Theme::StatusTextColor(row.severity),
								"%s",
								row.status.c_str());
						});
				}
				ImGui::PopID();
			}
		}

		void DrawSettings() noexcept
		{
			constexpr auto extentPolicy =
				TitleRowButtonExtentPolicy::kTitleBar;
			const auto extent = ResolveTitleRowButtonExtent(
				extentPolicy,
				ImGui::GetFontSize(),
				TitleBarButtonPadding());
			const auto* label = Localization::Text(kSettingsResetText);
			const std::array buttons{
				TitleRowButton{
					"##DearModdingUI.HostSettingsResetButton",
					ResetButtonWidth(label, extent),
					HasIconGlyph(kResetGlyph) ? kResetGlyph : char32_t{},
					label,
					Localization::Text(
						"$DMUI_Pages_SettingsResetTooltip",
						"Reset every setting on this page to its default."),
					HostSettings::Current() != DefaultHostInterfaceSettings() }
			};
			const auto pressed = DrawPageTitle({
				.title = HostPageName(HostPageKind::kSettings),
				.titleScale = Theme::kFeatureTitleScale,
				.buttons = buttons,
				.buttonExtentPolicy = extentPolicy,
				.summary = HostPageSummary(HostPageKind::kSettings)
			});
			DrawHostSettingsControls(pressed.has_value());
		}

		void DrawChangelog() noexcept
		{
			(void)DrawPageTitle({
				.title = HostPageName(HostPageKind::kChangelog),
				.titleScale = Theme::kFeatureTitleScale,
				.summary = HostPageSummary(HostPageKind::kChangelog)
			});
			DrawChangelogReleases();
		}
	}

	std::optional<HostPageKind> DrawHostPage(
		HostPageKind a_page,
		HostPageViewState& a_state) noexcept
	{
		switch (a_page)
		{
		case HostPageKind::kHealth:
			DrawHealth(a_state);
			break;
		case HostPageKind::kSettings:
			DrawSettings();
			break;
		case HostPageKind::kChangelog:
			DrawChangelog();
			break;
		default:
			return DrawHome();
		}
		return std::nullopt;
	}
}
