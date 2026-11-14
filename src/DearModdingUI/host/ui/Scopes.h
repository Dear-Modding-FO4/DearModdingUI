#pragma once

#include <DearModdingUI/CUIAPI.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <unordered_set>

// The stack behind every begin and end, and the check each call starts with.
namespace DearModdingUI::UI
{
	// The public scope kinds, and the field row that endField closes.
	enum class Scope : uint32_t
	{
		kNone = DMUI_UI_SCOPE_KIND_NONE,
		kSection = DMUI_UI_SCOPE_KIND_SECTION,
		kPanel = DMUI_UI_SCOPE_KIND_PANEL,
		kLayout = DMUI_UI_SCOPE_KIND_LAYOUT,
		kTable = DMUI_UI_SCOPE_KIND_TABLE,
		kDisabled = DMUI_UI_SCOPE_KIND_DISABLED,
		kFont = DMUI_UI_SCOPE_KIND_FONT,
		kID = DMUI_UI_SCOPE_KIND_ID,
		kPopup = DMUI_UI_SCOPE_KIND_POPUP,
		kTooltip = DMUI_UI_SCOPE_KIND_TOOLTIP,
		kField
	};

	[[nodiscard]] const char* ScopeName(Scope a_kind) noexcept;

	struct Call
	{
		DMUI_Result result{ DMUI_RESULT_OK };
		// False for a failed check, and inside a scope that reported not visible.
		bool draw{};
		// Draws nothing, but begins report visible so the page reaches its rows.
		bool probe{};

		[[nodiscard]] bool Refused() const noexcept { return result != DMUI_RESULT_OK; }
	};

	// A refused call opens nothing; one that may not draw still returns OK.
	[[nodiscard]] Call Enter(DMUI_ClientHandle a_client) noexcept;

	// Ends what the begin opened natively, also for a scope the client left open.
	using CloseScope = void (*)(uint64_t a_data) noexcept;

	// Opens a scope whose contents draw. On failure it is closed again.
	[[nodiscard]] DMUI_Result OpenScope(
		Scope a_kind,
		CloseScope a_close = nullptr,
		uint64_t a_data = 0) noexcept;
	// Opens a scope whose contents draw nothing, and returns a_result.
	[[nodiscard]] DMUI_Result OpenHiddenScope(
		Scope a_kind,
		DMUI_Result a_result = DMUI_RESULT_OK,
		CloseScope a_close = nullptr,
		uint64_t a_data = 0) noexcept;
	// Opens a row, whose contents draw even while the page is filtered.
	[[nodiscard]] DMUI_Result OpenRowScope(CloseScope a_close) noexcept;
	// Opens a collapsed section a reveal looks into; a_open is its open flag.
	[[nodiscard]] DMUI_Result OpenProbeScope(
		Scope a_kind,
		CloseScope a_close,
		bool* a_open) noexcept;
	// UNBALANCED_SCOPE unless the innermost open scope is a_kind.
	[[nodiscard]] DMUI_Result CloseInnermostScope(Scope a_kind) noexcept;

	// Skips id, font, and disabled scopes, which hold nothing of their own.
	[[nodiscard]] Scope InnermostContainer() noexcept;
	// The width or height a piece drawn here fills; zero when it keeps its own.
	[[nodiscard]] float FillWidth() noexcept;
	[[nodiscard]] float FillHeight() noexcept;

	// The id of the client whose page is drawing: the owner of its "$key" text.
	[[nodiscard]] std::string_view PageClientId() noexcept;

	// What one page draw is asked for; the views must outlive the callback.
	struct PageRequest
	{
		std::string_view clientId;
		// Rows are kept only when they hold this text; empty keeps every row.
		std::string_view search;
		bool changedOnly{};
		// The id of the row to open, scroll to, and highlight; empty for none.
		std::string_view reveal;
	};

	struct RowInfo
	{
		std::string_view id;
		std::string_view label;
		std::string_view help;
		// Matched by search and never shown.
		std::string_view words;
		bool changed{};
	};

	enum class RowFate : uint32_t
	{
		kDraw,
		// Draw it, scroll to it, and highlight it.
		kReveal,
		kHide
	};

	// Counts the row and says what this page draw does with it.
	[[nodiscard]] RowFate JudgeRow(const Call& a_call, const RowInfo& a_row) noexcept;
	// The page shows only matching rows, under the headers of their sections.
	[[nodiscard]] bool IsFiltering() noexcept;
	[[nodiscard]] bool IsRevealing() noexcept;
	// False when the same id scope already placed this field in this draw.
	[[nodiscard]] bool NotePlaced(std::string_view a_id) noexcept;

	// One per page draw callback: closes what the page left open.
	class PageScopes
	{
	public:
		explicit PageScopes(const PageRequest& a_request) noexcept;
		~PageScopes() noexcept;

		PageScopes(const PageScopes&) = delete;
		PageScopes& operator=(const PageScopes&) = delete;

		// Returns the innermost scope the page left open, or null.
		[[nodiscard]] const char* CloseLeftOpen() noexcept;

		// Rows the page reached, drawn or not.
		[[nodiscard]] uint32_t Rows() const noexcept { return m_page.rows; }
		// The reveal's row was drawn, so the reveal is over.
		[[nodiscard]] bool Revealed() const noexcept { return m_page.revealed; }

		struct Page
		{
			PageRequest request;
			uint32_t rows{};
			bool revealed{};
			std::unordered_set<uint32_t> placed;
		};

	private:
		Page m_page;
		Page* m_previousPage;
		size_t m_floor;
		size_t m_previousFloor;
		size_t m_previousHidden;
		size_t m_previousProbes;
		size_t m_previousRows;
	};
}
