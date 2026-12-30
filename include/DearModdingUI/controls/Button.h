#pragma once

#include <DearModdingUI/API.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace DearModdingUI
{
	struct ButtonSpec
	{
		// The item id; the label when null or empty.
		const char* id{};
		const char* label{};
		char32_t glyph{};
		// Also shown while the button is disabled.
		const char* tooltip{};
		bool enabled{ true };
		// Zero fits the content.
		float width{};
		DMUI_ButtonStyle style{ DMUI_BUTTON_STYLE_DEFAULT };
	};

	struct ButtonColors
	{
		ImVec4 rest;
		ImVec4 hovered;
		ImVec4 held;
	};

	[[nodiscard]] ButtonColors ResolveButtonColors(DMUI_ButtonStyle a_style) noexcept;

	// Eases a button's fill between its colors and returns how lit it is.
	float DrawButtonFill(
		ImGuiID a_id,
		const ImRect& a_bounds,
		const ButtonColors& a_colors,
		bool a_lit,
		bool a_held,
		ImDrawList* a_drawList) noexcept;

	// A push button without content, which the caller draws on it; the glow is
	// how far the pointer lights it.
	[[nodiscard]] bool DrawButtonFrame(
		const char* a_id,
		const ImVec2& a_size,
		const ButtonColors& a_colors,
		float* a_glow = nullptr) noexcept;

	// Draws at the cursor and returns true on the frame it is pressed.
	[[nodiscard]] bool DrawButton(const ButtonSpec& a_button) noexcept;
}
