#pragma once

#include <DearModdingUI/API.h>

#include <cstdint>
#include <span>

// A layout whose cells are a table's, drawing only the rows on screen.
namespace DearModdingUI::Table
{
	struct Spec
	{
		const char* id{};
		// In this build's layout, with the labels already translated.
		std::span<const DMUI_TableColumn> columns;
		DMUI_TableFlags flags{};
		// Zero: the caller draws every row.
		uint32_t rowCount{};
		// Scrolls the rows inside this height; zero shows them all.
		float height{};
	};

	// Fills a_result either way; false when nothing was opened.
	[[nodiscard]] bool Begin(const Spec& a_table, DMUI_TableResult& a_result) noexcept;
	// a_background is 0xRRGGBBAA; zero draws none.
	void NextCell(uint32_t a_background) noexcept;
	void End() noexcept;

	// The width a piece drawn straight into a FILL or UNITS column fills.
	[[nodiscard]] float FillWidth() noexcept;
}
