#define DMUI_HOST_EXPORTS
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/host/ModalCoordinator.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/Hotkeys.h>
#include <DearModdingUI/host/ImGuiRecovery.h>
#include <DearModdingUI/host/UIAdapter.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/controls/SettingsTable.h>
#include "HostAPIEntries.h"
#include "HostContext.h"

#include <Support/Runtime.h>

#include <REX/REX.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <intrin.h>
#include <string_view>

#ifndef IMGUI_HAS_DOCK
#error "DearModdingUI requires the pinned Dear ImGui docking build"
#endif

namespace DearModdingUI
{
	using namespace std::literals;

	namespace
	{
		using namespace HostAPIInternal;
		using namespace HostInternal;

		struct ClientCallbackIdentity
		{
			const char* kind{ "unknown" };
			uint64_t handle{ 0 };
			std::string_view id{ "<unknown>" };
			std::string_view displayName{ "<unknown>" };
			std::string_view clientId{ "<unknown>" };
			std::string_view clientDisplayName{ "<unknown>" };
		};

		// Pages and actions draw inside the frame, so isolate the host's frame state.
		void LogImGuiRecovery(
			const ClientCallbackIdentity& a_identity,
			const ImGuiRecoveryResult& a_recovery) noexcept
		{
			if (!a_recovery.Repaired())
				return;

			const auto& before = a_recovery.before;
			const auto& after = a_recovery.after;
			REX::ERROR(
				"DearModdingUI: {} callback {} [id \"{}\" (\"{}\"), "
				"client \"{}\" (\"{}\")] required ImGui recovery "
				"(windows {}->{}, tables {}->{}, IDs {}->{}, trees {}->{}, "
				"colors {}->{}, style vars {}->{}, fonts {}->{}, focus scopes {}->{}, "
				"groups {}->{}, item flags {}->{}, popups {}->{}, disabled {}->{}, "
				"client style vars {}->{}, panels {}->{})"sv,
				a_identity.kind,
				a_identity.handle,
				a_identity.id,
				a_identity.displayName,
				a_identity.clientId,
				a_identity.clientDisplayName,
				before.windows,
				after.windows,
				before.tables,
				after.tables,
				before.ids,
				after.ids,
				before.trees,
				after.trees,
				before.colors,
				after.colors,
				before.styleVariables,
				after.styleVariables,
				before.fonts,
				after.fonts,
				before.focusScopes,
				after.focusScopes,
				before.groups,
				after.groups,
				before.itemFlags,
				after.itemFlags,
				before.popups,
				after.popups,
				before.disabled,
				after.disabled,
				before.layout.styles,
				after.layout.styles,
				before.layout.panels,
				after.layout.panels);
		}

		template <class InvokeCallback, class DisableCallback>
		[[nodiscard]] bool InvokeClientCallback(
			const ClientCallbackIdentity& a_identity,
			InvokeCallback&& a_invoke,
			DisableCallback&& a_disable) noexcept
		{
			auto recovery = ImGuiRecoverySnapshot::Capture();
			if (!recovery)
			{
				g_clientFontPushes.clear();
				a_disable();
				REX::ERROR(
					"DearModdingUI: {} callback {} [id \"{}\" (\"{}\"), "
					"client \"{}\" (\"{}\")] could not be isolated and was disabled"sv,
					a_identity.kind,
					a_identity.handle,
					a_identity.id,
					a_identity.displayName,
					a_identity.clientId,
					a_identity.clientDisplayName);
				return false;
			}
			const auto result = [&]() {
				const UI::DrawListClipScope clips;
				const UI::ListClipperScope clippers;
				const auto invoked = a_invoke();
				return invoked == DMUI_RESULT_OK && !clips.Balanced() ?
					DMUI_RESULT_INVALID_ARGUMENT : invoked;
			}();
			if (result != DMUI_RESULT_OK)
			{
				const auto recovered = recovery->RecoverFailure();
				a_disable();
				LogImGuiRecovery(a_identity, recovered);
				g_clientFontPushes.clear();
				REX::ERROR(
					"DearModdingUI: {} callback {} [id \"{}\" (\"{}\"), "
					"client \"{}\" (\"{}\")] failed with {} and was disabled"sv,
					a_identity.kind,
					a_identity.handle,
					a_identity.id,
					a_identity.displayName,
					a_identity.clientId,
					a_identity.clientDisplayName,
					DMUI_ResultToString(result));
				return false;
			}
			const auto recovered = recovery->RecoverAfterCallback();
			LogImGuiRecovery(a_identity, recovered);
			g_clientFontPushes.clear();
			return result == DMUI_RESULT_OK;
		}

