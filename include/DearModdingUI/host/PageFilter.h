#pragma once

#include <DearModdingUI/API.h>

#include <cstdint>
#include <string>
#include <string_view>

// What the host keeps per page for its rows: search, changed only, reveal.
namespace DearModdingUI::PageFilter
{
	// What one draw of a page is asked for; the views last until EndDraw.
	struct Request
	{
		// Case-folded.
		std::string_view search;
		bool changedOnly{};
		std::string_view reveal;
	};

	// Any thread. The row is revealed the next time the page draws.
	void RequestReveal(DMUI_PageHandle a_page, std::string_view a_rowId) noexcept;

	// Render thread, around one page draw.
	[[nodiscard]] Request BeginDraw(DMUI_PageHandle a_page) noexcept;
	void EndDraw(DMUI_PageHandle a_page, uint32_t a_rows, bool a_revealed) noexcept;
	// True for the row a reveal reached a moment ago, on the page now drawing.
	[[nodiscard]] bool IsHighlighted(std::string_view a_rowId) noexcept;

	// Search and "Changed only", above a menu page that has rows.
	void DrawBar(DMUI_PageHandle a_page, bool a_declaresRows) noexcept;
	// In place of the rows, when the filter hides every one of them.
	void DrawNoMatches(DMUI_PageHandle a_page) noexcept;

#if defined(DMUI_PREVIEW)
	// What a page starts with when the preview first shows it.
	void ConfigurePreview(std::string a_search, bool a_changedOnly, std::string a_reveal) noexcept;
#endif
}
