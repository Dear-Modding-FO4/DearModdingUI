#include <DearModdingUI/navigation/SidebarView.h>
#include <DearModdingUI/navigation/CommandPalette.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/PaneFrame.h>
#include <DearModdingUI/controls/Segments.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/CaseFold.h>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cfloat>
#include <optional>
#include <ranges>

namespace DearModdingUI
{
	namespace
	{
		constexpr Support::Phrase kModsText{ "$DMUI_Nav_Mods", "Mods" };
		constexpr Support::Phrase kPagesText{ "$DMUI_Nav_Pages", "Pages" };
		constexpr Support::Phrase kSelectModHintText{ "$DMUI_Nav_SelectModHint", "Select a mod to browse its pages." };

		inline constexpr float kSidebarModFontScale{ 0.8f };
		inline constexpr float kMenuListFontScale{ 1.3f };
		inline constexpr float kHalfListFontScale{ 0.9f };

		[[nodiscard]] bool IsMenuList() noexcept
		{
			return Theme::ActiveLook().shape.layout == Theme::MenuLayout::kBoxes;
		}

		[[nodiscard]] std::string RowName(std::string_view a_name)
		{
			return IsMenuList() ? Support::UpperCase(a_name) : std::string{ a_name };
		}

		[[nodiscard]] char32_t RowGlyph(char32_t a_glyph) noexcept
		{
			return IsMenuList() ? char32_t{} : a_glyph;
		}

		// The names of mods, and of the host pages listed with them.
		[[nodiscard]] Theme::FontGuard PushNameFont(bool a_narrow = false) noexcept
		{
			if (IsMenuList())
				return Theme::FontGuard{ Theme::FontRole::kHeading, a_narrow ? kHalfListFontScale : kMenuListFontScale };
			return Theme::FontGuard{ Theme::FontRole::kTitle, kSidebarModFontScale };
		}

		[[nodiscard]] float ClientStatusTrailingWidth(
			const ClientStatus* a_status) noexcept
		{
			return IsPersistentStatus(
				a_status ? a_status->severity : DMUI_SEVERITY_INFO) ?
				ImGui::GetFontSize() :
				0.0f;
		}

		void DrawClientStatusDot(
			const ImRect& a_bounds,
			const ClientStatus* a_status,
			bool a_corner = false) noexcept
		{
			if (!a_status || !IsPersistentStatus(a_status->severity))
				return;
			const auto color = Theme::StatusTextColor(
				a_status->severity == DMUI_SEVERITY_WARNING ?
					DMUI_SEVERITY_WARNING :
					DMUI_SEVERITY_ERROR);
			const auto radius =
				ImGui::GetFontSize() * Theme::kSearchIconStrokeRatio;
			const auto& padding = ImGui::GetStyle().FramePadding;
			ImGui::GetWindowDrawList()->AddCircleFilled(
				a_corner ?
					ImVec2{
						a_bounds.Max.x - (std::max)(padding.x * 0.5f, radius),
						a_bounds.Min.y + (std::max)(padding.y * 0.5f, radius)
					} :
					ImVec2{
						a_bounds.Max.x - padding.x - radius,
						a_bounds.GetCenter().y
					},
				radius,
				ImGui::GetColorU32(color));
		}

		// One icon plus its gap, so nested rows align under the parent label.
		[[nodiscard]] float IconColumnIndent() noexcept
		{
			return ImGui::GetFontSize() + ImGui::GetStyle().ItemInnerSpacing.x;
		}

