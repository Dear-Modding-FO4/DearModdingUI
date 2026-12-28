#pragma once

#include <DearModdingUI/API.h>
#include <imgui/imgui.h>

namespace DearModdingUI::ModalCoordinator
{
	struct Owner
	{
		DMUI_ClientHandle client{};
		DMUI_PageHandle page{};
		bool operator==(const Owner&) const noexcept = default;
	};

	// Render-thread state; notification and modal queries also support input threads.
	[[nodiscard]] bool ReserveDialog(DMUI_DialogHandle a_dialog) noexcept;
	void ReleaseDialog() noexcept;
	[[nodiscard]] ImGuiID DialogPopupId(DMUI_DialogHandle a_dialog) noexcept;
	[[nodiscard]] bool BeginDialog(DMUI_DialogHandle a_dialog, const char* a_title, bool* a_open);
	struct PopupPlacement
	{
		ImVec2 position;
		ImVec2 pivot;
	};

	// Clears a_open once the popup is dismissed or the host closed it itself.
	[[nodiscard]] bool BeginPopup(
		Owner a_owner, const char* a_id, bool& a_open, const PopupPlacement* a_placement);
	void EndPopup() noexcept;
	// For a begin that draws nothing: the popup stays as it is.
	void KeepPopup(Owner a_owner, const char* a_id) noexcept;
	void ClosePage(DMUI_PageHandle a_page) noexcept;
	void ClosePages() noexcept;
	void NotifyMenuClosed() noexcept;
	void BeginFrame() noexcept;
	void TouchPage(DMUI_PageHandle a_page) noexcept;
	void FinishFrame() noexcept;
	void Dismiss(ImGuiID a_id, size_t a_depth) noexcept;
	[[nodiscard]] bool HasModal() noexcept;
}
