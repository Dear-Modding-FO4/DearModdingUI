#include "HostAPIEntries.h"
#include "HostContext.h"

#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/FieldRegistry.h>
#include <DearModdingUI/host/PageFilter.h>
#include <DearModdingUI/host/SwapChainAttachment.h>
#include <Platform/rendering/PlatformImGui.h>
#include <Support/BoundedString.h>
#include <Support/SizedStruct.h>

#include <REX/REX.h>

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <string_view>

namespace DearModdingUI::HostAPIInternal
{
	using namespace HostInternal;
	using namespace std::literals;

	namespace
	{
		[[nodiscard]] bool HostUnavailable(DMUI_Result a_result) noexcept
		{
			return a_result == DMUI_RESULT_HOST_NOT_INITIALIZED ||
				a_result == DMUI_RESULT_HOST_NOT_READY ||
				a_result == DMUI_RESULT_HOST_DISABLED ||
				a_result == DMUI_RESULT_BACKEND_FAILED;
		}

		// A refusal lands on the host's diagnostics, where a mod author looks first.
		[[nodiscard]] DMUI_Result Reported(
			DMUI_Result a_result,
			DMUI_ClientHandle a_client,
			std::string_view a_subject,
			const char* a_id) noexcept
		{
			if (a_result == DMUI_RESULT_OK || HostUnavailable(a_result))
				return a_result;
			try
			{
				const auto id = Support::ReadBoundedString(a_id, 128, true);
				const std::string scope{ id && !id->empty() ? *id : "<no id>"sv };
				const auto summary = std::format(
					"{} was refused: {}", a_subject, DMUI_ResultToString(a_result));
				REX::WARN("DearModdingUI: {} \"{}\" was refused: {}"sv,
					a_subject, scope, DMUI_ResultToString(a_result));
				auto diagnostic = Support::MakeSized<DMUI_DiagnosticDescriptor>();
				diagnostic.severity = DMUI_SEVERITY_ERROR;
				diagnostic.scope = scope.c_str();
				diagnostic.summary = summary.c_str();
				(void)GetService().diagnostics.Report(a_client, diagnostic);
			}
			catch (...)
			{}
			return a_result;
		}

		[[nodiscard]] DMUI_Result OpenRegistration() noexcept
		{
			return RegistrationResult(GetService().state.load(std::memory_order_acquire));
		}
	}

	DMUI_Result DMUI_CALL ApiRegisterClient(
		const DMUI_ClientDescriptor* a_descriptor,
		DMUI_ClientHandle* a_client) noexcept
	{
		if (!a_client)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_client = DMUI_INVALID_CLIENT_HANDLE;
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto result = OpenRegistration();
		if (result == DMUI_RESULT_OK)
			result = GetService().registry.RegisterClient(&*descriptor, a_client);
		return Reported(result, DMUI_INVALID_CLIENT_HANDLE, "Client"sv, descriptor->id);
	}

	DMUI_Result DMUI_CALL ApiRegisterCategory(
		DMUI_ClientHandle a_client,
		const DMUI_CategoryDescriptor* a_descriptor) noexcept
	{
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor || a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto result = OpenRegistration();
		if (result == DMUI_RESULT_OK)
			result = GetService().registry.RegisterCategory(a_client, &*descriptor);
		return Reported(result, a_client, "Category"sv, descriptor->id);
	}

	DMUI_Result DMUI_CALL ApiRegisterPage(
		DMUI_ClientHandle a_client,
		const DMUI_PageDescriptor* a_descriptor,
		DMUI_PageHandle* a_page) noexcept
	{
		if (!a_page)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_page = DMUI_INVALID_PAGE_HANDLE;
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor || a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto result = OpenRegistration();
		if (result == DMUI_RESULT_OK)
			result = GetService().registry.RegisterPage(a_client, &*descriptor, a_page);
		return Reported(result, a_client, "Page"sv, descriptor->id);
	}