		[[nodiscard]] RowResult DrawClientRow(
			const NavigationClient& a_client,
			const ClientStatus* a_status,
			const ClientSelectionState& a_selection,
			SidebarClientRowKind a_kind,
			bool* a_expanded,
			bool a_pageShown) noexcept
		{
			const auto font = PushNameFont(a_kind == SidebarClientRowKind::kHalfList);
			const auto name = RowName(a_client.displayName);
			const auto selected = a_client.handle == a_selection.activeClient;
			// Without a toggle, a mod's pages show while it is selected.
			const auto row = DrawSelectableRow({
				.id = a_client.id.c_str(),
				.label = name.c_str(),
				// The highlight belongs to the page while its row shows.
				.selected = selected && !a_pageShown,
				.expanded = a_expanded,
				.open = a_expanded ? std::nullopt : std::optional{ selected },
				.glyph = a_kind == SidebarClientRowKind::kRail ?
					ResolveNavigationClientIconGlyph(a_client) :
					RowGlyph(ResolveNavigationClientIconGlyph(a_client)),
				.trailingWidth =
					a_kind == SidebarClientRowKind::kRail ?
						0.0f :
						ClientStatusTrailingWidth(a_status),
				.centerGlyph = a_kind == SidebarClientRowKind::kRail
			});
			DrawClientStatusDot(
				row.rect,
				a_status,
				a_kind == SidebarClientRowKind::kRail);
			if (a_kind == SidebarClientRowKind::kRail &&
				ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
			{
				ImGui::SetTooltip(
					"%s\n%s",
					a_client.displayName.c_str(),
					NavigationClientSectionLabel(a_client.origin));
			}
			return row;
		}

		void DrawSelectModHint() noexcept
		{
			ImGui::PushTextWrapPos();
			ImGui::TextDisabled("%s", Localization::Text(kSelectModHintText));
			ImGui::PopTextWrapPos();
		}

		// The menu list parts its groups with a line, and names none of them.
		void DrawGroupLine() noexcept
		{
			const auto origin = ImGui::GetCursorScreenPos();
			const ImVec2 size{ ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 0.8f };
			const auto y = ImFloor(origin.y + size.y * 0.5f);
			ImGui::GetWindowDrawList()->AddRectFilled({ origin.x, y },
				{ origin.x + size.x, y + SeparatorThickness() }, ImGui::GetColorU32(ImGuiCol_Separator));
			ImGui::Dummy(size);
		}

		void DrawPaneHeading(const char* a_text, char32_t a_glyph) noexcept
		{
			const Theme::FontGuard font{ Theme::FontRole::kHeading };
			DrawRuledHeading({
				.text = a_text,
				.glyph = a_glyph,
				.style = RuledHeadingStyle::kDivider
			});
		}

		void DrawNavigationSectionHeading(
			const NavigationClientSection& a_section,
			bool& a_expanded) noexcept
		{
			ImGui::PushID(static_cast<int>(a_section.origin));
			{
				const Theme::FontGuard font{ Theme::FontRole::kHeading };
				DrawRuledHeading({
					.key = "##DearModdingOriginSection",
					.text = NavigationClientSectionLabel(a_section.origin),
					.glyph =
						a_section.origin == ClientOrigin::kMod ?
							PhosphorGlyph::kSquaresFour :
							FindPhosphorSlugGlyphOrZero("share-network"),
					.expanded = &a_expanded,
					.style = RuledHeadingStyle::kDivider
				});
			}
			ImGui::PopID();
		}

		void DrawCategoryHeader(
			const char* a_key,
			const NavigationCategory& a_category,
			bool& a_expanded,
			size_t a_count) noexcept
		{
			DrawRuledHeading({
				.key = a_key,
				.text = a_category.displayName.c_str(),
				.glyph = ResolveNavigationCategoryIconGlyph(
					a_category),
				.count = a_count,
				.expanded = &a_expanded,
				.style = RuledHeadingStyle::kSubordinate
			});
		}

		[[nodiscard]] RowResult DrawPageRow(
			const SidebarViewContext& a_context,
			const NavigationPage& a_page,
			RowOptions a_options) noexcept
		{
			a_options.id = a_page.rowLabel.c_str();
			const auto name = RowName(a_page.displayName);
			a_options.label = name.c_str();
			if (PageFailed(a_page.handle))
				a_options.disabledColor = ImGui::GetColorU32(
					Theme::StatusTextColor(DMUI_SEVERITY_ERROR));
			const auto row = DrawSelectableRow(a_options);
			if (row.pressed)
				a_context.intent.Offer(NavigationRequest::Page(a_page.handle));
			return row;
		}

		void DrawPageRows(
			const SidebarViewContext& a_context,
			const NavigationCategory& a_category) noexcept
		{
			const Theme::FontGuard font{ Theme::FontRole::kSubtext };
			for (const auto& page : a_category.pages)
				(void)DrawPageRow(a_context, page, {
					.selected = page.handle == a_context.selection.activePage &&
						!a_context.activePagePinned });
		}

		struct PinnedPage
		{
			const NavigationClient* client;
			const NavigationPage* page;
		};

		[[nodiscard]] std::vector<PinnedPage> FindPinnedPages(
			const NavigationModel& a_model, std::span<const std::string> a_keys)
		{
			std::vector<PinnedPage> pins;
			for (const auto& key : a_keys)
				for (const auto& client : a_model.clients)
					for (const auto& category : client.categories)
						for (const auto& page : category.pages)
							if (page.key == key)
								pins.push_back({ &client, &page });
			return pins;
		}

		void DrawPinnedPages(SidebarViewContext& a_context)
		{
			const auto pins = FindPinnedPages(a_context.model, a_context.pinnedPages);
			if (pins.empty())
				return;
			auto& expanded = a_context.browsing.pinnedExpanded;
			if (!IsMenuList())
			{
				const Theme::FontGuard font{ Theme::FontRole::kHeading };
				DrawRuledHeading({
					.key = "##DearModdingPinned",
					.text = Localization::Text("$DMUI_Nav_Pinned", "Pinned"),
					.glyph = FindPhosphorSlugGlyphOrZero("push-pin"),
					.expanded = &expanded,
					.style = RuledHeadingStyle::kDivider
				});
			}
			if (!expanded && !IsMenuList())
				return;
			ImGui::PushID("Pinned");
			for (const auto& [client, page] : pins)
			{
				const auto active = page->handle == a_context.selection.activePage;
				a_context.activePagePinned |= active;
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				const auto& style = ImGui::GetStyle();
				const auto* const mod = client->displayName.c_str();
				auto modSize = ImGui::CalcTextSize(mod);
				const auto modWidth = (std::min)(
					modSize.x, ImGui::GetContentRegionAvail().x * 0.5f);
				const auto row = DrawPageRow(a_context, *page, {
					.selected = active,
					.glyph = RowGlyph(ResolveNavigationClientIconGlyph(*client)),
					.trailingWidth = modWidth + style.ItemSpacing.x });
				const auto maxX = row.rect.Max.x - style.FramePadding.x;
				ImGui::PushStyleColor(ImGuiCol_Text,
					TextOnRow(row, Theme::ToneColor(DMUI_TONE_MUTED)));
				ImGui::RenderTextEllipsis(
					ImGui::GetWindowDrawList(),
					{ maxX - modWidth, RowContentY(row.rect.Min.y, row.rect.GetHeight(), modSize.y) },
					{ maxX, row.rect.Max.y },
					maxX,
					mod,
					nullptr,
					&modSize);
				ImGui::PopStyleColor();
			}
			ImGui::PopID();
			if (IsMenuList())
				DrawGroupLine();
		}

		[[nodiscard]] bool ActivePageShown(
			const SidebarViewContext& a_context,
			const NavigationClient& a_client) noexcept
		{
			for (const auto& category : a_client.categories)
			{
				if (!std::ranges::contains(category.pages,
						a_context.selection.activePage, &NavigationPage::handle))
					continue;
				const auto& expansion = a_context.browsing.categoryExpansion;
				const auto state = expansion.find(category.key);
				return !category.HasHeading() || state == expansion.end() || state->second;
			}
			return false;
		}

		void DrawExpandedClientPages(
			const SidebarViewContext& a_context,
			const NavigationClient& a_client) noexcept
		{
			const auto start = ImGui::GetCursorScreenPos();
			const auto& style = ImGui::GetStyle();
			float indent{};
			{
				const Theme::FontGuard font{
					Theme::FontRole::kTitle,
					kSidebarModFontScale
				};
				indent = IconColumnIndent();
			}
			ImGui::Indent(indent);
			DrawSidebarPageList(a_context, a_client, false);
			ImGui::Unindent(indent);
			const auto bottom =
				ImGui::GetCursorScreenPos().y - style.ItemSpacing.y;
			const auto thickness = SeparatorThickness();
			if (bottom > start.y && !Theme::ActiveLook().heading.plain)
			{
				auto color = style.Colors[ImGuiCol_Border];
				color.w *= Theme::ActiveLook().heading.minimizedFactor;
				ImGui::GetWindowDrawList()->AddLineV(
					start.x + style.FramePadding.x,
					start.y,
					bottom,
					ImGui::GetColorU32(color),
					thickness);
			}
		}

		void DrawTreeNavigation(
			const SidebarViewContext& a_context) noexcept
		{
			DrawSidebarClients(
				a_context,
				SidebarClientRowKind::kTree);
		}

		void DrawTwoPaneNavigation(
			const SidebarViewContext& a_context) noexcept
		{
			if (ImGui::BeginTable(
					"##DearModdingTwoPane",
					2,
					ImGuiTableFlags_Resizable |
						ImGuiTableFlags_SizingStretchSame |
						ImGuiTableFlags_BordersInnerV))
			{
				ImGui::TableSetupColumn(
					Localization::Text(kModsText),
					ImGuiTableColumnFlags_WidthStretch,
					1.0f);
				ImGui::TableSetupColumn(
					Localization::Text(kPagesText),
					ImGuiTableColumnFlags_WidthStretch,
					1.0f);
				ImGui::TableNextColumn();
				if (ImGui::BeginChild(
						"##DearModdingModsPane",
						{ 0.0f, -FLT_MIN }))
				{
					DrawSidebarClients(
						a_context,
						SidebarClientRowKind::kHalfList);
				}
				ImGui::EndChild();

				ImGui::TableNextColumn();
				if (ImGui::BeginChild(
						"##DearModdingPagesPane",
						{ 0.0f, -FLT_MIN }))
				{
					if (!IsMenuList())
						DrawPaneHeading(
							Localization::Text(kPagesText),
							PhosphorGlyph::kFiles);
					if (const auto* client =
							a_context.model.FindClient(
								a_context.selection.activeClient))
						DrawSidebarPageList(a_context, *client);
					else
						DrawSelectModHint();
				}
				ImGui::EndChild();
				ImGui::EndTable();
			}
		}

		void DrawIconRailNavigation(
			const SidebarViewContext& a_context) noexcept
		{
			const auto& style = ImGui::GetStyle();
			float iconFontSize{};
			{
				const Theme::FontGuard font{
					Theme::FontRole::kTitle,
					kSidebarModFontScale
				};
				iconFontSize = ImGui::GetFontSize();
			}
			const auto geometry = ResolveIconRailGeometry(
				ImGui::GetContentRegionAvail().x - style.ScrollbarSize,
				iconFontSize,
				style.FramePadding.x,
				style.ItemSpacing.x);
			if (geometry.railWidth > 0.0f)
			{
				if (ImGui::BeginChild(
						"##DearModdingIconRail",
						{ geometry.railWidth + style.ScrollbarSize, -FLT_MIN }))
				{
					DrawSidebarClients(
						a_context,
						SidebarClientRowKind::kRail);
				}
				ImGui::EndChild();
			}
			if (geometry.panelWidth <= 0.0f)
				return;

			ImGui::SameLine(0.0f, geometry.gap);
			if (ImGui::BeginChild(
					"##DearModdingIconRailPages",
					{ geometry.panelWidth, -FLT_MIN }))
			{
				if (const auto* client =
						a_context.model.FindClient(
							a_context.selection.activeClient))
				{
					DrawPaneHeading(
						client->displayName.c_str(),
						ResolveNavigationClientIconGlyph(*client));
					DrawSidebarPageList(a_context, *client);
				}
				else
					DrawSelectModHint();
			}
			ImGui::EndChild();
		}

		void DrawDrillDownNavigation(
			const SidebarViewContext& a_context) noexcept
		{
			const auto* selectedClient =
				a_context.browsing.drillDown.level ==
						DrillDownLevel::Pages ?
					a_context.model.FindClient(
						a_context.browsing.drillDown.client) :
					nullptr;
			if (!selectedClient)
			{
				a_context.browsing.drillDown = TransitionDrillDown(
					a_context.browsing.drillDown,
					DrillDownEvent::Back);
				DrawSidebarClients(
					a_context,
					SidebarClientRowKind::kList);
				return;
			}
			{
				const auto font = PushNameFont();
				const auto label = RowName(Localization::Text("$DMUI_Nav_AllMods", "All Mods"));
				const auto row = DrawSelectableRow({
					.id = "##DearModdingDrillDownBack",
					.label = label.c_str(),
					.back = true
				});
				if (row.pressed)
				{
					a_context.browsing.drillDown = TransitionDrillDown(
						a_context.browsing.drillDown,
						DrillDownEvent::Back);
					return;
				}
			}
			ImGui::Spacing();
			DrawPaneHeading(
				selectedClient->displayName.c_str(),
				ResolveNavigationClientIconGlyph(*selectedClient));
			DrawSidebarPageList(a_context, *selectedClient);
		}

		void DrawHostPages(
			const ClientSelectionState& a_selection,
			SidebarNavigationIntent& a_intent) noexcept
		{
			std::array<Segment, kHostTabPages.size()> segments;
			std::optional<size_t> selected;
			const auto* active = a_selection.activeHostPage ?
				FindHostNavigationPage(*a_selection.activeHostPage) :
				nullptr;
			for (size_t index = 0; index < segments.size(); ++index)
			{
				const auto& page = kHostTabPages[index];
				segments[index] = {
					.label = HostPageName(page.kind),
					.glyph = FindPhosphorSlugGlyphOrZero(page.iconName)
				};
				if (active && active->tab == page.kind)
					selected = index;
			}
			std::optional<size_t> pressed;
			if (!IsMenuList())
				pressed = DrawSegments("HostPages", segments, selected);
			else
			{
				const auto font = PushNameFont();
				for (size_t index = 0; index < segments.size(); ++index)
				{
					const auto name = RowName(segments[index].label);
					if (DrawSelectableRow({
							.id = kHostTabPages[index].iconName.data(),
							.label = name.c_str(),
							.selected = selected == index }).pressed)
						pressed = index;
				}
			}
			if (pressed)
				a_intent.Offer(NavigationRequest::Host(kHostTabPages[*pressed].kind));
		}

		[[nodiscard]] bool DrawPaletteAffordance() noexcept
		{
			const auto position = ImGui::GetCursorScreenPos();
			const ImVec2 size{
				ImGui::GetContentRegionAvail().x,
				ImGui::GetFrameHeight()
			};
			auto glow = 0.0f;
			const auto pressed = DrawButtonFrame(
				"##OpenNavigationPalette",
				size,
				{ ImGui::GetStyleColorVec4(ImGuiCol_FrameBg),
					ImGui::GetStyleColorVec4(ImGuiCol_FrameBgHovered),
					ImGui::GetStyleColorVec4(ImGuiCol_FrameBgActive) },
				&glow);
			const auto scale = Theme::SearchScale();
			const auto iconSize = Theme::kSearchIconSize * scale;
			const auto iconMinY = RowContentY(position.y, size.y, iconSize);
			const ImRect iconBounds{
				{
					position.x + ImGui::GetStyle().FramePadding.x,
					iconMinY
				},
				{
					position.x + ImGui::GetStyle().FramePadding.x + iconSize,
					iconMinY + iconSize
				}
			};
			DrawSearchIcon(
				ImGui::GetWindowDrawList(),
				iconBounds,
				iconSize,
				IconColor(
					ImGui::GetColorU32(ImGuiCol_Text),
					ImLerp(Theme::kSearchIconAlpha, 1.0f, glow)));
			const auto* hint = CommandPaletteHint();
			const auto textSize = ImGui::CalcTextSize(hint);
			const auto textX = iconBounds.Max.x + ImGui::GetStyle().ItemInnerSpacing.x;
			auto textMaxX = position.x + size.x - ImGui::GetStyle().FramePadding.x;
			const auto textY = RowContentY(position.y, size.y, textSize.y);
			const auto chordX = textMaxX - ImGui::CalcTextSize(kCommandPaletteChord).x;
			// A narrow sidebar keeps the hint and drops the key.
			if (CommandPaletteShortcut() && chordX - ImGui::GetStyle().ItemSpacing.x >= textX + textSize.x)
			{
				ImGui::GetWindowDrawList()->AddText({ chordX, textY },
					ImGui::GetColorU32(ImGuiCol_TextDisabled), kCommandPaletteChord);
				textMaxX = chordX - ImGui::GetStyle().ItemSpacing.x;
			}
			ImGui::PushStyleColor(ImGuiCol_Text, ImLerp(
				ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
				ImGui::GetStyleColorVec4(ImGuiCol_Text),
				glow));
			ImGui::RenderTextEllipsis(
				ImGui::GetWindowDrawList(),
				{ textX, textY },
				{ textMaxX, position.y + size.y },
				textMaxX,
				hint,
				nullptr,
				&textSize);
			ImGui::PopStyleColor();
			return pressed;
		}
	}

