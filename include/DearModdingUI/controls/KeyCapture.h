#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/host/Actions.h>

#include <optional>

namespace DearModdingUI
{
	// The key binding editor. It edits nothing itself; the caller applies a
	// captured chord. Text is drawn as given.
	struct KeyCaptureSpec
	{
		// Scopes the control and is never drawn.
		const char* id{};
		// A serialized chord; null, empty, or "none" is unbound.
		const char* binding{};
		// Shown instead of the formatted binding when not empty.
		const char* displayText{};
		const char* tooltip{};
		// Explains a conflict or an invalid binding and tints the control.
		const char* warning{};
		HotkeySlot slot{ HotkeySlot::kKeyboardMouse };
		// Adds an unbind button while bound.
		bool allowClear{ true };
		// False shows the binding and starts no capture.
		bool captureEnabled{ true };
		// Zero or less is the available width.
		float width{};
	};

	// Draws at the cursor. Returns the chord captured this frame, or an empty
	// chord when the binding was cleared.
	[[nodiscard]] std::optional<HotkeyChord> DrawKeyCapture(
		const KeyCaptureSpec& a_capture) noexcept;

	// Flags only; the strings are not checked.
	[[nodiscard]] DMUI_Result ValidateKeyCapture(
		const DMUI_KeyCaptureDescriptor& a_capture) noexcept;

	// As above for the ABI descriptor, across the width given. The id is set and
	// the display text, tooltip, and warning, null for none, are already
	// translated.
	[[nodiscard]] DMUI_KeyCaptureResult DrawKeyCapture(
		const DMUI_KeyCaptureDescriptor& a_capture);
}
