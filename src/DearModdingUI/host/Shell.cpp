#include <DearModdingUI/host/Shell.h>

#include <DearModdingUI/presentation/BackgroundBlur.h>
#include <DearModdingUI/presentation/Logo.h>
#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/FieldRow.h>
#include <DearModdingUI/controls/KeyHints.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/controls/PaneFrame.h>
#include <DearModdingUI/controls/TabStrip.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/presentation/IconGlyphs.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/host/FieldRegistry.h>
#include <DearModdingUI/host/PageFilter.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/navigation/NavigationController.h>
#include <DearModdingUI/host/Status.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/TextShadow.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/presentation/VisualDecisions.h>
#include <DearModdingUI/navigation/CommandPalette.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/pages/HostPageViews.h>
#include <DearModdingUI/controls/ChromeGeometry.h>
#include <Support/CaseFold.h>
#include <DearModdingUI/navigation/SidebarView.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		constexpr Support::Phrase kCloseText{ "$DMUI_Shell_Close", "Close" };
		constexpr float kDefaultWindowFraction{ 0.90f };

		[[nodiscard]] std::string StatusDetailsPopupId()
		{
			return std::format(
				"{}###DearModdingUIStatusDetails",
				Localization::Text(
					"$DMUI_Shell_StatusDetailsTitle",
					"Status details"));
		}

		struct ShellState : ClientSelectionState
		{
			SidebarViewState sidebar;
			CommandPaletteState palette;
			HostPageViewState hostPages;
			std::optional<StatusMessage> statusDetails;
			// Every page shares one content window, so a new page must not inherit the previous scroll.
			bool resetContentScroll{};
			SidebarLayoutKind sidebarLayout{ DEFAULT_SIDEBAR_LAYOUT };
#if defined(DMUI_PREVIEW)
			std::optional<SidebarLayoutKind> previewSidebarLayoutOverride;
#endif
		};

		[[nodiscard]] ShellState& State() noexcept
		{
			static ShellState state;
			return state;
		}

#if defined(DMUI_PREVIEW)
		std::optional<float> s_previewContentScrollY;
#endif

		[[nodiscard]] NavigationResult ApplyShellNavigationRequest(
			const NavigationModel& a_model,
			const NavigationRequest& a_request,
			ShellState& a_state)
		{
			auto result = ApplyNavigationRequest(
				a_model,
				a_request,
				a_state);
			if (!result.accepted)
			{
				(void)SetHostStatus(
					DMUI_SEVERITY_WARNING,
					Localization::Text(
						"$DMUI_Shell_NavigationRejected",
						"Navigation request was rejected."));
				return result;
			}
			HostSettings::SetPageActive(
				result.hostPage == HostPageKind::kSettings);
			a_state.resetContentScroll |= result.selectionChanged;
			RevealSidebarSelection(
				a_state.sidebarLayout,
				a_model,
				a_state,
				a_state.sidebar);
			return result;
		}

		void NavigateToHostPage(
			HostPageKind a_page,
			ShellState& a_state) noexcept
		{
			(void)ApplyShellNavigationRequest(
				Navigation(),
				NavigationRequest::Host(a_page),
				a_state);
		}

#if defined(DMUI_PREVIEW)
		void ApplyPreviewExpandedClients(
			const NavigationModel& a_model,
			ShellState& a_state)
		{
			if (!a_state.sidebar.previewExpandedClients)
				return;
			for (const auto& client : a_model.clients)
			{
				a_state.sidebar.modExpansion[client.id] =
					std::ranges::find(
						*a_state.sidebar.previewExpandedClients,
						client.id) !=
					a_state.sidebar.previewExpandedClients->end();
			}
			if (a_state.sidebarLayout == SidebarLayoutKind::DrillDown)
			{
				if (a_state.sidebar.previewExpandedClients->empty())
				a_state.sidebar.drillDown = {};
				else if (const auto client = std::ranges::find(
						a_model.clients,
						a_state.sidebar.previewExpandedClients->front(),
						&NavigationClient::id);
					client != a_model.clients.end())
				{
					(void)ApplyShellNavigationRequest(
						a_model,
						NavigationRequest::Client(client->handle),
						a_state);
				}
			}
			a_state.sidebar.previewExpandedClients.reset();
		}
