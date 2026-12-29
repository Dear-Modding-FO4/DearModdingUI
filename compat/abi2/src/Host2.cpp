#include "Host3.h"
#include "Platform2.h"
#include "Theme2.h"

#include "DearModdingUI/host/HostContext.h"
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/ModalCoordinator.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/PresentationServices.h>

#include <REX/REX.h>
#include <imgui/imgui.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <type_traits>
#include <vector>

// The ABI 2 table: the 0.2 host draws, and the ABI 3 host owns everything shared.
namespace Abi2
{
	namespace
	{
		using namespace DearModdingUI;
		using HostInternal::GetService;

		struct Hotkey
		{
			uint64_t client{};
			uint64_t action{};
			DMUI_HotkeyCallback callback{};
			void* userData{};
		};

		// A pressed toolbar action, waiting for its client to draw.
		struct Press
		{
			uint64_t client{};
			uint64_t action{};
			uint64_t frame{};
		};

		std::mutex s_lock;
		// ABI 2 handle to ABI 3 handle.
		std::map<uint64_t, uint64_t> s_clients;
		std::map<uint64_t, uint64_t> s_pages;
		std::map<uint64_t, std::shared_ptr<Hotkey>> s_hotkeys;
		uint64_t s_nextHotkey{ 1 };
		int s_drawnFrame{ -1 };
		// Presses arrive and run on the render thread, inside the ABI 3 host's gate.
		std::vector<Press> s_presses;
		uint64_t s_frame{};
		// The last dialog asked for outside a page; the ABI 3 host shows one at a time.
		uint64_t s_dialog{};

		// The observer token that keeps this DLL in step; the others are clients.
		constexpr uint64_t kHousekeeping{ 0 };

		// Toolbar and key actions share one callback, so their tokens must not meet.
		constexpr uint64_t kHotkeyToken{ 1ull << 63 };

		[[nodiscard]] uint64_t Find(const std::map<uint64_t, uint64_t>& a_map, uint64_t a_key) noexcept
		{
			const std::scoped_lock lock{ s_lock };
			const auto found = a_map.find(a_key);
			return found != a_map.end() ? found->second : 0;
		}

		[[nodiscard]] uint64_t Client(DMUI_ClientHandle a_client) noexcept { return Find(s_clients, a_client); }
		[[nodiscard]] uint64_t Page(DMUI_PageHandle a_page) noexcept { return Find(s_pages, a_page); }

		[[nodiscard]] DMUI_PageHandle OldPage(uint64_t a_page) noexcept
		{
			const std::scoped_lock lock{ s_lock };
			for (const auto& [old, page] : s_pages)
				if (page == a_page)
					return old;
			return DMUI_INVALID_PAGE_HANDLE;
		}

		[[nodiscard]] std::shared_ptr<Hotkey> FindHotkey(uint64_t a_token) noexcept
		{
			const std::scoped_lock lock{ s_lock };
			const auto found = s_hotkeys.find(a_token);
			return found != s_hotkeys.end() ? found->second : nullptr;
		}

		[[nodiscard]] ImVec2 Vec(DMUI_Vec2 a_value) noexcept { return { a_value.x, a_value.y }; }
		[[nodiscard]] DMUI_Vec2 Vec(ImVec2 a_value) noexcept { return { a_value.x, a_value.y }; }

		// ---- Called by the ABI 3 host ----

		void Ready() noexcept
		{
			const RenderExecution::Guard guard{ RenderExecution::Phase::kBackendInitialization };
			PresentationServices::SetDevice(Host().device());
			char language[16]{};
			Host().language(language, sizeof(language));
			Localization::SetLanguage(language);
			if (BeginBackendInitialization())
				CompleteBackendInitialization(nullptr);
		}

		// FailBackendInitialization would report every reason as a failed backend.
		void Unavailable(uint32_t a_reason) noexcept
		{
			auto& service = GetService();
			if (service.state.exchange(DMUI_HOST_STATE_UNAVAILABLE) == DMUI_HOST_STATE_UNAVAILABLE)
				return;
			service.unavailableReason.store(a_reason);
			if (service.registry.IsOpen())
				(void)service.registry.Freeze();
			service.registry.NotifyUnavailable(a_reason);
		}

