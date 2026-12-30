#include "HostContext.h"

#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/ModalCoordinator.h>

#include <REX/REX.h>
#if !defined(DMUI_PREVIEW)
#include <RE/M/Main.h>
#endif

namespace DearModdingUI::HostInternal
{
	Service& GetService() noexcept
	{
		static Service service;
		return service;
	}

	void SetActivePageState(
		Service& a_service,
		DMUI_PageHandle a_page) noexcept
	{
		const auto previous =
			a_service.activePage.exchange(a_page, std::memory_order_acq_rel);
		if (previous != a_page)
		{
			(void)Actions::CancelCapture();
			ModalCoordinator::ClosePage(previous);
		}
		a_service.registry.NotifyPageActivity(previous, a_page);
	}

	void SetMenuVisibleState(Service& a_service, bool a_visible) noexcept
	{
		const auto wasVisible = a_service.menuVisible.exchange(a_visible, std::memory_order_acq_rel);
		if (a_visible || wasVisible)
			a_service.closingFrame.store(!a_visible, std::memory_order_release);
		if (a_visible)
		{
			HostSettings::RefreshGameColors();
			a_service.overlayFocus.End(DMUI_OVERLAY_FOCUS_END_SHELL_OPENED);
		}

#if !defined(DMUI_PREVIEW)
		// End only our own freeze; tfc 1 and other mods hold theirs across the menu.
		if (auto* main = RE::Main::GetSingleton())
		{
			if (!a_visible)
			{
				if (a_service.frozeGame.exchange(false, std::memory_order_acq_rel))
					main->freezeTime = false;
			}
			else if (!main->freezeTime && !HostSettings::Current().fallSoulsMode)
			{
				main->freezeTime = true;
				a_service.frozeGame.store(true, std::memory_order_release);
			}
		}
#endif

		if (!a_visible)
		{
			(void)Actions::CancelCapture();
			HostSettings::SetPageActive(false);
			ResetMenuEscapeRequest();
			PresentationServices::NotifyMenuClosed();
			ModalCoordinator::NotifyMenuClosed();
		}
	}

	DMUI_Result StateResult(DMUI_HostState a_state) noexcept
	{
		switch (a_state)
		{
		case DMUI_HOST_STATE_NOT_INITIALIZED:
			return DMUI_RESULT_HOST_NOT_INITIALIZED;
		case DMUI_HOST_STATE_READY:
			return DMUI_RESULT_OK;
		case DMUI_HOST_STATE_UNAVAILABLE:
			return GetService().unavailableReason.load(std::memory_order_acquire) ==
					DMUI_UNAVAILABLE_HOST_DISABLED ?
				DMUI_RESULT_HOST_DISABLED :
				DMUI_RESULT_BACKEND_FAILED;
		default:
			return DMUI_RESULT_HOST_NOT_READY;
		}
	}

	DMUI_Result ValidateReadyClient(DMUI_ClientHandle a_client) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state != DMUI_HOST_STATE_READY)
			return StateResult(state);
		return service.registry.ValidateClient(a_client);
	}

	DMUI_Result RegistrationResult(DMUI_HostState a_state) noexcept
	{
		switch (a_state)
		{
		case DMUI_HOST_STATE_WAITING_FOR_PRESENT:
			return DMUI_RESULT_OK;
		case DMUI_HOST_STATE_INITIALIZING:
		case DMUI_HOST_STATE_READY:
			return DMUI_RESULT_REGISTRATION_CLOSED;
		default:
			return StateResult(a_state);
		}
	}
}