		// Observers run outside the host frame, so there is nothing to isolate.
		template <class InvokeCallback>
		[[nodiscard]] bool InvokeNonDrawingClientCallback(
			const ClientCallbackIdentity& a_identity,
			InvokeCallback&& a_invoke) noexcept
		{
			const auto result = a_invoke();
			if (result == DMUI_RESULT_CALLBACK_FAILED)
			{
				REX::ERROR(
					"DearModdingUI: {} callback {} [id \"{}\" (\"{}\"), "
					"client \"{}\" (\"{}\")] failed and was disabled"sv,
					a_identity.kind,
					a_identity.handle,
					a_identity.id,
					a_identity.displayName,
					a_identity.clientId,
					a_identity.clientDisplayName);
				return false;
			}
			return result == DMUI_RESULT_OK;
		}
	}

	const DMUI_HostAPI& HostAPI() noexcept
	{
		// /EHsc SEH would bypass registry lock destructors, so entry points stay direct.
		static const DMUI_HostAPI api{
			DMUI_ABI_MAJOR,
			&UI::API(),
			&ApiRegisterClient,
			&ApiRegisterPage,
			&ApiQueryState,
			&ApiRequestFrame,
			&ApiReleaseFrame,
			&ApiIsMenuVisible,
			&ApiSelectPage,
			&ApiAttachSwapChain,
			&ApiRegisterAction,
			&ApiSetStatus,
			&ApiPushFont,
			&ApiPopFont,
			&ApiDrawSectionHeader,
			&ApiDrawSearchInput,
			&ApiDrawCollapsingSectionHeader,
			&ApiDrawSettingsActionButton,
			&ApiSettingsActionButtonWidth,
			&ApiSettingsActionButtonExtent,
			&ApiRegisterFrameObserver,
			&ApiQueryVideoMemory,
			&ApiDrawBulletText,
			&ApiRegisterHotkeyAction,
			&ApiQueryHotkeyBinding,
			&ApiUnregisterHotkeyAction,
			&ApiBeginSettingsTable,
			&ApiBeginSettingsRow,
			&ApiEndSettingsRow,
			&ApiEndSettingsTable,
			&ApiBeginSettingsRowEx,
			&ApiRegisterPageActivityObserver,
			&ApiDrawLinkRow,
			&ApiDrawFaq,
			&ApiReportDiagnostic,

			&ApiSetHotkeyActionEnabled,
			&ApiImportD3D11Image,

			&ApiReleaseImage,
			&ApiQueryImage,
			&ApiConfigureOverlay,
			&ApiQueryOverlay,
			&ApiResetOverlay,
			&ApiPostNotification,

			&ApiRequestDialog,
			&ApiPollDialogEvent,
			&ApiResolveDialogSubmission,
			&ApiCancelDialog,
			&ApiCreateImage,
			&ApiUpdateImage,
			&ApiRegisterCategory,
			&ApiOpenExternal,

			&ApiResolveIconGlyph,
			&ApiBeginField,
			&ApiSetFieldFeedback,
			&ApiEndField,
			&ApiDrawTextView,
			&ApiDrawSearchInputBuffer,
			&ApiLoadImageFile,
			&ApiRequestOverlayFocus,
			&ApiReleaseOverlayFocus,
			&ApiQueryOverlayFocus,
			&ApiResolveText
		};
		return api;
	}

	void Initialize() noexcept
	{
		auto& service = GetService();
		auto expected = DMUI_HOST_STATE_NOT_INITIALIZED;
		service.state.compare_exchange_strong(
			expected,
			DMUI_HOST_STATE_WAITING_FOR_PRESENT,
			std::memory_order_acq_rel);
	}

