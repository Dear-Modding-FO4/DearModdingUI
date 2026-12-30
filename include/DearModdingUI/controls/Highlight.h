#pragma once

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace DearModdingUI
{
	struct RowResult
	{
		bool pressed{};
		bool hovered{};
		// Eased hover, from 0 at rest to 1.
		float glow{};
		// The row as laid out; the highlight behind it can reach the window's edges.
		ImRect rect;
	};

	// A selectable row over the shared highlight; the caller draws its content.
	[[nodiscard]] RowResult DrawRowItem(
		const char* a_id,
		bool a_selected,
		float a_height,
		ImGuiSelectableFlags a_flags = ImGuiSelectableFlags_None) noexcept;

	// The hover fill is one shape per window, handed from row to row.
	void DrawRowHover(
		ImGuiID a_row,
		const ImRect& a_rect,
		bool a_hovered,
		bool a_held) noexcept;

	// The pointer shape of a control that is pressed; call after its item.
	void ShowPressCursor() noexcept;
}