	DMUI_Result DMUI_CALL ApiGetState(DMUI_HostStateInfo* a_state) noexcept
	{
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		const auto count = [](size_t a_value) noexcept {
			return static_cast<uint32_t>(
				(std::min<size_t>)(a_value, (std::numeric_limits<uint32_t>::max)()));
		};
		auto info = Support::MakeSized<DMUI_HostStateInfo>();
		info.state = state;
		info.unavailableReason = service.unavailableReason.load(std::memory_order_acquire);
		info.registrationOpen =
			state == DMUI_HOST_STATE_WAITING_FOR_PRESENT && service.registry.IsOpen() ? 1u : 0u;
		info.clientCount = count(service.registry.ClientCount());
		info.pageCount = count(service.registry.PageCount());
		info.demandedOverlayCount = count(service.registry.DemandedOverlayCount());
		info.menuVisible = state == DMUI_HOST_STATE_READY && IsMenuVisible() ? 1u : 0u;
		if (!Support::WriteSized(a_state, info))
			return DMUI_RESULT_INVALID_ARGUMENT;
		return StateResult(state);
	}

	DMUI_Result DMUI_CALL ApiSelectPage(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE || a_page == DMUI_INVALID_PAGE_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state != DMUI_HOST_STATE_READY)
			return StateResult(state);
		const auto valid = service.registry.ValidatePage(a_client, a_page, DMUI_PAGE_KIND_SETTINGS);
		if (valid != DMUI_RESULT_OK)
			return valid;
		service.selectedPage.store(a_page, std::memory_order_release);
		SetMenuVisibleState(service, true);
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL ApiSetFrameDemand(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		uint32_t a_demanded) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE || a_page == DMUI_INVALID_PAGE_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state == DMUI_HOST_STATE_NOT_INITIALIZED || state == DMUI_HOST_STATE_UNAVAILABLE)
			return StateResult(state);
		const auto result = service.registry.SetFrameDemand(a_client, a_page, a_demanded != 0);
		if (result == DMUI_RESULT_OK && a_demanded == 0)
			service.overlayFocus.EndPage(a_page, DMUI_OVERLAY_FOCUS_END_RELEASED);
		return result;
	}

	DMUI_Result DMUI_CALL ApiRegisterFrameObserver(
		DMUI_ClientHandle a_client,
		const DMUI_FrameObserverDescriptor* a_descriptor,
		DMUI_FrameObserverHandle* a_observer) noexcept
	{
		if (!a_observer)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_observer = DMUI_INVALID_FRAME_OBSERVER_HANDLE;
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor || a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto result = OpenRegistration();
		if (result == DMUI_RESULT_OK)
			result = GetService().registry.RegisterFrameObserver(a_client, &*descriptor, a_observer);
		return Reported(result, a_client, "Frame observer"sv, nullptr);
	}

	DMUI_Result DMUI_CALL ApiRegisterPageActivityObserver(
		DMUI_ClientHandle a_client,
		const DMUI_PageActivityObserverDescriptor* a_descriptor,
		DMUI_PageActivityObserverHandle* a_observer) noexcept
	{
		if (!a_observer)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_observer = DMUI_INVALID_PAGE_ACTIVITY_OBSERVER_HANDLE;
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor || a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto result = OpenRegistration();
		if (result == DMUI_RESULT_OK)
			result = GetService().registry.RegisterPageActivityObserver(
				a_client, &*descriptor, a_observer);
		return Reported(result, a_client, "Page activity observer"sv, nullptr);
	}

	DMUI_Result DMUI_CALL ApiDeclareFields(
		DMUI_ClientHandle a_client,
		const DMUI_FieldDeclaration* a_fields,
		uint32_t a_count) noexcept
	{
		auto& service = GetService();
		auto result = service.registry.ValidateClient(a_client);
		std::string clientId;
		if (result == DMUI_RESULT_OK)
			result = service.registry.CopyClientId(a_client, clientId);
		if (result == DMUI_RESULT_OK)
			result = FieldRegistry::Declare(a_client, clientId, a_fields, a_count);
		return Reported(result, a_client, "Field declarations"sv, nullptr);
	}

	DMUI_Result DMUI_CALL ApiRevealField(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		const char* a_fieldId) noexcept
	{
		const auto row = Support::ReadBoundedString(a_fieldId, 256, false);
		if (!row)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		// Selecting the page checks the client, the page, and the host's state.
		const auto selected = ApiSelectPage(a_client, a_page);
		if (selected == DMUI_RESULT_OK)
			PageFilter::RequestReveal(a_page, *row);
		return selected;
	}

	DMUI_Result DMUI_CALL ApiRegisterAction(
		DMUI_ClientHandle a_client,
		const DMUI_ActionDescriptor* a_descriptor,
		DMUI_ActionHandle* a_action) noexcept
	{
		if (!a_action)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_action = DMUI_INVALID_ACTION_HANDLE;
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor || a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state == DMUI_HOST_STATE_NOT_INITIALIZED || state == DMUI_HOST_STATE_UNAVAILABLE)
			return StateResult(state);
		std::string clientId;
		auto result = service.registry.CopyClientId(a_client, clientId);
		if (result == DMUI_RESULT_OK)
			result = Actions::Register(a_client, *descriptor, *a_action, clientId);
		return Reported(result, a_client, "Action"sv, descriptor->id);
	}

	DMUI_Result DMUI_CALL ApiUnregisterAction(
		DMUI_ClientHandle a_client,
		DMUI_ActionHandle a_action) noexcept
	{
		const auto client = GetService().registry.ValidateClient(a_client);
		return client != DMUI_RESULT_OK ? client : Actions::Unregister(a_client, a_action);
	}

	DMUI_Result DMUI_CALL ApiSetActionEnabled(
		DMUI_ClientHandle a_client,
		DMUI_ActionHandle a_action,
		uint32_t a_enabled) noexcept
	{
		const auto client = GetService().registry.ValidateClient(a_client);
		return client != DMUI_RESULT_OK ?
			client : Actions::SetEnabled(a_client, a_action, a_enabled != 0);
	}

	DMUI_Result DMUI_CALL ApiGetActionBinding(
		DMUI_ClientHandle a_client,
		DMUI_ActionHandle a_action,
		DMUI_ActionBindingInfo* a_binding) noexcept
	{
		auto binding = Support::ReadSized(a_binding);
		if (!binding)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto client = GetService().registry.ValidateClient(a_client);
		if (client != DMUI_RESULT_OK)
			return client;
		const auto result = Actions::Query(a_client, a_action, *binding);
		if (result == DMUI_RESULT_OK)
			(void)Support::WriteSized(a_binding, *binding);
		return result;
	}

	DMUI_Result DMUI_CALL ApiSetStatus(
		DMUI_ClientHandle a_client,
		DMUI_Severity a_severity,
		const char* a_message) noexcept
	{
		auto& service = GetService();
		std::string owner;
		const auto validation = ValidateStatusRequest(
			service.registry.CopyClientDisplayName(a_client, owner), a_severity, a_message);
		if (validation != DMUI_RESULT_OK)
			return validation;
		return service.status.SetClient(a_client, owner, a_severity, a_message);
	}

	DMUI_Result DMUI_CALL ApiReportDiagnostic(
		DMUI_ClientHandle a_client,
		const DMUI_DiagnosticDescriptor* a_diagnostic) noexcept
	{
		const auto diagnostic = Support::ReadSized(a_diagnostic);
		const auto validation =
			ValidateDiagnosticArguments(a_client, diagnostic ? &*diagnostic : nullptr);
		if (validation != DMUI_RESULT_OK)
			return validation;
		auto& service = GetService();
		const auto client = service.registry.ValidateClient(a_client);
		return client != DMUI_RESULT_OK ? client : service.diagnostics.Report(a_client, *diagnostic);
	}

	DMUI_Result DMUI_CALL ApiAttachSwapChain(
		DMUI_ClientHandle a_client,
		void* a_nativeSwapChain) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE || !a_nativeSwapChain)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state == DMUI_HOST_STATE_INITIALIZING)
			return DMUI_RESULT_RENDERER_BUSY;
		if (state != DMUI_HOST_STATE_WAITING_FOR_PRESENT && state != DMUI_HOST_STATE_READY)
			return StateResult(state);
		const auto client = service.registry.ValidateSwapChainClient(a_client);
		if (client != DMUI_RESULT_OK)
			return client;
		return SwapChainAttachmentResult(PlatformImGui::AttachSwapChain(
			static_cast<IDXGISwapChain*>(a_nativeSwapChain)));
	}
}
