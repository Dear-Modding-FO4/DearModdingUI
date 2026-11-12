#pragma once

#include <DearModdingUI/API.h>

#include <imgui/imgui.h>

namespace DearModdingUI
{
	// The search look around one input; draw the input while it is alive.
	class SearchFrame
	{
	public:
		SearchFrame() noexcept;
		~SearchFrame() noexcept;

		SearchFrame(const SearchFrame&) = delete;
		SearchFrame& operator=(const SearchFrame&) = delete;

	private:
		ImVec2 m_cursor;
		float m_frameHeight;
	};

	// A single-line input; a paste past a nonzero a_maximumBytes keeps what fits.
	[[nodiscard]] DMUI_Result DrawTextInput(
		const char* a_label,
		const char* a_hint,
		DMUI_TextBuffer& a_buffer,
		bool& a_changed,
		size_t a_maximumBytes = 0) noexcept;

	// The caller reads the buffer and writes it back; the state is always rewritten.
	[[nodiscard]] DMUI_Result DrawTextEditor(
		const char* a_label,
		DMUI_TextBuffer& a_buffer,
		const DMUI_TextInputOptions& a_options,
		DMUI_TextInputState& a_state) noexcept;
}