		[[nodiscard]] uint64_t ClientOfPage(uint64_t a_page) noexcept
		{
			for (const auto& page : GetService().registry.OrderedPages())
				if (page.handle == a_page)
					return page.client;
			return 0;
		}

		// The registry turns a failed callback off without a word.
		[[nodiscard]] bool Succeeded(DMUI_Result a_result, std::string_view a_callback, uint64_t a_client) noexcept
		{
			if (a_result == DMUI_RESULT_OK)
				return true;
			for (const auto& client : GetService().registry.RegisteredClients())
				if (client.handle == a_client)
					REX::ERROR("DearModdingUI: client \"{}\" {} failed with {} and was disabled",
						client.id, a_callback, DMUI_ResultToString(a_result));
			return false;
		}

		bool DrawPage(uint64_t a_page, const Host3::Theme& a_theme) noexcept
		{
			const RenderExecution::Guard guard{ RenderExecution::Phase::kFrameDraw };
			if (s_drawnFrame != ImGui::GetFrameCount())
			{
				s_drawnFrame = ImGui::GetFrameCount();
				PresentationServices::BeginFrame();
				ModalCoordinator::BeginFrame();
			}
			AdoptTheme(a_theme);
			// 0.2 ran toolbar callbacks inside the frame, where they may draw.
			const auto client = ClientOfPage(a_page);
			std::erase_if(s_presses, [&](const Press& a_press) {
				if (a_press.client != client)
					return false;
				(void)InvokeAction(a_press.action);
				return true;
			});
			return DearModdingUI::DrawPage(a_page);
		}

		void KeepInStep() noexcept
		{
			++s_frame;
			PresentationServices::CompleteRenderSubmission();
			// A no-op unless the ABI 3 host moved to another device.
			PresentationServices::SetDevice(Host().device());
			Host3::State state{};
			(void)Host3::GetState(state);
			auto& visible = GetService().menuVisible;
			if (visible.exchange(state.menuVisible != 0) && !state.menuVisible)
			{
				ModalCoordinator::NotifyMenuClosed();
				SetActivePage(DMUI_INVALID_PAGE_HANDLE);
			}
		}

		// Each client's callbacks run while the ABI 3 host has that client active.
		void Frame(uint64_t a_client) noexcept
		{
			const RenderExecution::Guard guard{ RenderExecution::Phase::kFrameObservation };
			if (a_client == kHousekeeping)
				return KeepInStep();
			auto& registry = GetService().registry;
			const RenderExecution::ClientGuard client{ a_client, false };
			// The client drew nothing since the press, so its action runs without a page.
			std::erase_if(s_presses, [&](const Press& a_press) {
				if (a_press.client != a_client || a_press.frame == s_frame)
					return false;
				(void)Succeeded(registry.InvokeAction(a_press.action), "action", a_client);
				return true;
			});
			for (const auto& observer : registry.OrderedFrameObservers())
				// The ABI 3 host never sees the failure, so its dialog is freed here.
				if (observer.client == a_client && !observer.callbackFailed &&
					!Succeeded(registry.InvokeFrameObserver(observer.handle), "frame observer", a_client))
					(void)Host3::CancelDialog(Client(a_client), s_dialog);
		}

		void PageActivity(uint64_t a_previous, uint64_t a_active) noexcept
		{
			const auto active = OldPage(a_active);
			// Another client's observer may already have reported the new page.
			if (active || GetService().activePage.load() == OldPage(a_previous))
				SetActivePage(active);
		}

		Host3::Result RunAction(uint64_t a_token, bool a_pressed) noexcept
		{
			if (a_token & kHotkeyToken)
			{
				const auto token = a_token & ~kHotkeyToken;
				if (const auto hotkey = FindHotkey(token))
				{
					const RenderExecution::Guard guard{ RenderExecution::Phase::kFrameObservation };
					const RenderExecution::ClientGuard client{ hotkey->client, false };
					hotkey->callback(token, a_pressed ? 1u : 0u, hotkey->userData);
				}
				return DMUI_RESULT_OK;
			}
			if (!a_pressed)
				return DMUI_RESULT_OK;
			for (const auto& action : GetService().registry.OrderedActions())
				if (action.handle == a_token)
				{
					// Actions run before this frame's observers, which advance s_frame.
					s_presses.push_back({ action.client, a_token, s_frame + 1 });
					return DMUI_RESULT_OK;
				}
			return DMUI_RESULT_ACTION_NOT_FOUND;
		}

