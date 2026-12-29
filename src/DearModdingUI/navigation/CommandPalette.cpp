#include <DearModdingUI/navigation/CommandPalette.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/KeyHints.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/presentation/IconGlyphs.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/CaseFold.h>

#include <REX/REX.h>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <ranges>
#include <vector>

namespace DearModdingUI
{
	using namespace std::literals;

	namespace
	{
		constexpr const char* kPopupId{ "###DearModdingPalette" };

		[[nodiscard]] std::vector<NavigationSearchHit> BuildResults(
			const NavigationModel& a_model,
			const ClientSelectionState& a_selection,
			const CommandPaletteState& a_state)
		{
			if (!a_state.query.empty())
				return SearchNavigation(a_model, a_state.query);

			std::vector<NavigationSearchHit> results;
			results.reserve(a_selection.recentPages.size());
			const auto searchIndex = a_model.SearchIndex();
			for (const auto page : a_selection.recentPages)
			{
				const auto found = std::ranges::find_if(
					searchIndex,
					[&](const auto& a_record) {
						return a_record.entry.kind ==
								NavigationItemKind::kPage &&
							a_record.entry.page == page;
					});
				if (found != searchIndex.end())
					results.push_back({ &*found });
			}
			return results;
		}

		[[nodiscard]] std::string RowPath(const NavigationSearchEntry& a_entry)
		{
			if (a_entry.kind == NavigationItemKind::kClient)
				return Localization::Text("$DMUI_Palette_ModKind", "Mod");
			std::string path{ a_entry.clientDisplayName };
			const std::string_view group = a_entry.kind == NavigationItemKind::kAction ?
				Localization::Text("$DMUI_Palette_ActionsCategory", "Actions") :
				std::string_view{ a_entry.category };
			if (!group.empty())
				path.append(" \xE2\x80\xBA ").append(group);
			return path;
		}

		[[nodiscard]] std::string RowId(
			const NavigationSearchEntry& a_entry)
		{
			std::string label{ "###DearModdingPalette/" };
			switch (a_entry.kind)
			{
			case NavigationItemKind::kClient:
				label.append("client/");
				break;
			case NavigationItemKind::kAction:
				label.append("action/");
				break;
			case NavigationItemKind::kPage:
				label.append("page/");
				break;
			case NavigationItemKind::kField:
				label.append("setting/");
				break;
			}
			label.append(a_entry.clientId);
			label.push_back('/');
			label.append(a_entry.id);
			return label;
		}

		[[nodiscard]] std::vector<CommandPaletteRow> BuildRows(
			const NavigationModel& a_model,
			const ClientSelectionState& a_selection,
			const CommandPaletteState& a_state)
		{
			std::vector<CommandPaletteRow> rows;
			const auto query = Support::FoldCase(a_state.query);
			for (const auto& hit : BuildResults(a_model, a_selection, a_state))
			{
				const auto& entry = hit.Entry();
				CommandPaletteRow row{ hit, RowId(entry), RowPath(entry) };
				const auto& title = hit.record->normalizedDisplayName;
				// Offsets carry over only while folding keeps every letter's length.
				const auto at = query.empty() || title.size() != entry.displayName.size() ?
					std::string::npos : title.find(query);
				if (at != std::string::npos)
				{
					row.matchBegin = at;
					row.matchEnd = at + query.size();
				}
				rows.push_back(std::move(row));
			}
			return rows;
		}