	void DrawSidebarPageList(
		const SidebarViewContext& a_context,
		const NavigationClient& a_client,
		bool a_indented) noexcept
	{
		const auto indent = IconColumnIndent();
		for (const auto& category : a_client.categories)
		{
			auto expanded = true;
			if (category.HasHeading())
			{
				const auto& key = category.key;
				auto state =
					a_context.browsing.categoryExpansion
						.try_emplace(key, true)
						.first;
				{
					const Theme::FontGuard font{
						Theme::FontRole::kHeading
					};
					DrawCategoryHeader(
						key.c_str(),
						category,
						state->second,
						category.pages.size());
				}
				expanded = state->second;
			}
			if (!expanded)
				continue;
			if (a_indented)
				ImGui::Indent(indent);
			DrawPageRows(a_context, category);
			if (a_indented)
				ImGui::Unindent(indent);
		}
	}

	void DrawSidebarClients(
		const SidebarViewContext& a_context,
		SidebarClientRowKind a_kind) noexcept
	{
		bool firstSection = true;
		for (const auto& section : a_context.model.sections)
		{
			auto sectionExpanded = true;
			if (IsMenuList())
			{
				if (!firstSection)
					DrawGroupLine();
			}
			else if (a_kind == SidebarClientRowKind::kRail)
			{
				if (!firstSection)
					ImGui::Separator();
			}
			else
			{
				auto state =
					a_context.browsing.originExpansion
						.try_emplace(section.origin, true)
						.first;
				DrawNavigationSectionHeading(section, state->second);
				sectionExpanded = state->second;
			}
			firstSection = false;
			if (!sectionExpanded)
				continue;
			for (const auto clientIndex : section.clientIndices)
			{
				assert(clientIndex < a_context.model.clients.size());
				const auto& client = a_context.model.clients[clientIndex];
				bool* expanded{};
				if (a_kind == SidebarClientRowKind::kTree)
				{
					size_t pageCount{};
					for (const auto& category : client.categories)
						pageCount += category.pages.size();
					if (pageCount > 1)
						expanded =
							&a_context.browsing.modExpansion
								.try_emplace(client.id, false)
								.first->second;
				}
				const auto row = DrawClientRow(
					client,
					FindClientStatus(a_context.statuses, client.handle),
					a_context.selection,
					a_kind,
					expanded,
					a_kind == SidebarClientRowKind::kTree &&
						(a_context.activePagePinned ||
							(expanded && *expanded && ActivePageShown(a_context, client))));
				if (row.pressed && !expanded)
				{
					a_context.intent.Offer(
						NavigationRequest::Client(client.handle));
				}
				if (expanded && *expanded)
					DrawExpandedClientPages(a_context, client);
			}
		}
	}

