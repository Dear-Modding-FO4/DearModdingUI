#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/host/Actions.h>

#include <optional>

namespace DearModdingUI
{
	// Edits nothing itself: the caller applies the chord it returns.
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
	};

	// The chord captured this frame; an empty one when the binding was cleared.
	[[nodiscard]] std::optional<HotkeyChord> DrawKeyCapture(
		const KeyCaptureSpec& a_capture) noexcept;

	// The slot and flags; the strings are not checked.
	[[nodiscard]] DMUI_Result ValidateKeyCapture(
		const DMUI_KeyCaptureDescriptor& a_capture) noexcept;

	// The same for the ABI descriptor; its text is already translated.
	[[nodiscard]] DMUI_KeyCaptureResult DrawKeyCapture(
		const DMUI_KeyCaptureDescriptor& a_capture);
}
