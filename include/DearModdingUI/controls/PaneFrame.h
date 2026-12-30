#pragma once

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace DearModdingUI
{
	// The window's tint between a line at the top and one at the bottom.
	void DrawBox(const ImRect& a_box) noexcept;

	// Boxes the rest of the cell, if the look does; returns the size left inside.
	[[nodiscard]] ImVec2 DrawPaneFrame(float a_padding = 0.0f) noexcept;
}