		// ---- Called by ABI 2 mods ----

		const DMUI_HostAPI& Old() noexcept { return HostAPI(); }

		// The ABI 3 host refused what the 0.2 registry took, so the handle is dead.
		[[nodiscard]] DMUI_Result Refuse(DMUI_Result a_result, uint64_t& a_handle) noexcept
		{
			a_handle = 0;
			return a_result;
		}

		DMUI_Result DMUI_CALL RegisterClient(
			const DMUI_ClientDescriptor* a_descriptor, DMUI_ClientHandle* a_client) noexcept
		{
			if (const auto result = Old().registerClient(a_descriptor, a_client); result != DMUI_RESULT_OK)
				return result;
			uint64_t client{};
			const auto result = Host3::RegisterClient({ a_descriptor->id, a_descriptor->displayName,
				a_descriptor->iconName, a_descriptor->bridgeSourceLabel, a_descriptor->version,
				a_descriptor->origin }, client);
			if (result != DMUI_RESULT_OK)
				return Refuse(result, *a_client);
			bool first{};
			{
				const std::scoped_lock lock{ s_lock };
				first = s_clients.empty();
				s_clients.emplace(*a_client, client);
			}
			if (first)
				(void)Host3::RegisterFrameObserver(client, kHousekeeping);
			(void)Host3::RegisterFrameObserver(client, *a_client);
			(void)Host3::RegisterPageActivityObserver(client);
			return DMUI_RESULT_OK;
		}

		DMUI_Result DMUI_CALL RegisterCategory(
			DMUI_ClientHandle a_client, const DMUI_CategoryDescriptor* a_descriptor) noexcept
		{
			if (const auto result = Old().registerCategory(a_client, a_descriptor); result != DMUI_RESULT_OK)
				return result;
			return Host3::RegisterCategory(Client(a_client), a_descriptor->id,
				a_descriptor->displayName, a_descriptor->iconName, a_descriptor->sortKey);
		}

		DMUI_Result DMUI_CALL RegisterPage(DMUI_ClientHandle a_client,
			const DMUI_PageDescriptor* a_descriptor, DMUI_PageHandle* a_page) noexcept
		{
			if (const auto result = Old().registerPage(a_client, a_descriptor, a_page); result != DMUI_RESULT_OK)
				return result;
			uint64_t page{};
			const auto result = Host3::RegisterPage(Client(a_client), { a_descriptor->id,
				a_descriptor->displayName, a_descriptor->categoryId, a_descriptor->summary,
				a_descriptor->iconName, a_descriptor->sortKey, a_descriptor->kind, *a_page }, page);
			if (result != DMUI_RESULT_OK)
				return Refuse(result, *a_page);
			const std::scoped_lock lock{ s_lock };
			s_pages.emplace(*a_page, page);
			return DMUI_RESULT_OK;
		}

		DMUI_Result DMUI_CALL RegisterAction(DMUI_ClientHandle a_client,
			const DMUI_ActionDescriptor* a_descriptor, DMUI_ActionHandle* a_action) noexcept
		{
			if (const auto result = Old().registerAction(a_client, a_descriptor, a_action); result != DMUI_RESULT_OK)
				return result;
			// ABI 2 toolbar ids are unique per client; ABI 3 ids are global and dotted.
			std::string id;
			(void)GetService().registry.CopyClientId(a_client, id);
			id.append(".").append(a_descriptor->id);
			uint64_t action{};
			const auto result = Host3::RegisterAction(Client(a_client), { id.c_str(),
				a_descriptor->displayLabel, a_descriptor->iconName, a_descriptor->tooltip, nullptr,
				a_descriptor->sortKey, 0u, false, *a_action }, action);
			return result == DMUI_RESULT_OK ? result : Refuse(result, *a_action);
		}

