#pragma once

#include <DearModdingUI/API.h>

#include <string>

namespace DearModdingUI
{
	// Lends a string as a buffer that grows. It pads the string, so read Text().
	class StringBuffer
	{
	public:
		explicit StringBuffer(std::string& a_text);

		StringBuffer(const StringBuffer&) = delete;
		StringBuffer& operator=(const StringBuffer&) = delete;

		[[nodiscard]] DMUI_TextBuffer& Native() noexcept { return m_native; }
		[[nodiscard]] const char* Text() const noexcept { return m_text.c_str(); }

	private:
		std::string& m_text;
		DMUI_TextBuffer m_native{};
	};

	// One line with the search icon, a clear button, and Escape to clear.
	[[nodiscard]] DMUI_Result DrawSearchField(
		const char* a_label,
		const char* a_hint,
		DMUI_TextBuffer& a_buffer,
		bool& a_changed) noexcept;

	// The state is rewritten whatever the result.
	[[nodiscard]] DMUI_Result DrawTextEditor(
		const char* a_label,
		DMUI_TextBuffer& a_buffer,
		const DMUI_TextInputOptions& a_options,
		DMUI_TextInputState& a_state) noexcept;
}
