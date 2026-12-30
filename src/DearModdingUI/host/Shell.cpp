#include <DearModdingUI/host/Shell.h>

#include <DearModdingUI/presentation/BackgroundBlur.h>
#include <DearModdingUI/presentation/Logo.h>
#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Motion.h>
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
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/presentation/VisualDecisions.h>
#include <DearModdingUI/navigation/CommandPalette.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/pages/HostPageViews.h>
#include <DearModdingUI/controls/ChromeGeometry.h>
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

		[[nodiscard]] bool DrawHeader(
			const NavigationModel& a_model,
			const ShellState& a_state,
			bool a_drawClose) noexcept
		{
			const auto* client = a_model.FindClient(a_state.activeClient);
			const auto* hostPage = a_state.activeHostPage ?
				FindHostNavigationPage(*a_state.activeHostPage) :
				nullptr;
			std::string breadcrumb{ kHostDisplayName };
			if (hostPage)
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
			const auto pressed = DrawTitleRow({
				.title = breadcrumb.c_str(),
				.titleScale = Theme::kHeaderFallbackTextScale,
				.buttons = actions.buttons,
				.buttonExtentPolicy = extentPolicy,
				.ruleWeight = Theme::kChromeSeparatorThickness,
				.drawLeadingMark = [](ImDrawList* a_drawList, ImVec2 a_center,
					float a_radius) noexcept {
					LogoColors colors;
					if (HostSettings::EffectivePreview().logoColors == LogoColorMode::kAccent)
					{
						const auto accent = ImGui::GetColorU32(Theme::colors::Accent());
						colors = { accent, accent, accent, accent };
					}
					DrawLogo(a_drawList, a_center, a_radius * 0.85f, colors);
				}
			});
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

		void DrawContent(
			const NavigationModel& a_model,
			ShellState& a_state) noexcept
		{
			ImGui::TableNextColumn();
			if (std::exchange(a_state.resetContentScroll, false))
				ImGui::SetNextWindowScroll({ 0.0f, 0.0f });
			const auto gap = Theme::Layout().sectionGap;
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ gap, gap });
			const auto visible = ImGui::BeginChild(
					"##DearModdingPageFrame",
					{},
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
		}

		// A line across the footer row between two of its parts.
		void DrawFooterDivider(const ImRect& a_row) noexcept
		{
			const auto gap = Theme::Layout().sectionGap;
			const auto thickness = SeparatorThickness();
			ImGui::SameLine(0.0f, gap);
			const auto x = ImFloor(ImGui::GetCursorScreenPos().x);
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
			float a_maxX) noexcept
		{
			const auto width = Theme::Layout().sectionGap * 2.0f + SeparatorThickness() +
				ImGui::CalcTextSize(a_text.c_str()).x;
			if (ImGui::GetItemRectMax().x + width > a_maxX)
				return;
			DrawFooterDivider(a_row);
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

		void DrawFooter(
			const NavigationModel& a_model,
			ShellState& a_state) noexcept
		{
			const auto status = CurrentStatus();
			const auto row =
				PlaceBottomBar(FooterRowHeight(), Theme::kChromeSeparatorThickness);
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
			const auto statusMaxX = hintsWidth > 0.0f ?
				hintsMinX - ImGui::GetStyle().ItemSpacing.x : controls.runMaxX;

			ImGui::PushClipRect(
				start,
				{ (std::max)(start.x, statusMaxX), start.y + rowHeight },
				true);
			PlaceRowContent({
				start.x,
				RowContentY(start.y, rowHeight, ImGui::GetTextLineHeight())
			});
			const auto host = Localization::Format(
				"$DMUI_Shell_HostFooter",
				"Host: {}",
				kHostDisplayName);
			ImGui::TextUnformatted(host.c_str());
			if (const auto* client = a_model.FindClient(a_state.activeClient))
			{
				DrawFooterPart(
					Localization::Format(
						"$DMUI_Shell_ModFooter",
						"Mod: {}",
						client->displayName),
					row,
					statusMaxX);
				DrawFooterPart(
					Localization::Format(
						"$DMUI_Shell_VersionFooter",
						"Version: {}.{}",
						client->version >> 16,
						client->version & 0xFFFFu),
					row,
					statusMaxX);
			}
			if (status)
			{
				DrawFooterDivider(row);
				if (DrawFooterStatus(*status, statusMaxX))
				{
					a_state.statusDetails = *status;
					ImGui::OpenPopup(StatusDetailsPopupId().c_str());
				}
			}
			ImGui::PopClipRect();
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
			ImGui::SetCursorScreenPos(start);
			ImGui::Dummy({ maxX - start.x, rowHeight });
			DrawStatusDetails(a_state);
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
				{ 0.0f, -BottomBarHeight(
					FooterRowHeight(), Theme::kChromeSeparatorThickness) });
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

			DrawFooter(model, state);
		}
		ImGui::End();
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