#endif

		struct ActionButtons
		{
			std::vector<TitleRowButton> buttons;
			std::vector<DMUI_ActionHandle> handles;

			void Add(float a_extent, const auto& a_shown)
			{
				for (const auto& action : OrderedActions())
				{
					if (!a_shown(action))
						continue;
					const auto glyph = action.iconSelection.GlyphOr({});
					const auto hasGlyph = HasIconGlyph(glyph);
					const auto* const label = action.displayLabel.c_str();
					buttons.push_back({
						action.id.c_str(),
						ActionButtonWidth(
							hasGlyph,
							ImGui::CalcTextSize(label).x,
							a_extent,
							ImGui::GetStyle().FramePadding.x),
						hasGlyph ? glyph : char32_t{},
						label,
						action.callbackFailed ?
							Localization::Text(
								"$DMUI_Shell_ActionFailedTooltip",
								"Action disabled after its callback failed.") :
							action.tooltip.empty() ? label : action.tooltip.c_str(),
						!action.callbackFailed && action.enabled
					});
					handles.push_back(action.handle);
				}
			}
		};

		void OpenModsTab(const NavigationModel& a_model, ShellState& a_state) noexcept
		{
			const auto page = a_state.recentPages.empty() ?
				a_model.FirstPage() : a_state.recentPages.front();
			if (page != DMUI_INVALID_PAGE_HANDLE)
				(void)ApplyShellNavigationRequest(
					a_model, NavigationRequest::Page(page), a_state);
		}

		// The line under the tabs, which rises around the open one.
		void DrawTabLine(const ImRect& a_open, float a_minX, float a_maxX, float a_y) noexcept
		{
			auto* list = ImGui::GetWindowDrawList();
			const auto color = ImGui::GetColorU32(ImGuiCol_Text);
			const auto thickness = SeparatorThickness(Theme::kChromeSeparatorThickness);
			const auto height = a_open.GetHeight();
			const auto lip = height * 0.26f;
			const auto top = a_open.Min.y + height * 0.3f;
			const auto side = [&](float a_end, float a_tab, float a_inward) {
				const std::array points{
					ImVec2{ a_end, a_y + lip }, ImVec2{ a_end, a_y }, ImVec2{ a_tab, a_y },
					ImVec2{ a_tab, top }, ImVec2{ a_tab + a_inward, top }
				};
				list->AddPolyline(points.data(), static_cast<int>(points.size()), color, thickness);
			};
			const auto gap = height * 0.42f;
			side(a_minX, a_open.Min.x - gap, lip);
			side(a_maxX, a_open.Max.x + gap, -lip);
		}

		// The pages of the open mod, with the open one under the Mods tab.
		void DrawTitlePages(
			const NavigationModel& a_model,
			ShellState& a_state,
			const TabStripOptions& a_options) noexcept
		{
			const auto* client = a_model.FindClient(a_state.activeClient);
			if (!client)
				return;
			std::vector<std::string> labels;
			std::vector<DMUI_PageHandle> pages;
			for (const auto& category : client->categories)
				for (const auto& page : category.pages)
				{
					labels.push_back(Support::UpperCase(page.displayName));
					pages.push_back(page.handle);
				}
			std::vector<Segment> tabs;
			for (const auto& label : labels)
				tabs.push_back({ .label = label.c_str() });
			const auto open = std::ranges::find(pages, a_state.activePage);
			const auto strip = DrawTabStrip("ModPages", tabs,
				static_cast<size_t>(open - pages.begin()), a_options);
			if (strip.pressed)
				(void)ApplyShellNavigationRequest(
					a_model, NavigationRequest::Page(pages[*strip.pressed]), a_state);
		}

		// The host pages and the mods as tabs in place of the title row's text.
		[[nodiscard]] std::optional<size_t> DrawTitleTabs(
			const NavigationModel& a_model,
			ShellState& a_state,
			const TitleRowOptions& a_row) noexcept
		{
			const auto origin = ImGui::GetCursorScreenPos();
			const auto width = ImGui::GetContentRegionAvail().x;
			float buttonsWidth{};
			for (const auto& button : a_row.buttons)
				buttonsWidth += button.width + ImGui::GetStyle().ItemSpacing.x;
			std::vector<std::string> labels;
			for (const auto& page : kHostTabPages)
				labels.push_back(Support::UpperCase(HostPageName(page.kind)));
			labels.push_back(Support::UpperCase(Localization::Text("$DMUI_Nav_Mods", "Mods")));
			std::vector<Segment> tabs;
			for (const auto& label : labels)
				tabs.push_back({ .label = label.c_str() });
			const auto* hostPage = a_state.activeHostPage ?
				FindHostNavigationPage(*a_state.activeHostPage) : nullptr;
			const auto open = hostPage ? static_cast<size_t>(std::ranges::find(
				kHostTabPages, hostPage->tab, &HostNavigationPage::kind) - kHostTabPages.begin()) :
				kHostTabPages.size();

			constexpr auto kTabScale = 1.25f;
			const auto tabHeight = Theme::FontSize(Theme::FontRole::kTitle) * kTabScale;
			const auto pageHeight = Theme::FontSize(Theme::FontRole::kBody) * 1.1f;
			const auto lineY = ImFloor(origin.y + tabHeight * 1.28f);
			const auto pagesY = lineY + tabHeight * 0.24f;
			const auto bottom = pagesY + pageHeight + ImGui::GetStyle().ItemSpacing.y;

			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{});
			ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
			const auto visible = ImGui::BeginChild("##DearModdingTitleTabs",
				{ width, bottom - origin.y }, ImGuiChildFlags_None,
				ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
			ImGui::PopStyleVar(2);
			std::optional<size_t> pressed;
			if (visible)
			{
				ControllerNavigation::BeginPane(ControllerNavigation::Pane::kHeader);
				// Inside the child, which would keep the pointer from buttons behind it.
				pressed = DrawTitleRow(a_row);
				TabStripResult strip;
				{
					const Theme::FontGuard font{ Theme::FontRole::kTitle, kTabScale };
					// Centered in the window, but never under the buttons.
					strip = DrawTabStrip("HostTabs", tabs, open, {
						.origin = { origin.x + buttonsWidth, origin.y },
						.width = width - buttonsWidth * 2.0f,
						.gap = tabHeight * 1.5f });
				}
				DrawTabLine(strip.open, origin.x, origin.x + width - 1.0f, lineY);
				if (!hostPage)
				{
					const Theme::FontGuard font{ Theme::FontRole::kHeading, 1.1f };
					DrawTitlePages(a_model, a_state, {
						.origin = { origin.x, pagesY },
						.width = width,
						.gap = pageHeight * 0.7f,
						.anchorX = strip.open.GetCenter().x,
						.restColor = ImGuiCol_TextDisabled });
				}
				if (strip.pressed && *strip.pressed < kHostTabPages.size())
					NavigateToHostPage(kHostTabPages[*strip.pressed].kind, a_state);
				else if (strip.pressed && hostPage)
					OpenModsTab(a_model, a_state);
			}
			ImGui::EndChild();
			return pressed;
		}

		[[nodiscard]] bool DrawHeader(
			const NavigationModel& a_model,
			ShellState& a_state,
			bool a_drawClose) noexcept
		{
			const auto& shape = Theme::ActiveLook().shape;
			const auto titleTabs = shape.titleTabs;
			const auto plain = titleTabs || shape.framedPanes;
			const auto* client = a_model.FindClient(a_state.activeClient);
			const auto* hostPage = a_state.activeHostPage ?
				FindHostNavigationPage(*a_state.activeHostPage) :
				nullptr;
			std::string breadcrumb{ kHostDisplayName };
			if (plain)
				breadcrumb = titleTabs ? std::string{} : Support::UpperCase(kHostDisplayName);
			else if (hostPage)
				breadcrumb.append(kPathSeparator).append(HostPageName(hostPage->kind));
			else if (client)
				breadcrumb.append(kPathSeparator).append(client->displayName);
			constexpr auto extentPolicy =
				TitleRowButtonExtentPolicy::kHostChrome;
			const auto extent = ResolveTitleRowButtonExtent(
				extentPolicy,
				ImGui::GetFontSize(),
				TitleBarButtonPadding());
			const auto hasGlyph = HasIconGlyph(PhosphorGlyph::kX);
			const auto* const closeLabel = Localization::Text(kCloseText);
			const TitleRowButton closeButton{
				"##DearModdingUI.HostCloseButton",
				ActionButtonWidth(
					hasGlyph,
					ImGui::CalcTextSize(closeLabel).x,
					extent,
					ImGui::GetStyle().FramePadding.x),
				hasGlyph ? PhosphorGlyph::kX : char32_t{},
				closeLabel,
				Localization::Text("$DMUI_Shell_CloseMenu", "Close menu")
			};
			ActionButtons actions;
			if (client && !hostPage)
				actions.Add(extent, [&](const RegisteredAction& a_action) {
					return a_action.titleBar && a_action.client == client->handle;
				});
			if (a_drawClose)
				actions.buttons.push_back(closeButton);
			const TitleRowOptions row{
				.title = breadcrumb.c_str(),
				.titleScale = Theme::kHeaderFallbackTextScale,
				.buttons = actions.buttons,
				.buttonExtentPolicy = extentPolicy,
				.ruleWeight = plain ? 0.0f : Theme::kChromeSeparatorThickness,
				.drawLeadingMark = plain ? nullptr : +[](ImDrawList* a_drawList, ImVec2 a_center,
					float a_radius) noexcept {
					LogoColors colors;
					if (HostSettings::EffectivePreview().logoColors == LogoColorMode::kAccent)
					{
						const auto accent = ImGui::GetColorU32(Theme::colors::Accent());
						colors = { accent, accent, accent, accent };
					}
					DrawLogo(a_drawList, a_center, a_radius * 0.85f, colors);
				}
			};
			const auto pressed = titleTabs ?
				DrawTitleTabs(a_model, a_state, row) : DrawTitleRow(row);
			if (!pressed)
				return false;
			if (*pressed == actions.handles.size())
				return true;
			PressAction(actions.handles[*pressed]);
			return false;
		}

		void DrawFailure(const NavigationPage& a_page) noexcept
		{
			{
				const Theme::FontGuard font{ Theme::FontRole::kHeading };
				const auto title = Localization::Format(
					"$DMUI_Shell_PageFailedTitle",
					"{} could not be displayed",
					a_page.displayName);
				ImGui::TextColored(
					Theme::StatusTextColor(DMUI_SEVERITY_ERROR),
					"%s",
					title.c_str());
			}
			ImGui::Spacing();
			ImGui::TextWrapped(
				"%s",
				Localization::Text(
					"$DMUI_Shell_PageFailedBody",
					"The mod's page callback failed and has been disabled for "
					"this session. Other pages remain available."));
		}

		void DrawPageHeader(const NavigationPage& a_page) noexcept
		{
			constexpr auto extentPolicy =
				TitleRowButtonExtentPolicy::kTitleBar;
			const auto extent = ResolveTitleRowButtonExtent(
				extentPolicy,
				ImGui::GetFontSize(),
				TitleBarButtonPadding());
			ActionButtons actions;
			actions.Add(extent, [&](const RegisteredAction& a_action) {
				return a_action.page == a_page.handle;
			});
			const auto pinned = std::ranges::contains(HostSettings::PinnedPages(), a_page.key);
			const auto* const pinLabel = pinned ?
				Localization::Text("$DMUI_Shell_UnpinPage", "Unpin") :
				Localization::Text("$DMUI_Shell_PinPage", "Pin to the top of the sidebar");
			const auto pinGlyph = FindPhosphorSlugGlyphOrZero("push-pin");
			actions.buttons.push_back({
				.id = "##DearModdingUI.PinPage",
				.width = ActionButtonWidth(
					HasIconGlyph(pinGlyph),
					ImGui::CalcTextSize(pinLabel).x,
					extent,
					ImGui::GetStyle().FramePadding.x),
				.glyph = pinGlyph,
				.fallbackLabel = pinLabel,
				.tooltip = pinLabel,
				.active = pinned
			});
			const auto pressed = DrawTitleRow({
				.title = a_page.displayName.c_str(),
				.titleScale = Theme::kFeatureTitleScale,
				.buttons = actions.buttons,
				.buttonExtentPolicy = extentPolicy,
				.summary = a_page.summary.empty() ?
					nullptr :
					a_page.summary.c_str()
			});
			if (!pressed)
				return;
			if (*pressed == actions.handles.size())
				HostSettings::SetPagePinned(a_page.key, !pinned);
			else
				PressAction(actions.handles[*pressed]);
		}

		void DrawPageContent(
			const NavigationModel& a_model,
			ShellState& a_state) noexcept
		{
			if (a_state.activeHostPage)
			{
				const Motion::FadeScope fade{
					ImGui::GetID(HostPageName(*a_state.activeHostPage)), Motion::kPageSeconds
				};
				if (const auto opened = DrawHostPage(*a_state.activeHostPage, a_state.hostPages))
					NavigateToHostPage(*opened, a_state);
				return;
			}
			const auto* page = a_model.FindPage(a_state.activePage);
			if (!page)
			{
				ImGui::TextDisabled(
					"%s",
					Localization::Text(
						"$DMUI_Shell_SelectPage",
						"Please select a page from the left."));
				return;
			}
			const Motion::FadeScope fade{
				ImGui::GetID(static_cast<int>(page->handle)), Motion::kPageSeconds
			};
			DrawPageHeader(*page);
			const auto presentation =
				DecidePagePresentation(page, PageFailed(page->handle));
			if (presentation == PagePresentation::kFailure)
				DrawFailure(*page);
			else if (presentation == PagePresentation::kContent)
			{
				PageFilter::DrawBar(
					page->handle, FieldRegistry::DeclaresFor(page->client, page->id));
				ImGui::PushID(static_cast<int>(page->handle));
				if (!DrawPage(page->handle))
				{
					ImGui::Spacing();
					ImGui::SeparatorEx(
						ImGuiSeparatorFlags_Horizontal,
						SeparatorThickness());
					ImGui::Spacing();
					DrawFailure(*page);
				}
				ImGui::PopID();
			}
		}

		[[nodiscard]] float RowHelpHeight() noexcept
		{
			// Three lines, which the longest help needs on a small screen.
			return Theme::ActiveLook().shape.menuRows ?
				Theme::FontSize(Theme::FontRole::kTitle) * Theme::kRowHelpScale * 3.0f : 0.0f;
		}

		// The help of the chosen row, in the strip below the page's child window.
		void DrawRowHelp() noexcept
		{
			const auto help = FieldRow::TakeChosenHelp();
			if (help.empty())
				return;
			const auto gap = Theme::Layout().sectionGap;
			const ImRect strip{ { ImGui::GetItemRectMin().x + gap, ImGui::GetItemRectMax().y },
				{ ImGui::GetItemRectMax().x - gap, ImGui::GetItemRectMax().y + RowHelpHeight() } };
			const Theme::FontGuard font{ Theme::FontRole::kTitle, Theme::kRowHelpScale };
			const auto height =
				ImGui::CalcTextSize(help.c_str(), nullptr, false, strip.GetWidth()).y;
			const auto lineHeight = ImGui::GetFontSize();
			auto y = (std::max)(strip.Min.y, RowContentY(strip.Min.y, strip.GetHeight(), height));
			const auto* const end = help.data() + help.size();
			// Each line is centered by itself, as in the game.
			for (const auto* line = help.data(); line < end && y + lineHeight <= strip.Max.y + 1.0f;
				y += lineHeight)
			{
				const auto* const lineEnd = ImGui::GetFont()->CalcWordWrapPosition(
					lineHeight, line, end, strip.GetWidth());
				ImGui::GetWindowDrawList()->AddText(
					{ strip.GetCenter().x - ImGui::CalcTextSize(line, lineEnd).x * 0.5f, y },
					ImGui::GetColorU32(ImGuiCol_Text), line, lineEnd);
				line = ImTextCalcWordWrapNextLineStart(lineEnd, end);
			}
		}

		void DrawContent(
			const NavigationModel& a_model,
			ShellState& a_state) noexcept
		{
			ImGui::TableNextColumn();
			if (std::exchange(a_state.resetContentScroll, false))
				ImGui::SetNextWindowScroll({ 0.0f, 0.0f });
			auto size = DrawPaneFrame();
			size.y -= RowHelpHeight();
			const auto gap = Theme::Layout().sectionGap;
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ gap, gap });
			const auto visible = ImGui::BeginChild(
					"##DearModdingPageFrame",
					size,
					ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
			ImGui::PopStyleVar();
			if (!visible)
			{
				ImGui::EndChild();
				return;
			}
#if defined(DMUI_PREVIEW)
			if (s_previewContentScrollY)
				ImGui::SetScrollY(*s_previewContentScrollY);
#endif
			ControllerNavigation::BeginPane(ControllerNavigation::Pane::kContent);
			DrawPageContent(a_model, a_state);
			ImGui::EndChild();
			DrawRowHelp();
		}

		// Fills behind the footer's parts, for a look that draws them as blocks.
		class FooterBlocks
		{
		public:
			explicit FooterBlocks(const ImRect& a_row) noexcept :
				m_enabled(Theme::ActiveLook().shape.footerBlocks),
				m_row(a_row),
				m_minX(a_row.Min.x),
				m_gap(ImTrunc(Theme::kSeparatorThickness * 4.0f * Theme::Scale()))
			{
				if (!m_enabled)
					return;
				m_list = ImGui::GetWindowDrawList();
				m_layers.Split(m_list, 2);
				m_layers.SetCurrentChannel(m_list, 1);
			}

			[[nodiscard]] bool Enabled() const noexcept { return m_enabled; }

			// Ends the block that is open at a_x and starts the next one there.
			void Cut(float a_x) noexcept
			{
				if (!m_enabled)
					return;
				const auto padding = ImGui::GetStyle().FramePadding.y;
				const ImVec2 minimum{ m_minX, m_row.Min.y - padding };
				const ImVec2 maximum{ a_x, m_row.Max.y + padding };
				m_layers.SetCurrentChannel(m_list, 0);
				m_list->PushClipRect(minimum, maximum);
				m_list->AddRectFilled(minimum, maximum, ImGui::GetColorU32(ImGuiCol_TableRowBg));
				m_list->PopClipRect();
				m_layers.SetCurrentChannel(m_list, 1);
				m_minX = a_x + m_gap;
			}

			void Finish() noexcept
			{
				if (!m_enabled)
					return;
				Cut(m_row.Max.x);
				m_layers.Merge(m_list);
			}

		private:
			bool m_enabled;
			ImRect m_row;
			float m_minX;
			float m_gap;
			ImDrawList* m_list{};
			ImDrawListSplitter m_layers;
		};

		// A line across the footer row between two of its parts.
		void DrawFooterDivider(const ImRect& a_row, FooterBlocks& a_blocks) noexcept
		{
			const auto gap = Theme::Layout().sectionGap;
			const auto thickness = SeparatorThickness();
			ImGui::SameLine(0.0f, gap);
			const auto x = ImFloor(ImGui::GetCursorScreenPos().x);
			a_blocks.Cut(x);
			ImGui::GetWindowDrawList()->AddRectFilled(
				{ x, a_row.Min.y }, { x + thickness, a_row.Max.y },
				ImGui::GetColorU32(ImGuiCol_Separator));
			ImGui::Dummy({ thickness, 0.0f });
			ImGui::SameLine(0.0f, gap);
		}

		// Left out whole when it does not fit, so no part is cut mid-word.
		void DrawFooterPart(
			const std::string& a_text,
			const ImRect& a_row,
			FooterBlocks& a_blocks,
			float a_maxX) noexcept
		{
			const auto width = Theme::Layout().sectionGap * 2.0f + SeparatorThickness() +
				ImGui::CalcTextSize(a_text.c_str()).x;
			if (ImGui::GetItemRectMax().x + width > a_maxX)
				return;
			DrawFooterDivider(a_row, a_blocks);
			ImGui::TextUnformatted(a_text.c_str());
		}

		[[nodiscard]] bool DrawFooterStatus(
			const StatusMessage& a_status,
			float a_runMaxX) noexcept
		{
			const auto availableWidth = (std::max)(
				a_runMaxX - ImGui::GetCursorScreenPos().x,
				0.0f);
			const auto presentation = FitStatusText(
				a_status.attributedText,
				availableWidth,
				[](std::string_view a_value) {
					return ImGui::CalcTextSize(
						a_value.data(),
						a_value.data() + a_value.size()).x;
				});
			ImGui::PushStyleColor(
				ImGuiCol_Text,
				Theme::StatusTextColor(a_status.severity));
			ImGui::TextUnformatted(
				presentation.visible.data(),
				presentation.visible.data() +
					presentation.visible.size());
			ImGui::PopStyleColor();
			const auto hasDetails =
				a_status.severity == DMUI_SEVERITY_ERROR;
			if (presentation.truncated &&
				ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
				ImGui::SetTooltip("%s", presentation.full.c_str());
			if (!hasDetails)
				return false;
			if (ImGui::IsItemHovered())
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			return ImGui::IsItemClicked(ImGuiMouseButton_Left);
		}

		void DrawStatusDetails(ShellState& a_state) noexcept
		{
			if (!a_state.statusDetails)
				return;
			SetNextWrappedModalWidth();
			auto open = true;
			auto closeRequested = false;
			const auto popupId = StatusDetailsPopupId();
			if (BeginPopupModalWithRoundedTitleBarButtons(
					popupId.c_str(),
					&open,
					ImGuiWindowFlags_AlwaysAutoResize |
						ImGuiWindowFlags_NoSavedSettings))
			{
				const auto& status = *a_state.statusDetails;
				const auto errorFrom = Localization::Format(
					"$DMUI_Shell_ErrorFrom",
					"Error from {}",
					status.owner);
				ImGui::TextDisabled("%s", errorFrom.c_str());
				ImGui::Spacing();
				ImGui::TextWrapped("%s", status.message.c_str());
				ImGui::Spacing();
				ImGui::Separator();
				ImGui::Spacing();
				if (DrawButton({ .label = Localization::Text(
						"$DMUI_Shell_CopyDetails",
						"Copy details") }))
					ImGui::SetClipboardText(status.attributedText.c_str());
				ImGui::SameLine();
				if (DrawButton({ .label = Localization::Text(kCloseText) }))
				{
					ImGui::CloseCurrentPopup();
					closeRequested = true;
				}
				EndHostPopup();
			}
			if (!open || closeRequested)
				a_state.statusDetails.reset();
		}

		[[nodiscard]] float FooterRowHeight() noexcept
		{
			return (std::max)(
				ImGui::GetFrameHeight(),
				HostChromeButtonExtent(ImGui::GetFontSize(), TitleBarButtonPadding()));
		}

		[[nodiscard]] float FooterInset() noexcept
		{
			return Theme::Layout().sectionGap * 0.5f;
		}

		// What the footer takes from the panes above it.
		[[nodiscard]] float FooterHeight() noexcept
		{
			if (!Theme::ActiveLook().shape.framedPanes)
				return BottomBarHeight(FooterRowHeight(), Theme::kChromeSeparatorThickness);
			// As far below the panes, whose cells have padding, as they are apart.
			const auto& padding = ImGui::GetStyle().CellPadding;
			return FooterRowHeight() + FooterInset() * 2.0f + padding.x * 2.0f - padding.y;
		}

		[[nodiscard]] ImRect PlaceFooter() noexcept
		{
			if (!Theme::ActiveLook().shape.framedPanes)
				return PlaceBottomBar(FooterRowHeight(), Theme::kChromeSeparatorThickness);
			const auto& area = ImGui::GetCurrentWindow()->WorkRect;
			const auto inset = FooterInset();
			const auto top = ImFloor(area.Max.y - FooterRowHeight() - inset * 2.0f);
			DrawBox({ { area.Min.x, top }, area.Max });
			return { { area.Min.x + Theme::Layout().sectionGap, top + inset },
				{ area.Max.x - Theme::Layout().sectionGap, top + inset + FooterRowHeight() } };
		}

		// Whether its close key was pressed.
		[[nodiscard]] bool DrawFooter(
			const NavigationModel& a_model,
			ShellState& a_state) noexcept
		{
			const auto status = CurrentStatus();
			const auto framed = Theme::ActiveLook().shape.framedPanes;
			const auto row = PlaceFooter();
			const auto start = row.Min;
			const auto maxX = row.Max.x;
			const auto rowHeight = row.GetHeight();
			const auto iconSize = HostChromeIconSize(ImGui::GetFontSize());
			const auto settingsExtent = HostChromeButtonExtent(
				ImGui::GetFontSize(),
				TitleBarButtonPadding());
			const auto dismissExtent = TitleBarButtonExtent(
				ImGui::GetFontSize(),
				TitleBarButtonPadding());
			const auto hasGear = HasIconGlyph(PhosphorGlyph::kGear);
			const auto* const settingsLabel = Localization::Text(
				"$DMUI_Shell_Settings",
				"Settings");
			const auto settingsWidth = ActionButtonWidth(
				hasGear,
				ImGui::CalcTextSize(settingsLabel).x,
				settingsExtent,
				ImGui::GetStyle().FramePadding.x);
			const auto persistent = status && status->persistent;
			const auto hasDismiss = HasIconGlyph(PhosphorGlyph::kX);
			const auto* const dismissLabel = Localization::Text(
				"$DMUI_Shell_Dismiss",
				"Dismiss");
			const auto dismissWidth = ActionButtonWidth(
				hasDismiss,
				ImGui::CalcTextSize(dismissLabel).x,
				dismissExtent,
				ImGui::GetStyle().FramePadding.x);
			const auto controls = ResolveFooterControlsLayout(
				start.x,
				maxX,
				settingsWidth,
				persistent ? dismissWidth : 0.0f,
				ImGui::GetStyle().ItemSpacing.x);
			const auto hintsWidth = ControllerNavigation::HintsWidth();
			const auto hintsMinX = (std::max)(start.x,
				controls.runMaxX - hintsWidth - ImGui::GetStyle().ItemSpacing.x * 2.0f);
			const KeyHint closeHint{ "Esc", Localization::Text(kCloseText) };
			const auto closeSize = framed && hintsWidth <= 0.0f ? KeyButtonSize(closeHint) : ImVec2{};
			const auto closeMinX = controls.runMaxX - closeSize.x - ImGui::GetStyle().ItemSpacing.x;
			const auto statusMaxX = hintsWidth > 0.0f ? hintsMinX - ImGui::GetStyle().ItemSpacing.x :
				closeSize.x > 0.0f ? closeMinX - ImGui::GetStyle().ItemSpacing.x : controls.runMaxX;

			FooterBlocks blocks{ row };
			ImGui::PushClipRect(
				start,
				{ (std::max)(start.x, statusMaxX), start.y + rowHeight },
				true);
			PlaceRowContent({
				start.x + (blocks.Enabled() ? ImGui::GetStyle().FramePadding.x : 0.0f),
				RowContentY(start.y, rowHeight, ImGui::GetTextLineHeight())
			});
			// Blocks set their parts apart, so the names need no labels.
			const auto named = [&](std::string_view a_key, const char* a_format,
				std::string_view a_name) {
				return blocks.Enabled() ? Support::UpperCase(a_name) :
					Localization::Format(a_key, a_format, a_name);
			};
			std::optional<Theme::FontGuard> font;
			if (blocks.Enabled())
				font.emplace(Theme::FontRole::kTitle, Theme::BodySizeScale(Theme::FontRole::kTitle));
			const auto* client = a_model.FindClient(a_state.activeClient);
			if (framed)
			{
				const auto name = client ?
					std::format("{} {}", client->displayName, ClientVersionText(client->version)) :
					std::format("{} {}", kHostDisplayName, kHostVersion);
				// Controller hints can fill a small screen's bar.
				if (start.x + ImGui::CalcTextSize(name.c_str()).x <= statusMaxX)
					ImGui::TextUnformatted(name.c_str());
				else
					ImGui::Dummy({ 0.0f, ImGui::GetTextLineHeight() });
			}
			else
				ImGui::TextUnformatted(named(
					"$DMUI_Shell_HostFooter", "Host: {}", kHostDisplayName).c_str());
			if (client && !framed)
			{
				DrawFooterPart(
					named("$DMUI_Shell_ModFooter", "Mod: {}", client->displayName),
					row,
					blocks,
					statusMaxX);
				const auto version = Localization::Format(
					"$DMUI_Shell_VersionFooter",
					"Version: {}.{}",
					client->version >> 16,
					client->version & 0xFFFFu);
				DrawFooterPart(
					blocks.Enabled() ? Support::UpperCase(version) : version,
					row,
					blocks,
					statusMaxX);
			}
			if (status)
			{
				DrawFooterDivider(row, blocks);
				if (DrawFooterStatus(*status, statusMaxX))
				{
					a_state.statusDetails = *status;
					ImGui::OpenPopup(StatusDetailsPopupId().c_str());
				}
			}
			font.reset();
			ImGui::PopClipRect();
			auto close = false;
			if (closeSize.x > 0.0f)
			{
				PlaceRowContent({ closeMinX, RowContentY(start.y, rowHeight, closeSize.y) });
				close = DrawKeyButton(closeHint);
			}
			if (hintsWidth > 0.0f)
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				PlaceRowContent({
					hintsMinX,
					RowContentY(start.y, rowHeight, ImGui::GetTextLineHeight())
				});
				ImGui::PushClipRect(start, { controls.runMaxX, start.y + rowHeight }, true);
				ControllerNavigation::DrawHints();
				ImGui::PopClipRect();
			}

			if (persistent && controls.dismissMaxX > controls.dismissMinX &&
				DrawCompactChromeButton(
					"##DearModdingUI.StatusDismissButton",
					{
						controls.dismissMinX,
						RowContentY(start.y, rowHeight, dismissExtent)
					},
					{
						controls.dismissMaxX - controls.dismissMinX,
						dismissExtent
					},
					hasDismiss ? PhosphorGlyph::kX : char32_t{},
					hasDismiss ? nullptr : dismissLabel,
					Localization::Text("$DMUI_Shell_DismissStatus", "Dismiss status"),
					hasDismiss ?
						IconColor(ImGui::GetColorU32(ImGuiCol_Text)) :
						ImGui::GetColorU32(ImGuiCol_Text)))
			{
				(void)DismissStatus(status->generation);
			}
			if (DrawCompactChromeButton(
					"##DearModdingUI.HostSettingsButton",
					{
						controls.settingsMinX,
						RowContentY(start.y, rowHeight, settingsExtent)
					},
					{ settingsWidth, settingsExtent },
					hasGear ? PhosphorGlyph::kGear : char32_t{},
					hasGear ? nullptr : settingsLabel,
					Localization::Text("$DMUI_Shell_InterfaceSettings", "Interface settings"),
					hasGear ?
						IconColor(ImGui::GetColorU32(ImGuiCol_Text)) :
						ImGui::GetColorU32(ImGuiCol_Text),
					a_state.activeHostPage == HostPageKind::kSettings,
					iconSize))
			{
				NavigateToHostPage(HostPageKind::kSettings, a_state);
			}
			blocks.Cut(controls.settingsMinX - ImGui::GetStyle().ItemSpacing.x);
			blocks.Finish();
			ImGui::SetCursorScreenPos(start);
			ImGui::Dummy({ maxX - start.x, rowHeight });
			DrawStatusDetails(a_state);
			return close;
		}

		// Scan lines and dark edges over the window, under the notifications.
		void DrawScreen() noexcept
		{
			const auto& look = Theme::ActiveLook().screen;
			const auto black = [](float a_opacity) {
				return ImGui::GetColorU32(ImVec4{ 0.0f, 0.0f, 0.0f, a_opacity });
			};
			auto* list = ImGui::GetForegroundDrawList();
			const ImRect rect = ImGui::GetCurrentWindow()->Rect();
			list->PushClipRect(rect.Min, rect.Max);
			if (look.vignette > 0.0f)
			{
				const auto dark = black(look.vignette);
				const auto clear = black(0.0f);
				const auto width = rect.GetWidth() * 0.16f;
				const auto height = rect.GetHeight() * 0.18f;
				list->AddRectFilledMultiColor(
					rect.Min, { rect.Min.x + width, rect.Max.y }, dark, clear, clear, dark);
				list->AddRectFilledMultiColor(
					{ rect.Max.x - width, rect.Min.y }, rect.Max, clear, dark, dark, clear);
				list->AddRectFilledMultiColor(
					rect.Min, { rect.Max.x, rect.Min.y + height }, dark, dark, clear, clear);
				list->AddRectFilledMultiColor(
					{ rect.Min.x, rect.Max.y - height }, rect.Max, clear, clear, dark, dark);
			}
			if (look.scanLines > 0.0f)
			{
				const auto pitch = (std::max)(ImTrunc(4.0f * Theme::Scale()), 3.0f);
				const auto line = ImTrunc(pitch * 0.5f);
				for (auto y = rect.Min.y; y < rect.Max.y; y += pitch)
					list->AddRectFilled(
						{ rect.Min.x, y }, { rect.Max.x, y + line }, black(look.scanLines));
			}
			list->PopClipRect();
		}

		// A layout saved at a larger resolution can put the close button off screen.
		void FitWindowToViewport(const ImGuiViewport& a_viewport) noexcept
		{
			static ImVec2 fitted{};
			if (fitted.x == a_viewport.Size.x && fitted.y == a_viewport.Size.y)
				return;
			fitted = a_viewport.Size;
			if (ImGui::IsWindowDocked())
				return;
			const auto position = ImGui::GetWindowPos();
			auto size = ImGui::GetWindowSize();
			const ImVec2 limit{
				a_viewport.Pos.x + a_viewport.Size.x,
				a_viewport.Pos.y + a_viewport.Size.y
			};
			const auto oversized = size.x > a_viewport.Size.x || size.y > a_viewport.Size.y;
			if (!oversized && position.x + size.x <= limit.x &&
				position.y >= a_viewport.Pos.y && position.y < limit.y)
				return;
			size = {
				(std::min)(size.x, a_viewport.Size.x * kDefaultWindowFraction),
				(std::min)(size.y, a_viewport.Size.y * kDefaultWindowFraction)
			};
			ImGui::SetWindowSize(size);
			ImGui::SetWindowPos({
				std::clamp(position.x, a_viewport.Pos.x, limit.x - size.x),
				std::clamp(position.y, a_viewport.Pos.y, limit.y - size.y)
			});
		}

		void SaveLayout() noexcept
		{
			const auto& io = ImGui::GetIO();
			// Clean layouts skip a render-thread file write on every close.
			if (io.IniFilename && GImGui->SettingsDirtyTimer > 0.0f)
				ImGui::SaveIniSettingsToDisk(io.IniFilename);
		}

		void CloseShellAndSaveLayout() noexcept
		{
			(void)SetMenuVisible(false);
			SaveLayout();
		}
	}