	void SetBackendUnavailable(DMUI_UnavailableReason a_reason) noexcept
	{
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state == DMUI_HOST_STATE_UNAVAILABLE)
			return;
		service.unavailableReason.store(a_reason, std::memory_order_release);
		service.state.store(DMUI_HOST_STATE_UNAVAILABLE, std::memory_order_release);
		service.overlayFocus.End(DMUI_OVERLAY_FOCUS_END_HOST_UNAVAILABLE);
		SetMenuVisibleState(service, false);
	}

	void DeferBackendUnavailable(DMUI_UnavailableReason a_reason) noexcept
	{
		GetService().deferredUnavailableReason.store(a_reason, std::memory_order_release);
	}

	bool BeginBackendInitialization() noexcept
	{
		auto& service = GetService();
		auto expected = DMUI_HOST_STATE_WAITING_FOR_PRESENT;
		if (!service.state.compare_exchange_strong(
				expected,
				DMUI_HOST_STATE_INITIALIZING,
				std::memory_order_acq_rel))
			return expected == DMUI_HOST_STATE_INITIALIZING ||
				expected == DMUI_HOST_STATE_READY;
		// Initialization waits for game data, so the game has read its INIs.
		Localization::EnableGameLanguage();
		if (!service.registry.Freeze())
		{
			FailBackendInitialization();
			return false;
		}
		if (service.deferredUnavailableReason.load(std::memory_order_acquire) !=
			DMUI_UNAVAILABLE_NONE)
		{
			FailBackendInitialization();
			return false;
		}
		return true;
	}

	void CompleteBackendInitialization(void*) noexcept
	{
		auto& service = GetService();
		auto expected = DMUI_HOST_STATE_INITIALIZING;
		if (!service.state.compare_exchange_strong(
				expected,
				DMUI_HOST_STATE_READY,
				std::memory_order_acq_rel))
			return;

		const DMUI_HostReadyInfo info{
			DMUI_ABI_MAJOR
		};
		service.registry.NotifyReady(info);
	}

	void FailBackendInitialization() noexcept
	{
		auto& service = GetService();
		if (service.state.exchange(
				DMUI_HOST_STATE_UNAVAILABLE,
				std::memory_order_acq_rel) == DMUI_HOST_STATE_UNAVAILABLE)
			return;
		service.unavailableReason.store(
			DMUI_UNAVAILABLE_BACKEND_FAILED,
			std::memory_order_release);
		service.overlayFocus.End(DMUI_OVERLAY_FOCUS_END_HOST_UNAVAILABLE);
		SetMenuVisibleState(service, false);
		if (service.registry.IsOpen())
			(void)service.registry.Freeze();
		service.registry.NotifyUnavailable(DMUI_UNAVAILABLE_BACKEND_FAILED);
	}

	bool NeedsFrame() noexcept
	{
		auto& service = GetService();
		return service.menuVisible.load(std::memory_order_acquire) ||
			service.registry.DemandedOverlayCount() != 0 ||
			PresentationServices::HasFrameDemand();
	}

	bool HasSettingsPages() noexcept
	{
		return GetService().registry.HasSettingsPages();
	}

	bool IsMenuVisible() noexcept
	{
		return GetService().menuVisible.load(std::memory_order_acquire);
	}

	DMUI_HostState CurrentHostState() noexcept
	{
		return GetService().state.load(std::memory_order_acquire);
	}

	HostInputMode CurrentInputMode() noexcept
	{
		return IsMenuVisible() ? HostInputMode::kShell :
			GetService().overlayFocus.IsActive() ? HostInputMode::kOverlayFocus :
			HostInputMode::kGameplay;
	}

	DMUI_PageHandle PointerOwnerPage() noexcept
	{
		return IsMenuVisible() ? DMUI_INVALID_PAGE_HANDLE : GetService().overlayFocus.Holder();
	}

	HotkeyContextState CurrentHotkeyContext(bool a_gameplaySafe) noexcept
	{
		const auto dialog = PresentationServices::HasActiveDialog();
		const auto mode = CurrentInputMode();
		// A hidden shell keeps its last modal state until the next frame.
		return { mode, dialog, a_gameplaySafe,
			mode != HostInputMode::kGameplay && !dialog && ModalCoordinator::HasModal() };
	}

	void EndOverlayFocus(DMUI_OverlayFocusEndReason a_reason) noexcept
	{
		GetService().overlayFocus.End(a_reason);
	}

	DMUI_Result SetMenuVisible(bool a_visible) noexcept
	{
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state != DMUI_HOST_STATE_READY)
			return StateResult(state);
		SetMenuVisibleState(service, a_visible);
		return DMUI_RESULT_OK;
	}

	void CloseMenu() noexcept
	{
		SetMenuVisibleState(GetService(), false);
	}

	DMUI_PageHandle SelectedPage() noexcept
	{
		return GetService().selectedPage.load(std::memory_order_acquire);
	}

	void ClearPageSelection(DMUI_PageHandle a_page) noexcept
	{
		auto& selected = GetService().selectedPage;
		selected.compare_exchange_strong(
			a_page,
			DMUI_INVALID_PAGE_HANDLE,
			std::memory_order_acq_rel);
	}

	void SetActivePage(DMUI_PageHandle a_page) noexcept
	{
		SetActivePageState(GetService(), a_page);
	}

	bool DrawPage(DMUI_PageHandle a_page) noexcept
	{
		auto& service = GetService();
		const auto& pages = service.registry.OrderedPages();
		const auto page = std::ranges::find(
			pages,
			a_page,
			&RegisteredPage::handle);
		const auto client = page != pages.end() ? page->client : DMUI_INVALID_CLIENT_HANDLE;
		const SettingsTable::ClientCallbackGuard settingsTableGuard{
			client,
			page != pages.end() &&
				page->kind == DMUI_PAGE_KIND_SETTINGS
		};
		const RenderExecution::ClientGuard executionGuard{
			client,
			true,
			a_page
		};
		const auto identity = page != pages.end() ?
			ClientCallbackIdentity{
				"page",
				a_page,
				page->id,
				page->displayName,
				page->clientId,
				page->clientDisplayName
			} :
			ClientCallbackIdentity{ "page", a_page };
		ModalCoordinator::TouchPage(a_page);
		const auto drawn = InvokeClientCallback(
			identity,
			[&]() noexcept {
				const auto result = service.registry.InvokePage(a_page);
				return ModalCoordinator::HasBracket({ client, a_page }) ?
					DMUI_RESULT_INVALID_ARGUMENT : result;
			},
			[&]() noexcept {
				service.registry.MarkPageFailed(a_page);
				service.overlayFocus.EndPage(a_page, DMUI_OVERLAY_FOCUS_END_CALLBACK_FAILED);
			});
		if (!drawn)
		{
			ModalCoordinator::ClosePage(a_page);
			PresentationServices::AbandonDialog(client, a_page);
		}
		return drawn;
	}

	bool PageFailed(DMUI_PageHandle a_page) noexcept
	{
		// Sidebar rows ask every frame; derive the set once per registry change.
		thread_local Support::Derived<uint64_t, std::vector<DMUI_PageHandle>> usable;
		const auto& registry = GetService().registry;
		return !std::ranges::binary_search(
			usable.Get(registry.Revision(), [&]() noexcept { return registry.UsablePages(); }),
			a_page);
	}

	bool InvokeAction(DMUI_ActionHandle a_action) noexcept
	{
		auto& service = GetService();
		const auto& actions = service.registry.OrderedActions();
		const auto action = std::ranges::find(
			actions,
			a_action,
			&RegisteredAction::handle);
		const auto identity = action != actions.end() ?
			ClientCallbackIdentity{
				"action",
				a_action,
				action->id,
				action->displayLabel,
				action->clientId,
				action->clientDisplayName
			} :
			ClientCallbackIdentity{ "action", a_action };
		const RenderExecution::ClientGuard executionGuard{
			action != actions.end() ?
			action->client :
			DMUI_INVALID_CLIENT_HANDLE,
			true
		};
		return InvokeClientCallback(
			identity,
			[&]() noexcept {
				return service.registry.InvokeAction(a_action);
			},
			[&]() noexcept {
				service.registry.MarkActionFailed(a_action);
			});
	}

	bool ActionFailed(DMUI_ActionHandle a_action) noexcept
	{
		return GetService().registry.ActionFailed(a_action);
	}

	void ObserveFrame() noexcept
	{
		auto& service = GetService();
		auto& registry = service.registry;
		if (!service.menuVisible.load(std::memory_order_acquire))
			SetActivePageState(service, DMUI_INVALID_PAGE_HANDLE);
		if (service.state.load(std::memory_order_acquire) != DMUI_HOST_STATE_READY)
			return;
		Hotkeys::DispatchQueued();
		if (!registry.HasActiveFrameObservers())
			return;
		for (const auto& observer : registry.OrderedFrameObservers())
		{
			if (observer.callbackFailed)
				continue;
			const auto* client = registry.Navigation().FindClient(observer.client);
			const auto identity = client ?
				ClientCallbackIdentity{
					"frame observer",
					observer.handle,
					"<unnamed>",
					"Frame observer",
					client->id,
					client->displayName
				} :
				ClientCallbackIdentity{
					"frame observer",
					observer.handle,
					"<unnamed>",
					"Frame observer"
				};
			if (!InvokeNonDrawingClientCallback(
					identity,
					[&]() noexcept {
						const RenderExecution::ClientGuard executionGuard{
							observer.client,
							false
						};
						return registry.InvokeFrameObserver(observer.handle);
					}))
				PresentationServices::AbandonDialog(observer.client, DMUI_INVALID_PAGE_HANDLE);
		}
	}

	void DrawDemandedOverlays() noexcept
	{
		using enum PresentationServices::ManagedOverlayInput;
		auto& service = GetService();
		auto& registry = service.registry;
		const auto unfocusedInput = IsMenuVisible() ? kArrangement : kPassive;
		for (const auto& page : registry.OrderedPages())
		{
			if (page.kind == DMUI_PAGE_KIND_OVERLAY &&
				registry.IsFrameDemanded(page.handle))
			{
				const auto focus = service.overlayFocus.Observe(page.handle);
				const auto managed =
					PresentationServices::BeginManagedOverlay(
						page.client,
						page.handle,
						page.imguiLabel,
						focus == OverlayPageFocus::kGranted ? kFocusGranted :
						focus == OverlayPageFocus::kFocused ? kFocused :
						unfocusedInput);
				if (managed !=
					PresentationServices::ManagedOverlayBeginResult::kNotConfigured)
				{
					if (managed ==
						PresentationServices::ManagedOverlayBeginResult::kVisible)
						(void)DrawPage(page.handle);
					PresentationServices::EndManagedOverlay();
				}
				else
					(void)DrawPage(page.handle);
			}
		}
	}

	const std::vector<RegisteredClient>& RegisteredClients() noexcept
	{
		return GetService().registry.RegisteredClients();
	}

	const std::vector<RegisteredPage>& OrderedPages() noexcept
	{
		return GetService().registry.OrderedPages();
	}

	const std::vector<RegisteredAction>& OrderedActions() noexcept
	{
		return GetService().registry.OrderedActions();
	}

	const NavigationModel& Navigation() noexcept
	{
		return GetService().registry.Navigation();
	}

	DMUI_Result SetHostStatus(
		DMUI_StatusSeverity a_severity,
		std::string_view a_message) noexcept
	{
		return GetService().status.Set(
			StatusOwnerKind::kHost,
			kHostDisplayName,
			a_severity,
			a_message);
	}

	std::optional<StatusMessage> CurrentStatus() noexcept
	{
		return GetService().status.Snapshot();
	}

	std::vector<ClientStatus> CurrentClientStatuses() noexcept
	{
		return GetService().status.SnapshotClientStatuses();
	}

	std::vector<ClientDiagnosticSnapshot> CurrentClientDiagnostics() noexcept
	{
		return GetService().diagnostics.Snapshots();
	}

	bool DismissStatus(uint64_t a_generation) noexcept
	{
		return GetService().status.Dismiss(a_generation);
	}

	HostStateRevision CurrentHostStateRevision() noexcept
	{
		const auto& service = GetService();
		return {
			service.registry.Revision(),
			service.status.Revision(),
			service.diagnostics.Revision()
		};
	}

}

DMUI_EXPORT const DMUI_HostAPI* DMUI_CALL DMUI_GetAPI(
	uint32_t a_requestedAbiVersion) noexcept
{
	if (!DearModdingUI::ServesAbiVersion(a_requestedAbiVersion))
	{
		// A mismatched client cannot describe itself, so name its module.
		const auto plugin = DearModdingUI::Support::GetModuleNameAt(_ReturnAddress());
		REX::WARN(
			"DearModdingUI ABI mismatch: {} requires {}.{}, host provides {}.{}",
			plugin.empty() ? std::string_view{ "<unknown plugin>" } : plugin,
			DMUI_ABI_VERSION_MAJOR(a_requestedAbiVersion),
			DMUI_ABI_VERSION_MINOR(a_requestedAbiVersion),
			DMUI_ABI_MAJOR,
			DMUI_ABI_MINOR);
		return nullptr;
	}
	return &DearModdingUI::HostAPI();
}