		// The title with the matched letters in the accent, above the muted path.
		[[nodiscard]] bool DrawResultRow(
			const CommandPaletteRow& a_row,
			bool a_selected) noexcept
		{
			const auto& entry = a_row.hit.Entry();
			const auto& style = ImGui::GetStyle();
			const auto line = ImGui::GetTextLineHeight();
			const auto block = line * 2.0f + style.ItemInnerSpacing.y;
			const auto item = DrawRowItem(
				a_row.id.c_str(),
				a_selected,
				block + Theme::kPaletteWindowDefaults.rowPadding * Theme::Scale() * 2.0f);
			ControllerNavigation::FocusSelectedItem(a_selected);
			if (!ImGui::IsItemVisible())
				return item.pressed;

			const auto& rect = item.rect;
			auto* list = ImGui::GetWindowDrawList();
			ImGui::PushClipRect(rect.Min, rect.Max, true);
			auto x = rect.Min.x + style.FramePadding.x * 2.0f;
			const auto icon = line * 1.25f;
			DrawCenteredIcon(
				list,
				ResolveNavigationSearchEntryGlyph(entry),
				{ { x, rect.Min.y }, { x + icon, rect.Max.y } },
				icon,
				IconColor(ImGui::GetColorU32(ImGuiCol_Text), Theme::kIconRestOpacity));
			x += icon + style.ItemSpacing.x;
			const auto top = rect.GetCenter().y - block * 0.5f;
			list->AddText(
				{ x, top + line + style.ItemInnerSpacing.y },
				ImGui::GetColorU32(ImGuiCol_TextDisabled),
				a_row.path.c_str());

			const std::string_view title{ entry.displayName };
			const auto draw = [&](std::string_view a_part, ImU32 a_color) {
				if (a_part.empty())
					return;
				const auto* const end = a_part.data() + a_part.size();
				list->AddText({ x, top }, a_color, a_part.data(), end);
				x += ImGui::CalcTextSize(a_part.data(), end).x;
			};
			const auto color = ImGui::GetColorU32(ImGuiCol_Text);
			draw(title.substr(0, a_row.matchBegin), color);
			draw(title.substr(a_row.matchBegin, a_row.matchEnd - a_row.matchBegin),
				ImGui::GetColorU32(Theme::colors::Accent()));
			draw(title.substr(a_row.matchEnd), color);
			ImGui::PopClipRect();
			return item.pressed;
		}

		void DrawEmptyState(bool a_searched) noexcept
		{
			const auto* const text = a_searched ?
				Localization::Text(
					"$DMUI_Palette_NoResults",
					"No matching mods, pages, or actions.") :
				Localization::Text(
					"$DMUI_Palette_NoRecentPages",
					"No recent pages yet.");
			auto* list = ImGui::GetWindowDrawList();
			const auto origin = ImGui::GetCursorScreenPos();
			const auto available = ImGui::GetContentRegionAvail();
			const auto line = ImGui::GetTextLineHeight();
			const auto radius = line * 1.4f;
			const ImVec2 center{
				origin.x + available.x * 0.5f, origin.y + available.y * 0.38f
			};
			list->AddCircleFilled(center, radius, ImGui::GetColorU32(ImGuiCol_Text, 0.06f));
			DrawCenteredIcon(
				list,
				PhosphorGlyph::kMagnifyingGlass,
				{ { center.x - radius, center.y - radius },
					{ center.x + radius, center.y + radius } },
				radius,
				ImGui::GetColorU32(ImGuiCol_TextDisabled));
			list->AddText(
				{ center.x - ImGui::CalcTextSize(text).x * 0.5f, center.y + radius + line * 0.5f },
				ImGui::GetColorU32(ImGuiCol_TextDisabled),
				text);
			ImGui::Dummy(available);
		}
	}

	const char* CommandPaletteHint() noexcept
	{
		return Localization::Text("$DMUI_Palette_SearchHint", "Search mods, pages, and actions...");
	}

