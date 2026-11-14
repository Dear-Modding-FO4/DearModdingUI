#pragma once

#include <DearModdingUI/CUIAPI.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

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
	// UNBALANCED_SCOPE unless the innermost open scope is a_kind.
	[[nodiscard]] DMUI_Result CloseInnermostScope(Scope a_kind) noexcept;

	// Skips id, font, and disabled scopes, which hold nothing of their own.
	[[nodiscard]] Scope InnermostContainer() noexcept;
	// The width or height a piece drawn here fills; zero when it keeps its own.
	[[nodiscard]] float FillWidth() noexcept;
	[[nodiscard]] float FillHeight() noexcept;

	// The id of the client whose page is drawing: the owner of its "$key" text.
	[[nodiscard]] std::string_view PageClientId() noexcept;

	// One per page draw callback: closes what the page left open.
	class PageScopes
	{
	public:
		// a_clientId must outlive the callback.
		explicit PageScopes(std::string_view a_clientId) noexcept;
		~PageScopes() noexcept;

		PageScopes(const PageScopes&) = delete;
		PageScopes& operator=(const PageScopes&) = delete;

		// Returns the innermost scope the page left open, or null.
		[[nodiscard]] const char* CloseLeftOpen() noexcept;

	private:
		size_t m_floor;
		size_t m_previousFloor;
		size_t m_previousHidden;
		std::string_view m_previousClientId;
	};
}