	SidebarDrawResult DrawSidebar(
		const NavigationModel& a_model,
		std::span<const ClientStatus> a_statuses,
		const ClientSelectionState& a_selection,
		std::span<const std::string> a_pinnedPages,
		SidebarLayoutKind a_layout,
		SidebarViewState& a_state) noexcept
	{
		SidebarNavigationIntent intent;
		auto openPalette = false;
		ImGui::TableNextColumn();
		const auto size = DrawPaneFrame(Theme::Layout().sectionGap * 0.5f);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4());
		const auto visible = ImGui::BeginListBox(
			"##DearModdingMenusList",
			size);
		ImGui::PopStyleColor();
		ImGui::PopStyleVar();
		if (visible)
		{
			ControllerNavigation::BeginPane(ControllerNavigation::Pane::kSidebar);
			openPalette = DrawPaletteAffordance();
			ImGui::Spacing();
			if (Theme::ActiveLook().shape.layout != Theme::MenuLayout::kTabs)
			{
				DrawHostPages(a_selection, intent);
				if (IsMenuList())
					DrawGroupLine();
				else
					ImGui::Spacing();
			}

			SidebarViewContext context{
				a_model,
				a_statuses,
				a_selection,
				a_pinnedPages,
				a_state,
				intent
			};
			DrawPinnedPages(context);
			switch (a_layout)
			{
			case SidebarLayoutKind::TwoPane:
				DrawTwoPaneNavigation(context);
				break;
			case SidebarLayoutKind::DrillDown:
				DrawDrillDownNavigation(context);
				break;
			case SidebarLayoutKind::IconRail:
				DrawIconRailNavigation(context);
				break;
			default:
				DrawTreeNavigation(context);
				break;
			}
			ImGui::EndListBox();
		}
		return { intent.request, openPalette };
	}