		DMUI_Result DMUI_CALL RegisterHotkey(DMUI_ClientHandle a_client,
			const DMUI_HotkeyActionDescriptor* a_descriptor, DMUI_HotkeyActionHandle* a_action) noexcept
		{
			if (!a_descriptor || !a_action || !a_descriptor->callback)
				return DMUI_RESULT_INVALID_ARGUMENT;
			auto hotkey = std::make_shared<Hotkey>(
				Hotkey{ a_client, 0, a_descriptor->callback, a_descriptor->userData });
			uint64_t token{};
			{
				const std::scoped_lock lock{ s_lock };
				token = s_nextHotkey++;
				s_hotkeys.emplace(token, hotkey);
			}
			const auto result = Host3::RegisterAction(Client(a_client), { a_descriptor->id,
				a_descriptor->displayName, nullptr, nullptr, a_descriptor->suggestedDefaultChord, 0,
				a_descriptor->contextPolicy, true, token | kHotkeyToken }, hotkey->action);
			if (result == DMUI_RESULT_OK)
			{
				*a_action = token;
				return result;
			}
			const std::scoped_lock lock{ s_lock };
			s_hotkeys.erase(token);
			return Refuse(result, *a_action);
		}

		DMUI_Result DMUI_CALL UnregisterHotkey(
			DMUI_ClientHandle a_client, DMUI_HotkeyActionHandle a_action) noexcept
		{
			const auto hotkey = FindHotkey(a_action);
			if (!hotkey || hotkey->client != a_client)
				return DMUI_RESULT_ACTION_NOT_FOUND;
			const auto result = Host3::UnregisterAction(Client(a_client), hotkey->action);
			const std::scoped_lock lock{ s_lock };
			s_hotkeys.erase(a_action);
			return result;
		}

		DMUI_Result DMUI_CALL SetHotkeyEnabled(
			DMUI_ClientHandle a_client, DMUI_HotkeyActionHandle a_action, uint32_t a_enabled) noexcept
		{
			const auto hotkey = FindHotkey(a_action);
			return hotkey ? Host3::SetActionEnabled(Client(a_client), hotkey->action, a_enabled != 0) :
				DMUI_RESULT_ACTION_NOT_FOUND;
		}

		DMUI_Result DMUI_CALL QueryHotkey(DMUI_ClientHandle a_client,
			DMUI_HotkeyActionHandle a_action, DMUI_HotkeyBindingInfo* a_binding) noexcept
		{
			const auto hotkey = FindHotkey(a_action);
			if (!a_binding || !hotkey)
				return a_binding ? DMUI_RESULT_ACTION_NOT_FOUND : DMUI_RESULT_INVALID_ARGUMENT;
			return Host3::GetActionBinding(
				Client(a_client), hotkey->action, a_binding->state, a_binding->chord);
		}

		DMUI_Result DMUI_CALL QueryState(DMUI_HostStateInfo* a_state) noexcept
		{
			if (!a_state)
				return DMUI_RESULT_INVALID_ARGUMENT;
			Host3::State state{};
			const auto result = Host3::GetState(state);
			*a_state = { state.state, state.unavailableReason, state.registrationOpen,
				state.clientCount, state.pageCount, state.demandedOverlayCount };
			return result;
		}

