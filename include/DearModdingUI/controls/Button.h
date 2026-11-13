#pragma once

#include <DearModdingUI/API.h>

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

	// Draws at the cursor and returns true on the frame it is pressed.
	[[nodiscard]] bool DrawButton(const ButtonSpec& a_button) noexcept;
}
