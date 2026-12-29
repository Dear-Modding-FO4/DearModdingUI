#pragma once

#include <DearModdingUI/API.h>

#include <cstddef>

namespace DearModdingUI
{
	// A single-line input; a paste past a nonzero a_maximumBytes keeps what fits.
	[[nodiscard]] DMUI_Result DrawTextInput(
		const char* a_label,
		const char* a_hint,
		DMUI_TextBuffer& a_buffer,
		bool& a_changed,
		size_t a_maximumBytes = 0) noexcept;

	// The same input with the search icon, a clear button, and Escape to clear.
	[[nodiscard]] DMUI_Result DrawSearchField(
		const char* a_label,
		const char* a_hint,
		DMUI_TextBuffer& a_buffer,
		bool& a_changed,
		size_t a_maximumBytes = 0) noexcept;

	// The state is rewritten whatever the result.
	[[nodiscard]] DMUI_Result DrawTextEditor(
		const char* a_label,
		DMUI_TextBuffer& a_buffer,
		const DMUI_TextInputOptions& a_options,
		DMUI_TextInputState& a_state) noexcept;
}
