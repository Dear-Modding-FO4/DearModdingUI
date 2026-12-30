#pragma once

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace DearModdingUI
{
	struct RowResult
	{
		bool pressed{};
		// Eased hover, from 0 at rest to 1.
		float glow{};
		// How far a solid selection covers the row, from 0 to 1.
		float covered{};
		// The row as laid out; the highlight behind it can reach the window's edges.
		ImRect rect;
	};

	// A selectable row over the shared highlight; the caller draws its content.
	[[nodiscard]] RowResult DrawRowItem(
		const char* a_id,
		bool a_selected,
		float a_height,
		ImGuiSelectableFlags a_flags = ImGuiSelectableFlags_None) noexcept;

	// Text that stays readable where a solid selection covers the row.
	[[nodiscard]] ImVec4 TextOnRow(const RowResult& a_row, const ImVec4& a_text) noexcept;
	[[nodiscard]] ImU32 TextOnRow(const RowResult& a_row, ImU32 a_text) noexcept;

	// The hover fill is one shape per window, handed from row to row.
	void DrawRowHover(
		ImGuiID a_row,
		const ImRect& a_rect,
		bool a_hovered,
		bool a_held) noexcept;

	// The pointer shape of a control that is pressed; call after its item.
	void ShowPressCursor() noexcept;
}