	const char* SidebarLayoutLabel(SidebarLayoutKind a_kind) noexcept
	{
		switch (a_kind)
		{
		case SidebarLayoutKind::TwoPane:
			return Localization::Text("$DMUI_Nav_LayoutTwoPane", "Two-pane");
		case SidebarLayoutKind::DrillDown:
			return Localization::Text("$DMUI_Nav_LayoutDrillDown", "Drill-down");
		case SidebarLayoutKind::IconRail:
			return Localization::Text("$DMUI_Nav_LayoutIconRail", "Icon rail");
		default:
			return Localization::Text("$DMUI_Nav_LayoutTree", "Tree");
		}
	}

	const char* SidebarLayoutDescription(SidebarLayoutKind a_kind) noexcept
	{
		switch (a_kind)
		{
		case SidebarLayoutKind::TwoPane:
			return Localization::Text(
				"$DMUI_Nav_LayoutTwoPaneHelp",
				"Keep a fixed mod list with the selected mod's pages.");
		case SidebarLayoutKind::DrillDown:
			return Localization::Text(
				"$DMUI_Nav_LayoutDrillDownHelp",
				"Show one level at a time; well suited to many mods.");
		case SidebarLayoutKind::IconRail:
			return Localization::Text(
				"$DMUI_Nav_LayoutIconRailHelp",
				"Browse mods from a compact icon rail.");
		default:
			return Localization::Text(
				"$DMUI_Nav_LayoutTreeHelp",
				"Browse every mod and page at once.");
		}
	}
}
