#include "HostAPIEntries.h"
#include "HostContext.h"

#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <Platform/files/ExternalOpen.h>
#include <Support/SizedStruct.h>

#include <cstring>
#include <limits>
#include <string>

namespace DearModdingUI::HostAPIInternal
{
	using namespace HostInternal;

	DMUI_Result DMUI_CALL ApiPostNotification(
		DMUI_ClientHandle a_client,
		const DMUI_NotificationDescriptor* a_descriptor) noexcept
	{
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor)
			return DMUI_RESULT_INVALID_ARGUMENT;
		return PresentationServices::PostNotification(
			GetService().registry, a_client, &*descriptor);
	}

	DMUI_Result DMUI_CALL ApiRequestDialog(
		DMUI_ClientHandle a_client,
		const DMUI_DialogDescriptor* a_descriptor,
		DMUI_DialogHandle* a_dialog) noexcept
	{
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor || !a_dialog)
			return DMUI_RESULT_INVALID_ARGUMENT;
		std::string clientId;
		auto validation = ValidateReadyClient(a_client);
		if (validation == DMUI_RESULT_OK)
			validation = GetService().registry.CopyClientId(a_client, clientId);
		if (validation != DMUI_RESULT_OK)
			return validation;
		return PresentationServices::RequestDialog(
			a_client, clientId, &*descriptor, a_dialog, IsMenuVisible());
	}

	DMUI_Result DMUI_CALL ApiPollDialogEvent(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog,
		DMUI_DialogEvent* a_event,
		char* a_textBuffer,
		uint32_t a_textCapacity) noexcept
	{
		auto event = Support::ReadSized(a_event);
		if (!event)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto validation = ValidateReadyClient(a_client);
		if (validation != DMUI_RESULT_OK)
			return validation;
		const auto result = PresentationServices::PollDialogEvent(
			a_client, a_dialog, &*event, a_textBuffer, a_textCapacity);
		// A too-small buffer still learns the capacity it needs.
		if (result == DMUI_RESULT_OK || result == DMUI_RESULT_BUFFER_TOO_SMALL)
			(void)Support::WriteSized(a_event, *event);
		return result;
	}

	DMUI_Result DMUI_CALL ApiResolveDialogSubmission(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog,
		uint64_t a_submissionId,
		uint32_t a_accepted,
		const char* a_error) noexcept
	{
		const auto client = GetService().registry.ValidateClient(a_client);
		if (client != DMUI_RESULT_OK)
			return client;
		return PresentationServices::ResolveDialogSubmission(
			a_client, a_dialog, a_submissionId, a_accepted, a_error);
	}

	DMUI_Result DMUI_CALL ApiCancelDialog(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog) noexcept
	{
		const auto client = GetService().registry.ValidateClient(a_client);
		return client != DMUI_RESULT_OK ?
			client : PresentationServices::CancelDialog(a_client, a_dialog);
	}

	DMUI_Result DMUI_CALL ApiCreateImage(
		DMUI_ClientHandle a_client,
		DMUI_ImageKind a_kind,
		const void* a_descriptor,
		DMUI_ImageHandle* a_image) noexcept
	{
		if (!a_image)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_image = DMUI_INVALID_IMAGE_HANDLE;
		// Drawn images need the device; loads only need a client to own them.
		const auto drawing = a_kind == DMUI_IMAGE_KIND_PIXELS || a_kind == DMUI_IMAGE_KIND_D3D11_VIEW;
		const auto validation = drawing ?
			ValidateReadyClient(a_client) : GetService().registry.ValidateClient(a_client);
		switch (a_kind)
		{
		case DMUI_IMAGE_KIND_PIXELS:
		{
			const auto descriptor =
				Support::ReadSized(static_cast<const DMUI_ImageDescriptor*>(a_descriptor));
			if (!descriptor)
				return DMUI_RESULT_INVALID_ARGUMENT;
			return validation != DMUI_RESULT_OK ? validation :
				PresentationServices::CreateImage(a_client, &*descriptor, a_image);
		}
		case DMUI_IMAGE_KIND_FILE:
		{
			const auto descriptor =
				Support::ReadSized(static_cast<const DMUI_FileImageDescriptor*>(a_descriptor));
			if (!descriptor)
				return DMUI_RESULT_INVALID_ARGUMENT;
			return validation != DMUI_RESULT_OK ? validation :
				PresentationServices::LoadImageFile(a_client, descriptor->utf8Path, a_image);
		}
		case DMUI_IMAGE_KIND_MEMORY:
		{
			const auto descriptor =
				Support::ReadSized(static_cast<const DMUI_MemoryImageDescriptor*>(a_descriptor));
			if (!descriptor || !descriptor->bytes || descriptor->byteCount == 0)
				return DMUI_RESULT_INVALID_ARGUMENT;
			// Decoding from memory is not built yet.
			return validation != DMUI_RESULT_OK ? validation : DMUI_RESULT_UNSUPPORTED_RESOURCE;
		}
		case DMUI_IMAGE_KIND_D3D11_VIEW:
		{
			const auto descriptor =
				Support::ReadSized(static_cast<const DMUI_D3D11ImageDescriptor*>(a_descriptor));
			if (!descriptor)
				return DMUI_RESULT_INVALID_ARGUMENT;
			return validation != DMUI_RESULT_OK ? validation :
				PresentationServices::ImportD3D11Image(a_client, &*descriptor, a_image);
		}
		default:
			return DMUI_RESULT_INVALID_ARGUMENT;
		}
	}

	DMUI_Result DMUI_CALL ApiUpdateImage(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image,
		const DMUI_ImageDescriptor* a_descriptor) noexcept
	{
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (!descriptor)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto validation = ValidateReadyClient(a_client);
		if (validation != DMUI_RESULT_OK)
			return validation;
		return PresentationServices::UpdateImage(a_client, a_image, &*descriptor);
	}

	DMUI_Result DMUI_CALL ApiReleaseImage(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image) noexcept
	{
		const auto client = GetService().registry.ValidateClient(a_client);
		return client != DMUI_RESULT_OK ?
			client : PresentationServices::ReleaseImage(a_client, a_image);
	}

	DMUI_Result DMUI_CALL ApiGetImageInfo(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image,
		DMUI_ImageInfo* a_info) noexcept
	{
		auto info = Support::ReadSized(a_info);
		if (!info)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto client = GetService().registry.ValidateClient(a_client);
		if (client != DMUI_RESULT_OK)
			return client;
		const auto result = PresentationServices::QueryImage(a_client, a_image, &*info);
		if (result == DMUI_RESULT_OK)
			(void)Support::WriteSized(a_info, *info);
		return result;
	}

	DMUI_Result DMUI_CALL ApiConfigureOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		const DMUI_ManagedOverlayOptions* a_options) noexcept
	{
		const auto options = Support::ReadSized(a_options);
		if (!options)
			return DMUI_RESULT_INVALID_ARGUMENT;
		std::string clientId, pageId;
		const auto validation = GetService().registry.ValidatePage(
			a_client, a_page, DMUI_PAGE_KIND_OVERLAY, &clientId, &pageId);
		if (validation != DMUI_RESULT_OK)
			return validation;
		return PresentationServices::ConfigureOverlay(
			a_client, a_page, &*options, clientId, pageId);
	}

	DMUI_Result DMUI_CALL ApiResetOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page) noexcept
	{
		std::string clientId, pageId;
		const auto validation = GetService().registry.ValidatePage(
			a_client, a_page, DMUI_PAGE_KIND_OVERLAY, &clientId, &pageId);
		if (validation != DMUI_RESULT_OK)
			return validation;
		return PresentationServices::ResetOverlay(a_client, a_page, clientId, pageId);
	}

	DMUI_Result DMUI_CALL ApiSetOverlayFocus(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		uint32_t a_focused) noexcept
	{
		auto& service = GetService();
		const auto validation =
			service.registry.ValidatePage(a_client, a_page, DMUI_PAGE_KIND_OVERLAY);
		if (validation != DMUI_RESULT_OK)
			return validation;
		if (a_focused == 0)
		{
			service.overlayFocus.EndPage(a_page, DMUI_OVERLAY_FOCUS_END_RELEASED);
			return DMUI_RESULT_OK;
		}
		auto placement = Support::MakeSized<DMUI_OverlayInfo>();
		if (PresentationServices::QueryOverlay(a_client, a_page, &placement) != DMUI_RESULT_OK)
			return DMUI_RESULT_PAGE_NOT_FOUND;
		return service.overlayFocus.Request(a_page, [&]() noexcept {
			const auto state = service.state.load(std::memory_order_acquire);
			if (state != DMUI_HOST_STATE_READY)
				return StateResult(state);
			if (service.registry.PageFailed(a_page))
				return DMUI_RESULT_CALLBACK_FAILED;
			if (!service.registry.IsFrameDemanded(a_page))
				return DMUI_RESULT_NO_FRAME_DEMAND;
			return service.menuVisible.load(std::memory_order_acquire) ?
				DMUI_RESULT_BUSY : DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL ApiGetOverlayInfo(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		DMUI_OverlayInfo* a_info) noexcept
	{
		if (!Support::ReadSized(a_info))
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetService();
		const auto validation =
			service.registry.ValidatePage(a_client, a_page, DMUI_PAGE_KIND_OVERLAY);
		if (validation != DMUI_RESULT_OK)
			return validation;
		auto info = Support::MakeSized<DMUI_OverlayInfo>();
		const auto result = PresentationServices::QueryOverlay(a_client, a_page, &info);
		if (result != DMUI_RESULT_OK)
			return result;
		const auto focus = service.overlayFocus.Query(a_page);
		info.focused = focus.focused ? 1u : 0u;
		info.focusEndReason = focus.endReason;
		info.focusGeneration = focus.generation;
		(void)Support::WriteSized(a_info, info);
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL ApiResolveText(
		const char* a_owner,
		const char* a_key,
		char* a_buffer,
		uint32_t a_capacity,
		uint32_t* a_requiredCapacity) noexcept
	{
		if (!a_owner || !a_key || (!a_buffer && a_capacity != 0))
			return DMUI_RESULT_INVALID_ARGUMENT;
		if (Localization::Language().empty())
			return DMUI_RESULT_HOST_NOT_READY;
		const auto* text = Localization::FindTranslation(a_owner, a_key);
		if (!text)
			return DMUI_RESULT_TEXT_NOT_FOUND;
		if (text->size() >= (std::numeric_limits<uint32_t>::max)())
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		const auto required = static_cast<uint32_t>(text->size() + 1);
		if (a_requiredCapacity)
			*a_requiredCapacity = required;
		if (a_capacity < required)
			return DMUI_RESULT_BUFFER_TOO_SMALL;
		std::memcpy(a_buffer, text->c_str(), required);
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL ApiOpenExternal(
		DMUI_ClientHandle a_client,
		const DMUI_ExternalOpenDescriptor* a_descriptor,
		uint32_t* a_nativeError) noexcept
	{
		if (a_nativeError)
			*a_nativeError = 0;
		const auto descriptor = Support::ReadSized(a_descriptor);
		if (a_client == DMUI_INVALID_CLIENT_HANDLE || !descriptor)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetService();
		const auto state = service.state.load(std::memory_order_acquire);
		if (state != DMUI_HOST_STATE_READY)
			return StateResult(state);
		const auto client = service.registry.ValidateClient(a_client);
		if (client != DMUI_RESULT_OK)
			return client;
		static const ExternalOpener opener;
		return opener.Open(&*descriptor, a_nativeError);
	}
}