		DMUI_Result DMUI_CALL SelectPage(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept
		{
			return Host3::SelectPage(Client(a_client), Page(a_page));
		}

		// ABI 2 counts demands per page; ABI 3 has one switch.
		DMUI_Result DMUI_CALL RequestFrame(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept
		{
			const auto result = Old().requestFrame(a_client, a_page);
			return result == DMUI_RESULT_OK ?
				Host3::SetFrameDemand(Client(a_client), Page(a_page), true) : result;
		}

		DMUI_Result DMUI_CALL ReleaseFrame(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept
		{
			const auto result = Old().releaseFrame(a_client, a_page);
			return result == DMUI_RESULT_OK ? Host3::SetFrameDemand(Client(a_client), Page(a_page),
				GetService().registry.IsFrameDemanded(a_page)) : result;
		}

		DMUI_Result DMUI_CALL SetStatus(DMUI_ClientHandle a_client,
			DMUI_StatusSeverity a_severity, const char* a_message) noexcept
		{
			return Host3::SetStatus(Client(a_client), a_severity, a_message);
		}

		DMUI_Result DMUI_CALL PostNotification(
			DMUI_ClientHandle a_client, const DMUI_NotificationDescriptor* a_descriptor) noexcept
		{
			return a_descriptor ? Host3::PostNotification(Client(a_client), a_descriptor->severity,
				a_descriptor->title, a_descriptor->message, a_descriptor->durationMilliseconds) :
				DMUI_RESULT_INVALID_ARGUMENT;
		}

		DMUI_Result DMUI_CALL ReportDiagnostic(
			DMUI_ClientHandle a_client, const DMUI_DiagnosticDescriptor* a_descriptor) noexcept
		{
			return a_descriptor ? Host3::ReportDiagnostic(Client(a_client), a_descriptor->severity,
				a_descriptor->scope, a_descriptor->summary, a_descriptor->detail) :
				DMUI_RESULT_INVALID_ARGUMENT;
		}

		DMUI_Result DMUI_CALL ResolveText(const char* a_owner, const char* a_key,
			char* a_buffer, uint32_t a_capacity, uint32_t* a_required) noexcept
		{
			return Host3::ResolveText(a_owner, a_key, a_buffer, a_capacity, a_required);
		}

		DMUI_Result DMUI_CALL RequestDialog(DMUI_ClientHandle a_client,
			const DMUI_DialogDescriptor* a_descriptor, DMUI_DialogHandle* a_dialog) noexcept
		{
			if (!a_descriptor || !a_dialog)
				return DMUI_RESULT_INVALID_ARGUMENT;
			const auto result = Host3::RequestDialog(Client(a_client),
				{ a_descriptor->title, a_descriptor->body, a_descriptor->acceptLabel,
					a_descriptor->cancelLabel, a_descriptor->hint, a_descriptor->initialText,
					a_descriptor->kind, a_descriptor->maximumTextBytes }, *a_dialog);
			if (result == DMUI_RESULT_OK && RenderExecution::ActivePage() == DMUI_INVALID_PAGE_HANDLE)
				s_dialog = *a_dialog;
			return result;
		}

		DMUI_Result DMUI_CALL PollDialog(DMUI_ClientHandle a_client, DMUI_DialogHandle a_dialog,
			DMUI_DialogEvent* a_event, char* a_text, uint32_t a_capacity) noexcept
		{
			if (!a_event)
				return DMUI_RESULT_INVALID_ARGUMENT;
			Host3::DialogEvent event{};
			const auto result = Host3::PollDialog(Client(a_client), a_dialog, event, a_text, a_capacity);
			*a_event = { event.kind, event.submissionId, event.requiredTextCapacity };
			return result;
		}

		DMUI_Result DMUI_CALL ResolveDialog(DMUI_ClientHandle a_client, DMUI_DialogHandle a_dialog,
			uint64_t a_submission, uint32_t a_accepted, const char* a_error) noexcept
		{
			return Host3::ResolveDialog(Client(a_client), a_dialog, a_submission, a_accepted, a_error);
		}

		DMUI_Result DMUI_CALL CancelDialog(DMUI_ClientHandle a_client, DMUI_DialogHandle a_dialog) noexcept
		{
			return Host3::CancelDialog(Client(a_client), a_dialog);
		}

		DMUI_Result DMUI_CALL ConfigureOverlay(DMUI_ClientHandle a_client, DMUI_PageHandle a_page,
			const DMUI_ManagedOverlayOptions* a_options) noexcept
		{
			return a_options ? Host3::ConfigureOverlay(Client(a_client), Page(a_page),
				{ a_options->anchor, Vec(a_options->offset), Vec(a_options->size),
					Vec(a_options->minimumSize), Vec(a_options->maximumSize), a_options->opacity,
					a_options->contentScale, a_options->backgroundVisible, a_options->borderVisible,
					a_options->allowArrangement }) : DMUI_RESULT_INVALID_ARGUMENT;
		}

		DMUI_Result DMUI_CALL ResetOverlay(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept
		{
			return Host3::ResetOverlay(Client(a_client), Page(a_page));
		}

		DMUI_Result DMUI_CALL QueryOverlay(DMUI_ClientHandle a_client, DMUI_PageHandle a_page,
			DMUI_ManagedOverlayPlacement* a_placement) noexcept
		{
			if (!a_placement)
				return DMUI_RESULT_INVALID_ARGUMENT;
			Host3::OverlayInfo info{};
			const auto result = Host3::GetOverlayInfo(Client(a_client), Page(a_page), info);
			*a_placement = { info.anchor, Vec(info.offset), Vec(info.position), Vec(info.size),
				info.changeGeneration, info.arrangementCompleted, info.visible };
			return result;
		}

		DMUI_Result DMUI_CALL RequestOverlayFocus(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept
		{
			return Host3::SetOverlayFocus(Client(a_client), Page(a_page), true);
		}

		DMUI_Result DMUI_CALL ReleaseOverlayFocus(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept
		{
			return Host3::SetOverlayFocus(Client(a_client), Page(a_page), false);
		}

		DMUI_Result DMUI_CALL QueryOverlayFocus(DMUI_ClientHandle a_client, DMUI_PageHandle a_page,
			DMUI_OverlayFocusInfo* a_info) noexcept
		{
			if (!a_info)
				return DMUI_RESULT_INVALID_ARGUMENT;
			Host3::OverlayInfo info{};
			const auto result = Host3::GetOverlayInfo(Client(a_client), Page(a_page), info);
			*a_info = { info.focused, info.focusEndReason, info.focusGeneration };
			return result;
		}

		DMUI_Result DMUI_CALL GetPointerState(
			DMUI_ClientHandle a_client, DMUI_PointerState* a_state) noexcept
		{
			if (!a_state)
				return DMUI_RESULT_INVALID_ARGUMENT;
			Host3::Pointer pointer{};
			const auto result = Host3::GetPointer(Client(a_client), pointer);
			*a_state = { pointer.active, pointer.captured, Vec(pointer.position), Vec(pointer.viewport),
				Vec(pointer.wheel), pointer.down, pointer.pressed, pointer.released };
			return result;
		}

		[[nodiscard]] DMUI_HostAPI MakeTable() noexcept
		{
			// Every slot not replaced here draws, or owns what a draw call reads.
			auto table = Old();
			static auto ui = *table.ui;
			ui.getPointerState = &GetPointerState;
			table.ui = &ui;
			table.registerClient = &RegisterClient;
			table.registerCategory = &RegisterCategory;
			table.registerPage = &RegisterPage;
			table.registerAction = &RegisterAction;
			table.registerHotkeyAction = &RegisterHotkey;
			table.unregisterHotkeyAction = &UnregisterHotkey;
			table.setHotkeyActionEnabled = &SetHotkeyEnabled;
			table.queryHotkeyBinding = &QueryHotkey;
			table.queryState = &QueryState;
			table.selectPage = &SelectPage;
			table.requestFrame = &RequestFrame;
			table.releaseFrame = &ReleaseFrame;
			table.setStatus = &SetStatus;
			table.postNotification = &PostNotification;
			table.reportDiagnostic = &ReportDiagnostic;
			table.resolveText = &ResolveText;
			table.requestDialog = &RequestDialog;
			table.pollDialogEvent = &PollDialog;
			table.resolveDialogSubmission = &ResolveDialog;
			table.cancelDialog = &CancelDialog;
			table.configureOverlay = &ConfigureOverlay;
			table.resetOverlay = &ResetOverlay;
			table.queryOverlay = &QueryOverlay;
			table.requestOverlayFocus = &RequestOverlayFocus;
			table.releaseOverlayFocus = &ReleaseOverlayFocus;
			table.queryOverlayFocus = &QueryOverlayFocus;
			return table;
		}
	}
}

// The ABI 3 host forwards every request for major 2 here.
extern "C" __declspec(dllexport) const void* DMUI_GetAbi2API(
	uint32_t a_requested, const Abi2::HostServices* a_host) noexcept
{
	static const auto table = [a_host] {
		Abi2::SetHost(*a_host);
		DearModdingUI::Initialize();
		Abi2::Host3::Connect(a_host->api, { &Abi2::Ready, &Abi2::Unavailable, &Abi2::DrawPage,
			&Abi2::Frame, &Abi2::PageActivity, &Abi2::RunAction });
		return Abi2::MakeTable();
	}();
	return DearModdingUI::ServesAbiVersion(a_requested) ? &table : nullptr;
}

static_assert(std::is_same_v<decltype(&DMUI_GetAbi2API), Abi2::GetAPI>);
