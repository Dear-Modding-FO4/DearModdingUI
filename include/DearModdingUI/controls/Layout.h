#pragma once

#include <DearModdingUI/API.h>

#include <cstdint>
#include <span>

// The host places and sizes every cell, so a client never computes a width.
namespace DearModdingUI::Layout
{
	// False when the window draws nothing; then nothing is open.
	[[nodiscard]] bool Begin(
		const char* a_id,
		DMUI_LayoutDirection a_direction,
		std::span<const DMUI_LayoutCell> a_cells) noexcept;
	// False for a column that has no cell left.
	[[nodiscard]] bool NextCell() noexcept;
	void End() noexcept;

	// For a piece drawn straight into the innermost layout's open cell:

	// The width to fill: a FILL or UNITS cell of a line, any cell of a column.
	[[nodiscard]] float FillWidth() noexcept;
	// The height to fill, in a FILL or UNITS cell of a column.
	[[nodiscard]] float FillHeight() noexcept;
	// The height from the cursor to the bottom of the line.
	[[nodiscard]] float StretchHeight() noexcept;
	// How much of a piece's height was stretch, so the line does not grow by it.
	void NoteStretch(float a_extra) noexcept;
}
