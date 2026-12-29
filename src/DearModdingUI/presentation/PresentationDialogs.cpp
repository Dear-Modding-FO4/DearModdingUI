#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/BoundedString.h>
#include <Support/PublishingLock.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/host/ModalCoordinator.h>
#include "PresentationServiceOwners.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace DearModdingUI::PresentationServices
{
	namespace
	{
		inline constexpr size_t kDialogTextLimit{ 4096 };

		inline constexpr size_t kDialogStringLimit{ 1024 };

		struct Dialog
		{
			DMUI_DialogHandle handle{ DMUI_INVALID_DIALOG_HANDLE };
			DMUI_ClientHandle owner{ DMUI_INVALID_CLIENT_HANDLE };
			std::string clientId;
			DMUI_PageHandle page{ DMUI_INVALID_PAGE_HANDLE };
			DMUI_DialogKind kind{ DMUI_DIALOG_KIND_CONFIRM };
			std::string title;
			std::string body;
			std::string acceptLabel;
			std::string cancelLabel;
			std::string hint;
			std::vector<char> text;
			std::string error;
			DMUI_DialogEventKind event{ DMUI_DIALOG_EVENT_PENDING };
			uint64_t submissionId{};
		};

		struct DialogService
		{
			std::mutex mutex;
			DMUI_DialogHandle nextDialog{ 1 };
			uint64_t nextSubmission{ 1 };
			Dialog dialog;
			// Canceled off the render thread; its modal slot is still reserved.
			bool releaseSlot{};
			std::atomic<DMUI_DialogEventKind> event{ DMUI_DIALOG_EVENT_CANCELED };
		};

		[[nodiscard]] DialogService& GetDialogService() noexcept
		{
			static DialogService service;
			return service;
		}

		[[nodiscard]] auto LockDialogs(DialogService& a_service)
		{
			return Support::PublishingLock{ a_service.mutex, [&a_service]() noexcept {
				const auto& dialog = a_service.dialog;
				a_service.event.store(
					dialog.handle == DMUI_INVALID_DIALOG_HANDLE ? DMUI_DIALOG_EVENT_CANCELED : dialog.event,
					std::memory_order_release);
			} };
		}

		// Render thread only: the modal coordinator is not shared.
		void ReleaseCanceledLocked(DialogService& a_service) noexcept
		{
			if (std::exchange(a_service.releaseSlot, false))
				ModalCoordinator::ReleaseDialog();
		}

		[[nodiscard]] DMUI_Result SubmitDialogLocked(
			DialogService& a_service,
			Dialog& a_dialog,
			DMUI_DialogHandle a_handle) noexcept
		{
			if (a_dialog.handle != a_handle)
				return DMUI_RESULT_STALE_HANDLE;
			if (a_dialog.event != DMUI_DIALOG_EVENT_PENDING)
				return a_dialog.event == DMUI_DIALOG_EVENT_SUBMITTED ?
					DMUI_RESULT_BUSY :
					DMUI_RESULT_STALE_HANDLE;
			if (a_service.nextSubmission == 0)
				return DMUI_RESULT_RESOURCE_EXHAUSTED;
			a_dialog.event = DMUI_DIALOG_EVENT_SUBMITTED;
			a_dialog.submissionId = a_service.nextSubmission++;
			a_dialog.error.clear();
			return DMUI_RESULT_OK;
		}
	}

	DMUI_Result RequestDialog(
		DMUI_ClientHandle a_client,
		std::string_view a_clientId,
		const DMUI_DialogDescriptor* a_descriptor,
		DMUI_DialogHandle* a_dialog,
		bool a_menuVisible) noexcept
	{
		if (!a_descriptor || !a_dialog ||
			a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_dialog = DMUI_INVALID_DIALOG_HANDLE;
		if (!a_menuVisible)
			return DMUI_RESULT_NOT_VISIBLE;
		if (!RenderExecution::IsActiveClient(a_client, false))
			return DMUI_RESULT_WRONG_THREAD;
		if (a_descriptor->kind != DMUI_DIALOG_KIND_CONFIRM &&
			a_descriptor->kind != DMUI_DIALOG_KIND_TEXT_ENTRY)
			return DMUI_RESULT_INVALID_ARGUMENT;
		try
		{
			Dialog dialog;
			if (!Support::CopyBoundedString(
					a_descriptor->title,
					kDialogStringLimit,
					false,
					dialog.title) ||
				!Support::CopyBoundedString(
					a_descriptor->body,
					kDialogStringLimit,
					true,
					dialog.body) ||
				!Support::CopyBoundedString(
					a_descriptor->acceptLabel,
					64,
					false,
					dialog.acceptLabel) ||
				!Support::CopyBoundedString(
					a_descriptor->cancelLabel,
					64,
					false,
					dialog.cancelLabel) ||
				!Support::CopyBoundedString(
					a_descriptor->hint,
					kDialogStringLimit,
					true,
					dialog.hint))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			const auto entersText = a_descriptor->kind == DMUI_DIALOG_KIND_TEXT_ENTRY;
			const size_t maxBytes = entersText ? a_descriptor->maxBytes : 0u;
			if (entersText && (!maxBytes || maxBytes > kDialogTextLimit))
				return DMUI_RESULT_INVALID_ARGUMENT;
			std::string initial;
			if (!Support::CopyBoundedString(
					a_descriptor->initialText,
					maxBytes,
					true,
					initial))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			dialog.text.assign(maxBytes + 1u, '\0');
			std::copy(initial.begin(), initial.end(), dialog.text.begin());
			dialog.owner = a_client;
			dialog.clientId = a_clientId;
			dialog.page = RenderExecution::ActivePage();
			dialog.kind = a_descriptor->kind;
			auto& service = GetDialogService();
			const auto lock = LockDialogs(service);
			ReleaseCanceledLocked(service);
			if (service.dialog.handle != DMUI_INVALID_DIALOG_HANDLE)
				return DMUI_RESULT_BUSY;
			if (service.nextDialog == DMUI_INVALID_DIALOG_HANDLE)
				return DMUI_RESULT_RESOURCE_EXHAUSTED;
			if (!ModalCoordinator::ReserveDialog(service.nextDialog))
				return DMUI_RESULT_BUSY;
			dialog.handle = service.nextDialog++;
			service.dialog = std::move(dialog);
			*a_dialog = service.dialog.handle;
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	DMUI_Result PollDialogEvent(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog,
		DMUI_DialogEvent* a_event,
		char* a_textBuffer,
		uint32_t a_textCapacity) noexcept
	{
		if (!a_event || a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_dialog == DMUI_INVALID_DIALOG_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		if (!RenderExecution::IsActiveClient(a_client, false))
			return DMUI_RESULT_WRONG_THREAD;
		auto& service = GetDialogService();
		const auto lock = LockDialogs(service);
		auto& dialog = service.dialog;
		if (dialog.handle != a_dialog || dialog.owner != a_client)
			return DMUI_RESULT_STALE_HANDLE;
		const auto textLength = dialog.text.empty() ?
			0u :
			std::strlen(dialog.text.data());
		const auto required = static_cast<uint32_t>(textLength + 1u);
		a_event->kind = dialog.event;
		a_event->submissionId = dialog.submissionId;
		a_event->requiredTextCapacity = required;
		if ((dialog.event == DMUI_DIALOG_EVENT_SUBMITTED ||
				dialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY) &&
			(!a_textBuffer || a_textCapacity < required))
			return DMUI_RESULT_BUFFER_TOO_SMALL;
		if (a_textBuffer && a_textCapacity)
			std::memcpy(a_textBuffer, dialog.text.data(), required);
		if (dialog.event == DMUI_DIALOG_EVENT_CANCELED ||
			dialog.event == DMUI_DIALOG_EVENT_COMPLETED)
		{
			ModalCoordinator::ReleaseDialog();
			dialog = {};
		}
		return DMUI_RESULT_OK;
	}

	DMUI_Result ResolveDialogSubmission(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog,
		uint64_t a_submissionId,
		uint32_t a_accepted,
		const char* a_error) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_dialog == DMUI_INVALID_DIALOG_HANDLE ||
			!a_submissionId)
			return DMUI_RESULT_INVALID_ARGUMENT;
		try
		{
			std::string error;
			if (!a_accepted &&
				!Support::CopyBoundedString(
					a_error, kDialogStringLimit, true, error))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			auto& service = GetDialogService();
			const auto lock = LockDialogs(service);
			auto& dialog = service.dialog;
			if (dialog.handle != a_dialog || dialog.owner != a_client)
				return DMUI_RESULT_STALE_HANDLE;
			if (dialog.event != DMUI_DIALOG_EVENT_SUBMITTED ||
				dialog.submissionId != a_submissionId)
				return DMUI_RESULT_STALE_SUBMISSION;
			if (a_accepted)
			{
				dialog.event = DMUI_DIALOG_EVENT_COMPLETED;
				dialog.error.clear();
			}
			else
			{
				dialog.event = DMUI_DIALOG_EVENT_PENDING;
				dialog.error = std::move(error);
			}
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	DMUI_Result CancelDialog(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_dialog == DMUI_INVALID_DIALOG_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetDialogService();
		const auto lock = LockDialogs(service);
		auto& dialog = service.dialog;
		if (dialog.handle != a_dialog || dialog.owner != a_client)
			return DMUI_RESULT_STALE_HANDLE;
		service.releaseSlot = true;
		dialog = {};
		return DMUI_RESULT_OK;
	}

	DMUI_Result SubmitDialog(DMUI_DialogHandle a_dialog) noexcept
	{
		if (a_dialog == DMUI_INVALID_DIALOG_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetDialogService();
		const auto lock = LockDialogs(service);
		return SubmitDialogLocked(service, service.dialog, a_dialog);
	}

	void DrawDialog(bool a_menuVisible) noexcept
	{
		try
		{
			const auto escapeDismissed =
				DismissCapturedMenuDialog();
			auto& service = GetDialogService();
			Dialog snapshot;
			{
				const auto lock = LockDialogs(service);
				ReleaseCanceledLocked(service);
				auto& dialog = service.dialog;
				if (dialog.handle == DMUI_INVALID_DIALOG_HANDLE)
					return;
				if (escapeDismissed && dialog.event == DMUI_DIALOG_EVENT_PENDING)
					dialog.event = DMUI_DIALOG_EVENT_CANCELED;
				if (!a_menuVisible || escapeDismissed ||
					dialog.event == DMUI_DIALOG_EVENT_COMPLETED ||
					dialog.event == DMUI_DIALOG_EVENT_CANCELED)
				{
					ModalCoordinator::ReleaseDialog();
					return;
				}
				snapshot = dialog;
			}
			for (auto* text : { &snapshot.title, &snapshot.body, &snapshot.acceptLabel,
					 &snapshot.cancelLabel, &snapshot.hint, &snapshot.error })
				Localization::Translate(*text, snapshot.clientId);

			bool open{ true };
			if (!ModalCoordinator::BeginDialog(
					snapshot.handle,
					snapshot.title.c_str(),
					snapshot.event == DMUI_DIALOG_EVENT_PENDING ?
						&open :
						nullptr))
			{
				if (!open)
				{
					const auto lock = LockDialogs(service);
					if (service.dialog.handle == snapshot.handle &&
						service.dialog.event == DMUI_DIALOG_EVENT_PENDING)
						service.dialog.event = DMUI_DIALOG_EVENT_CANCELED;
				}
				return;
			}
			if (!snapshot.body.empty())
				ImGui::TextWrapped("%s", snapshot.body.c_str());
			if (snapshot.kind == DMUI_DIALOG_KIND_TEXT_ENTRY)
			{
				ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24.0f);
				(void)ImGui::InputTextWithHint(
					"##dmui.dialog.text",
					snapshot.hint.c_str(),
					snapshot.text.data(),
					snapshot.text.size());
			}
			if (!snapshot.error.empty())
				ImGui::TextColored(
					Theme::ToneColor(DMUI_TONE_ERROR),
					"%s",
					snapshot.error.c_str());

			enum class DialogAction
			{
				kNone,
				kSubmit,
				kCancel
			};
			auto action = DialogAction::kNone;
			if (snapshot.event == DMUI_DIALOG_EVENT_SUBMITTED)
				ImGui::TextDisabled(
					"%s",
					Localization::Text("$DMUI_Dialog_Working", "Working..."));
			else
			{
				if (DrawButton({ .label = snapshot.acceptLabel.c_str() }))
					action = DialogAction::kSubmit;
				ImGui::SameLine();
				if (DrawButton({ .label = snapshot.cancelLabel.c_str() }))
					action = DialogAction::kCancel;
				ImGui::SetItemDefaultFocus();
			}
			if (!open && snapshot.event == DMUI_DIALOG_EVENT_PENDING)
				action = DialogAction::kCancel;
			if (action == DialogAction::kCancel)
				ImGui::CloseCurrentPopup();
			EndHostPopup();

			const auto lock = LockDialogs(service);
			auto& dialog = service.dialog;
			if (dialog.handle != snapshot.handle ||
				dialog.event != snapshot.event)
				return;
			if (dialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY &&
				dialog.event == DMUI_DIALOG_EVENT_PENDING)
				dialog.text = std::move(snapshot.text);
			if (action == DialogAction::kSubmit &&
				dialog.event == DMUI_DIALOG_EVENT_PENDING)
				(void)SubmitDialogLocked(service, dialog, dialog.handle);
			else if (action == DialogAction::kCancel &&
				dialog.event == DMUI_DIALOG_EVENT_PENDING)
				dialog.event = DMUI_DIALOG_EVENT_CANCELED;
		}
		catch (...)
		{
			// A presentation allocation failure leaves the dialog pending.
		}
	}

	void NotifyMenuClosed() noexcept
	{
		auto& service = GetDialogService();
		const auto lock = LockDialogs(service);
		if (service.dialog.handle != DMUI_INVALID_DIALOG_HANDLE &&
			service.dialog.event == DMUI_DIALOG_EVENT_PENDING)
			service.dialog.event = DMUI_DIALOG_EVENT_CANCELED;
	}

	void AbandonDialog(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept
	{
		auto& service = GetDialogService();
		const auto lock = LockDialogs(service);
		if (service.dialog.handle == DMUI_INVALID_DIALOG_HANDLE ||
			service.dialog.owner != a_client ||
			// Actions and observers ask outside any page, so any page may be polling.
			(service.dialog.page != DMUI_INVALID_PAGE_HANDLE && service.dialog.page != a_page))
			return;
		ModalCoordinator::ReleaseDialog();
		service.dialog = {};
	}

	bool HasActiveDialog() noexcept
	{
		const auto event = GetDialogService().event.load(std::memory_order_acquire);
		return event == DMUI_DIALOG_EVENT_PENDING || event == DMUI_DIALOG_EVENT_SUBMITTED;
	}

	uint32_t ActiveDialogPopupId() noexcept
	{
		auto& service = GetDialogService();
		const auto lock = LockDialogs(service);
		if (service.dialog.handle == DMUI_INVALID_DIALOG_HANDLE ||
			service.dialog.event == DMUI_DIALOG_EVENT_CANCELED ||
			service.dialog.event == DMUI_DIALOG_EVENT_COMPLETED)
			return 0;
		return ModalCoordinator::DialogPopupId(service.dialog.handle);
	}

	namespace Dialogs
	{
		bool HasFrameDemand() noexcept
		{
			// The visible shell already requests frames for editable dialogs.
			return GetDialogService().event.load(std::memory_order_acquire) == DMUI_DIALOG_EVENT_SUBMITTED;
		}
	}
}
