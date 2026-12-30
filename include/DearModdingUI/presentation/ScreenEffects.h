#pragma once

struct ImGuiWindow;

namespace DearModdingUI::Theme
{
	// Puts the look's dark copy behind the light text of a window that has ended.
	void DrawTextShadows(ImGuiWindow& a_window) noexcept;
	// The look's scan lines and dark edges, over a window and under notifications.
	void DrawScreen(const ImGuiWindow& a_window) noexcept;
}