#if defined(DMUI_PREVIEW)
	void ConfigurePreviewHostPage(HostPageKind a_page) noexcept
	{
		NavigateToHostPage(a_page, State());
	}

	void ConfigurePreviewContentScroll(float a_scrollY) noexcept
	{
		s_previewContentScrollY = (std::max)(a_scrollY, 0.0f);
	}

	void ConfigurePreviewSidebar(
		std::optional<SidebarLayoutKind> a_layout,
		std::optional<std::vector<std::string>> a_expandedClients) noexcept
	{
		auto& state = State();
		state.previewSidebarLayoutOverride = a_layout;
		state.sidebar.drillDown = {};
		state.sidebar.previewExpandedClients = std::move(a_expandedClients);
	}
#endif

	void DrawShell() noexcept
	{
		auto& state = State();
		ControllerNavigation::BeginShell();
		// Ended before the page draws, so the page hears that its edit completed.
		if (TakeClosingFrame())
			ImGui::ClearActiveID();
		if (ControllerNavigation::TakeSearch())
			state.palette.RequestOpen();
		if (ControllerNavigation::TakeClose())
		{
			CloseShellAndSaveLayout();
			return;
		}
		HostSettings::SetPageActive(
			IsMenuVisible() && state.activeHostPage == HostPageKind::kSettings);
		Theme::ApplyStyle();
		const auto sidebarLayout = ResolveSidebarLayout(
			HostSettings::EffectivePreview().sidebarLayout,
#if defined(DMUI_PREVIEW)
			state.previewSidebarLayoutOverride
#else
			std::nullopt
#endif
		);
		if (state.sidebarLayout != sidebarLayout)
		{
			state.sidebarLayout = sidebarLayout;
			state.sidebar.drillDown = {};
			ActivateSidebarLayout(
				state.sidebarLayout,
				Navigation(),
				state,
				state.sidebar);
		}

		const auto& model = Navigation();
		const auto requested = SelectedPage();
		if (requested != DMUI_INVALID_PAGE_HANDLE)
		{
			(void)ApplyShellNavigationRequest(
				model,
				NavigationRequest::Page(requested),
				state);
			ClearPageSelection(requested);
		}
		else if (!state.activeHostPage && !model.FindPage(state.activePage))
		{
			const auto fallback = model.FirstPage();
			if (fallback != DMUI_INVALID_PAGE_HANDLE)
			{
				(void)ApplyShellNavigationRequest(
					model,
					NavigationRequest::Page(fallback),
					state);
			}
		}
		SetActivePage(
			state.activeHostPage ?
				DMUI_INVALID_PAGE_HANDLE :
				state.activePage);
#if defined(DMUI_PREVIEW)
		ApplyPreviewExpandedClients(model, state);
#endif

		const auto* viewport = ImGui::GetMainViewport();
		ImGui::DockSpaceOverViewport(
			0,
			viewport,
			ImGuiDockNodeFlags_PassthruCentralNode);
		ImGui::SetNextWindowPos(
			{ viewport->Size.x * 0.5f, viewport->Size.y * 0.5f },
			ImGuiCond_FirstUseEver,
			{ 0.5f, 0.5f });
		ImGui::SetNextWindowSize(
			{ viewport->Size.x * kDefaultWindowFraction, viewport->Size.y * kDefaultWindowFraction },
			ImGuiCond_FirstUseEver);
		ImGuiWindowClass windowClass{};
		windowClass.ClassId = ImHashStr("DearModdingUI.Host");
		windowClass.DockingAllowUnclassed = true;
		ImGui::SetNextWindowClass(&windowClass);

		auto open = true;
		auto windowFlags =
			ImGuiWindowFlags_NoCollapse |
			ImGuiWindowFlags_NoScrollbar;
		if (Theme::ActiveLook().shape.framedPanes)
			windowFlags |= ImGuiWindowFlags_NoBackground;
		static bool wasDocked = false;
		if (!wasDocked)
			windowFlags |= ImGuiWindowFlags_NoTitleBar;
		static const auto title = std::format("{}###DearModdingUI.Host", kHostDisplayName);
		const auto visible = BeginWithRoundedTitleBarButtons(
			title.c_str(),
			&open,
			windowFlags);
		wasDocked = ImGui::IsWindowDocked();
		FitWindowToViewport(*viewport);

		const auto position = ImGui::GetWindowPos();
		const auto size = ImGui::GetWindowSize();
		const auto framebufferScale =
			ImGui::GetIO().DisplayFramebufferScale;
		BackgroundBlur::SetHostWindow(
			(position.x - viewport->Pos.x) * framebufferScale.x,
			(position.y - viewport->Pos.y) * framebufferScale.y,
			(position.x + size.x - viewport->Pos.x) * framebufferScale.x,
			(position.y + size.y - viewport->Pos.y) * framebufferScale.y,
			ImGui::GetStyle().WindowRounding *
				(std::max)(framebufferScale.x, framebufferScale.y));

		if (visible)
		{
			const auto drawHeaderClose = ShouldDrawHeaderClose(
				ImGui::IsWindowDocked(),
				(ImGui::GetCurrentWindow()->Flags &
					ImGuiWindowFlags_NoTitleBar) != 0);
			if (DrawHeader(model, state, drawHeaderClose))
				open = false;
			ImGui::BeginChild(
				"Dear Modding Menus Table",
				{ 0.0f, -FooterHeight() });
			if (ImGui::BeginTable(
					"Dear Modding Menus Table",
					2,
					ImGuiTableFlags_SizingStretchProp |
						ImGuiTableFlags_Resizable))
			{
				ImGui::TableSetupColumn(
					"##DearModdingList",
					ImGuiTableColumnFlags_None,
					3.5f);
				ImGui::TableSetupColumn(
					"##DearModdingPage",
					ImGuiTableColumnFlags_None,
					6.5f);
				const auto statuses =
					RollupClientStatuses(CurrentClientStatuses());
				const auto sidebar = DrawSidebar(
					model,
					statuses,
					state,
					HostSettings::PinnedPages(),
					state.sidebarLayout,
					state.sidebar);
				if (sidebar.openPalette)
					state.palette.RequestOpen();
				if (sidebar.request)
				{
					(void)ApplyShellNavigationRequest(
						model,
						*sidebar.request,
						state);
					SetActivePage(
						state.activeHostPage ?
							DMUI_INVALID_PAGE_HANDLE :
							state.activePage);
				}
				DrawContent(model, state);
				ImGui::EndTable();
				ControllerNavigation::EndPanes();
			}
			ImGui::EndChild();

			if (const auto* activation =
					DrawCommandPalette(model, state, state.palette))
			{
				switch (activation->kind)
				{
				case NavigationItemKind::kClient:
					(void)ApplyShellNavigationRequest(
						model,
						NavigationRequest::Client(activation->client),
						state);
					break;
				case NavigationItemKind::kPage:
					(void)ApplyShellNavigationRequest(
						model,
						NavigationRequest::Page(activation->page),
						state);
					break;
				case NavigationItemKind::kField:
					(void)ApplyShellNavigationRequest(
						model,
						NavigationRequest::Page(activation->page),
						state);
					PageFilter::RequestReveal(activation->page, activation->id);
					break;
				case NavigationItemKind::kAction:
					PressAction(activation->action);
					break;
				}
			}

			if (DrawFooter(model, state))
				open = false;
			DrawScreen();
		}
		auto* window = ImGui::GetCurrentWindow();
		ImGui::End();
		Theme::DrawTextShadows(*window);
		if (!open)
			CloseShellAndSaveLayout();
	}

	void ApplyMenuEscapeDismissal() noexcept
	{
		if (ConsumeMenuEscapeTarget(MenuEscapeTarget::kKeyCapture))
		{
			(void)Actions::CancelCapture();
			return;
		}
		if (ConsumeMenuEscapeTarget(MenuEscapeTarget::kInteraction))
		{
			ImGui::ClearActiveID();
			return;
		}
		if (DismissCapturedMenuPopup())
			return;
		if (ConsumeMenuEscapeTarget(MenuEscapeTarget::kOverlayFocus))
		{
			EndOverlayFocus(DMUI_OVERLAY_FOCUS_END_CANCELED);
			return;
		}
		if (!ConsumeMenuEscapeTarget(MenuEscapeTarget::kHost))
			return;
		CloseShellAndSaveLayout();
	}
}