	const NavigationSearchEntry* DrawCommandPalette(
		const NavigationModel& a_model,
		const ClientSelectionState& a_selection,
		CommandPaletteState& a_state) noexcept
	{
		if (a_state.openRequested)
		{
			a_state.query.clear();
			a_state.rows.Invalidate();
			a_state.selection = 0;
			a_state.focusRequested = true;
			ImGui::OpenPopup(kPopupId);
			a_state.openRequested = false;
		}
		if (!ImGui::IsPopupOpen(kPopupId))
		{
			a_state.visible = false;
			return nullptr;
		}

		const auto& style = ImGui::GetStyle();
		const auto& look = Theme::kPaletteWindowDefaults;
		const auto* viewport = ImGui::GetMainViewport();
		const auto fontSize = ImGui::GetFontSize();
		const auto extent = [&](float a_screen, float a_share, float a_minimum) {
			return (std::min)((std::max)(a_screen * a_share, a_minimum * fontSize), a_screen * 0.95f);
		};
		ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, { 0.5f, 0.5f });
		ImGui::SetNextWindowSize({
			extent(viewport->Size.x, look.size.x, look.minimumFontSizes.x),
			extent(viewport->Size.y, look.size.y, look.minimumFontSizes.y)
		});
		if (!BeginPopupModalWithRoundedTitleBarButtons(
				kPopupId,
				nullptr,
				ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
					ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
					ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
		{
			a_state.visible = false;
			return nullptr;
		}
		a_state.visible = true;
		if (a_state.focusRequested)
		{
			ImGui::SetKeyboardFocusHere();
			a_state.focusRequested = false;
		}

		// One press closes the palette, even while its search field is active.
		const auto escapePressed =
			ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
			(ConsumeMenuEscapeTarget(MenuEscapeTarget::kPopup) ||
				ConsumeMenuEscapeTarget(MenuEscapeTarget::kInteraction));
		if (escapePressed)
			HoldEscapePress();

		const auto searchResult = DrawSearchInput(
			"NavigationPaletteSearch",
			CommandPaletteHint(),
			a_state.query);
		if (searchResult != DMUI_RESULT_OK)
		{
			REX::ERROR("DearModdingUI: command palette search failed ({})"sv,
				static_cast<uint32_t>(searchResult));
			ImGui::TextUnformatted(Localization::Text(
				"$DMUI_Palette_SearchUnavailable",
				"Search input unavailable."));
		}
		const auto* cached = a_state.rows.CachedKey();
		const auto queryChanged = !cached || cached->query != a_state.query;
		const auto& results = a_state.rows.Get(
			CommandPaletteRowsKey::View{ a_state.query, a_selection.recentPages },
			[&]() { return BuildRows(a_model, a_selection, a_state); });
		a_state.selection = ResolvePaletteSelectionIndex(
			a_state.selection,
			results.size(),
			queryChanged);

		auto keyboardMoved = false;
		if (!results.empty() && ImGui::IsKeyPressed(ImGuiKey_UpArrow, false))
		{
			if (a_state.selection > 0)
				--a_state.selection;
			keyboardMoved = true;
		}
		if (!results.empty() && ImGui::IsKeyPressed(ImGuiKey_DownArrow, false))
		{
			a_state.selection = (std::min)(
				a_state.selection + 1,
				results.size() - 1);
			keyboardMoved = true;
		}
		auto activated = results.size();
		if (!escapePressed && !results.empty() &&
			ImGui::IsKeyPressed(ImGuiKey_Enter, false))
			activated = a_state.selection;

		const auto clickedOutside = !ImGui::IsWindowAppearing() &&
			ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
			!ImGui::IsMouseHoveringRect(
				ImGui::GetWindowPos(),
				{ ImGui::GetWindowPos().x + ImGui::GetWindowSize().x,
					ImGui::GetWindowPos().y + ImGui::GetWindowSize().y },
				false);

		ImGui::Spacing();
		const auto hintHeight = [] {
			const Theme::FontGuard font{ Theme::FontRole::kSubtext };
			return KeyHintsHeight();
		}();
		if (ImGui::BeginChild(
				"##Results",
				{ 0.0f, -BottomBarHeight(hintHeight, Theme::kSeparatorThickness) }))
		{
			if (results.empty())
				DrawEmptyState(!a_state.query.empty());
			else
				DrawRuledHeading({
					.text = a_state.query.empty() ?
						Localization::Text("$DMUI_Palette_RecentPages", "Recent pages") :
						Localization::Text("$DMUI_Palette_Results", "Results"),
					.count = results.size(),
					.style = RuledHeadingStyle::kSubordinate
				});
			const auto& mouse = ImGui::GetIO().MouseDelta;
			const auto pointed = mouse.x != 0.0f || mouse.y != 0.0f;
			for (size_t index = 0; index < results.size(); ++index)
			{
				const auto selected = index == a_state.selection;
				if (DrawResultRow(results[index], selected))
					activated = index;
				if (selected && keyboardMoved)
					ImGui::SetScrollHereY();
				// The pointer and the arrow keys move one selection.
				if (pointed && ImGui::IsItemHovered())
					a_state.selection = index;
			}
		}
		ImGui::EndChild();
		(void)PlaceBottomBar(hintHeight, Theme::kSeparatorThickness);
		{
			const std::array hints{
				KeyHint{ "Up/Down", Localization::Text("$DMUI_Palette_Move", "Move") },
				KeyHint{ "Enter", Localization::Text("$DMUI_Palette_Open", "Open") },
				KeyHint{ "Esc", Localization::Text("$DMUI_Palette_Close", "Close") }
			};
			const Theme::FontGuard font{ Theme::FontRole::kSubtext };
			DrawKeyHints(hints);
		}

		const NavigationSearchEntry* result{};
		if (activated < results.size())
		{
			result = &results[activated].hit.Entry();
			ImGui::CloseCurrentPopup();
			a_state.visible = false;
		}
		else if (escapePressed || clickedOutside)
		{
			ImGui::CloseCurrentPopup();
			a_state.visible = false;
		}
		EndHostPopup();
		return result;
	}
}
