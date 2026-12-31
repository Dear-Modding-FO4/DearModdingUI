#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/host/Diagnostics.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/Registry.h>
#include <DearModdingUI/host/Status.h>
#include <Support/Message.h>

#include <format>
#include <optional>
#include <string>
#include <string_view>

#ifndef DMUI_VERSION
#error "DMUI_VERSION must be supplied by the host build."
#endif

namespace DearModdingUI
{
	inline constexpr std::string_view kHostDisplayName{ "Evil Modding" };
	// The row the game's start menus show for opening the host.
	inline constexpr Support::Phrase kMenuEntryLabel{ "$DMUI_MenuEntry", "DMUI" };
	inline constexpr std::string_view kHostVersion{ DMUI_VERSION };

	[[nodiscard]] inline std::string ClientVersionText(uint32_t a_version)
	{
		return std::format("{}.{}", a_version >> 16, a_version & 0xFFFFu);
	}

	// Older minors of this major see a prefix of the current tables.
	[[nodiscard]] constexpr bool ServesAbiVersion(uint32_t a_requested) noexcept
	{
		return DMUI_ABI_VERSION_MAJOR(a_requested) == DMUI_ABI_MAJOR &&
			DMUI_ABI_VERSION_MINOR(a_requested) <= DMUI_ABI_MINOR;
	}

	[[nodiscard]] const DMUI_HostAPI& HostAPI() noexcept;

	void Initialize() noexcept;
	void SetBackendUnavailable(DMUI_UnavailableReason a_reason) noexcept;
	void DeferBackendUnavailable(DMUI_UnavailableReason a_reason) noexcept;
	[[nodiscard]] bool BeginBackendInitialization() noexcept;
	void CompleteBackendInitialization(void* a_imguiContext) noexcept;
	void FailBackendInitialization() noexcept;
	[[nodiscard]] bool NeedsFrame() noexcept;
	[[nodiscard]] bool HasSettingsPages() noexcept;
	[[nodiscard]] bool IsMenuVisible() noexcept;
	// Also true for one frame after the menu closes, which ends an open edit.
	[[nodiscard]] bool ShellNeedsFrame() noexcept;
	[[nodiscard]] bool TakeClosingFrame() noexcept;
	[[nodiscard]] DMUI_HostState CurrentHostState() noexcept;
	[[nodiscard]] HostInputMode CurrentInputMode() noexcept;
	// False while a focused overlay asks to keep the game running.
	[[nodiscard]] bool InputPausesGame() noexcept;
	// Overlay focus owns world pointer input unless the shell is open.
	[[nodiscard]] DMUI_PageHandle PointerOwnerPage() noexcept;
	[[nodiscard]] HotkeyContextState CurrentHotkeyContext(bool a_gameplaySafe) noexcept;
	void EndOverlayFocus(DMUI_OverlayFocusEndReason a_reason) noexcept;
	[[nodiscard]] DMUI_Result SetMenuVisible(bool a_visible) noexcept;
	void CloseMenu() noexcept;
	[[nodiscard]] DMUI_PageHandle SelectedPage() noexcept;
	void ClearPageSelection(DMUI_PageHandle a_page) noexcept;
	void SetActivePage(DMUI_PageHandle a_page) noexcept;
	[[nodiscard]] bool DrawPage(DMUI_PageHandle a_page) noexcept;
	[[nodiscard]] bool PageFailed(DMUI_PageHandle a_page) noexcept;
	// Queues the action's callback for the end of the frame.
	void PressAction(DMUI_ActionHandle a_action) noexcept;
	void ObserveFrame() noexcept;
	void DrawDemandedOverlays() noexcept;
	[[nodiscard]] const std::vector<RegisteredClient>& RegisteredClients() noexcept;
	[[nodiscard]] const std::vector<RegisteredPage>& OrderedPages() noexcept;
	[[nodiscard]] const std::vector<RegisteredAction>& OrderedActions() noexcept;
	[[nodiscard]] const NavigationModel& Navigation() noexcept;
	[[nodiscard]] DMUI_Result SetHostStatus(
		DMUI_Severity a_severity,
		std::string_view a_message) noexcept;
	void ReportClientProblemArgs(
		DMUI_ClientHandle a_client,
		DMUI_Severity a_severity,
		std::string_view a_scope,
		std::string_view a_format,
		std::format_args a_arguments) noexcept;
	// Puts a line on the client's diagnostics, where its author looks first.
	template <class... Arguments>
	void ReportClientProblem(
		DMUI_ClientHandle a_client,
		DMUI_Severity a_severity,
		std::string_view a_scope,
		std::format_string<Arguments...> a_format,
		Arguments&&... a_arguments) noexcept
	{
		ReportClientProblemArgs(
			a_client, a_severity, a_scope, a_format.get(), std::make_format_args(a_arguments...));
	}
	[[nodiscard]] std::optional<StatusMessage> CurrentStatus() noexcept;
	[[nodiscard]] std::vector<ClientStatus> CurrentClientStatuses() noexcept;
	[[nodiscard]] std::vector<ClientDiagnosticSnapshot>
		CurrentClientDiagnostics() noexcept;
	[[nodiscard]] bool DismissStatus(uint64_t a_generation) noexcept;

	// Changes whenever registry, status, or diagnostic snapshots may differ.
	struct HostStateRevision
	{
		uint64_t registry{};
		uint64_t status{};
		uint64_t diagnostics{};

		[[nodiscard]] bool operator==(const HostStateRevision&) const noexcept = default;
	};

	[[nodiscard]] HostStateRevision CurrentHostStateRevision() noexcept;
}
