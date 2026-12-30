#include "Host3.h"

// The one inline function both kits define; the linker would keep either body.
#define DMUI_ResultToString Abi3ResultToString
#include <DearModdingUI/API.h>
#include <DearModdingUI/CUIAPI.h>
#include <imgui_internal.h>

#include <cstring>
#include <deque>
#include <mutex>

namespace Abi2::Host3
{
	namespace
	{
		struct Token
		{
			uint64_t client;
			uint64_t value;
		};

		Callbacks s_callbacks{};
		const DMUI_HostAPI* s_api{};
		// The host keeps these addresses for the life of the process.
		std::mutex s_tokenLock;
		std::deque<Token> s_tokens;

		[[nodiscard]] Token* Keep(uint64_t a_client, uint64_t a_value)
		{
			const std::scoped_lock lock{ s_tokenLock };
			return &s_tokens.emplace_back(a_client, a_value);
		}

		template <class T>
		[[nodiscard]] T Sized() noexcept
		{
			T value{};
			value.structSize = sizeof(T);
			return value;
		}

		[[nodiscard]] DMUI_Vec2 Vec(ImVec2 a_value) noexcept { return { a_value.x, a_value.y }; }
		[[nodiscard]] ImVec2 Vec(DMUI_Vec2 a_value) noexcept { return { a_value.x, a_value.y }; }
		[[nodiscard]] DMUI_Vec2 Scaled(ImVec2 a_value, float a_scale) noexcept { return { a_value.x * a_scale, a_value.y * a_scale }; }

		[[nodiscard]] DMUI_Result AcquireContext(uint64_t a_client, bool& a_draws) noexcept
		{
			auto request = Sized<DMUI_ImGuiRequest>();
			request.ioSize = sizeof(ImGuiIO);
			request.styleSize = sizeof(ImGuiStyle);
			request.vec2Size = sizeof(ImVec2);
			request.vec4Size = sizeof(ImVec4);
			request.drawVertSize = sizeof(ImDrawVert);
			request.drawIdxSize = sizeof(ImDrawIdx);
			request.version = IMGUI_VERSION;
			request.commit = DMUI_IMGUI_COMMIT;
			auto access = Sized<DMUI_ImGuiAccess>();
			const auto result = s_api->ui->acquireImGui(a_client, &request, &access);
			a_draws = result == DMUI_RESULT_OK && access.context;
			if (a_draws)
			{
				ImGui::SetAllocatorFunctions(access.allocate, access.free, access.allocatorUserData);
				ImGui::SetCurrentContext(static_cast<ImGuiContext*>(access.context));
			}
			return result;
		}

		// The host lends its fonts only as pushed roles, so read each one back.
		[[nodiscard]] Theme ReadTheme(uint64_t a_client) noexcept
		{
			Theme theme{};
			for (uint32_t role = 0; role < theme.roles.size(); ++role)
			{
				if (s_api->ui->pushFont(a_client, role) != DMUI_RESULT_OK)
					continue;
				theme.roles[role] = { ImGui::GetFont(), ImGui::GetStyle().FontSizeBase };
				(void)s_api->ui->end(a_client, DMUI_UI_SCOPE_KIND_FONT);
			}
			auto tokens = Sized<DMUI_ThemeTokens>();
			if (s_api->ui->getThemeTokens(a_client, &tokens) == DMUI_RESULT_OK)
			{
				theme.accent = tokens.accent;
				theme.icon = tokens.icon;
				theme.info = tokens.info;
				theme.warning = tokens.warning;
				theme.error = tokens.error;
			}
			return theme;
		}

		DMUI_Result DMUI_CALL DrawPage(void* a_token)
		{
			const auto& token = *static_cast<const Token*>(a_token);
			bool draws{};
			const auto result = AcquireContext(token.client, draws);
			if (result != DMUI_RESULT_OK || !draws)
				return result;
			return s_callbacks.drawPage(token.value, ReadTheme(token.client)) ?
				DMUI_RESULT_OK : DMUI_RESULT_CALLBACK_FAILED;
		}

		DMUI_Result DMUI_CALL RunAction(const DMUI_ActionEvent* a_event, void* a_token)
		{
			return s_callbacks.action(static_cast<const Token*>(a_token)->value,
				a_event->kind == DMUI_ACTION_EVENT_PRESSED);
		}
	}

	void Connect(const void* a_api, const Callbacks& a_callbacks) noexcept
	{
		s_api = static_cast<const DMUI_HostAPI*>(a_api);
		s_callbacks = a_callbacks;
		// Only a font atlas fills these, and the atlas lives in the host's copy.
		ImTextInitClassifiers();
	}

	Result RegisterClient(const Client& a_client, uint64_t& a_handle) noexcept
	{
		auto descriptor = Sized<DMUI_ClientDescriptor>();
		descriptor.version = a_client.version;
		descriptor.id = a_client.id;
		descriptor.displayName = a_client.displayName;
		descriptor.icon = a_client.icon;
		descriptor.origin = a_client.origin;
		descriptor.bridgeSourceLabel = a_client.bridgeSourceLabel;
		descriptor.onHostReady = [](const DMUI_HostReadyInfo*, void*) { s_callbacks.ready(); };
		descriptor.onHostUnavailable = [](DMUI_UnavailableReason a_reason, void*) {
			s_callbacks.unavailable(a_reason);
		};
		return s_api->registerClient(&descriptor, &a_handle);
	}

	Result RegisterCategory(uint64_t a_client, const char* a_id,
		const char* a_displayName, const char* a_icon, int32_t a_sortKey) noexcept
	{
		auto descriptor = Sized<DMUI_CategoryDescriptor>();
		descriptor.sortKey = a_sortKey;
		descriptor.id = a_id;
		descriptor.displayName = a_displayName;
		descriptor.icon = a_icon;
		return s_api->registerCategory(a_client, &descriptor);
	}

	Result RegisterPage(uint64_t a_client, const Page& a_page, uint64_t& a_handle) noexcept
	{
		auto descriptor = Sized<DMUI_PageDescriptor>();
		descriptor.kind = a_page.kind;
		descriptor.sortKey = a_page.sortKey;
		descriptor.id = a_page.id;
		descriptor.displayName = a_page.displayName;
		descriptor.categoryId = a_page.categoryId;
		descriptor.summary = a_page.summary;
		descriptor.icon = a_page.icon;
		descriptor.draw = &DrawPage;
		descriptor.userData = Keep(a_client, a_page.token);
		return s_api->registerPage(a_client, &descriptor, &a_handle);
	}

	Result RegisterFrameObserver(uint64_t a_client, uint64_t a_token) noexcept
	{
		auto descriptor = Sized<DMUI_FrameObserverDescriptor>();
		descriptor.callback = [](void* a_data) {
			s_callbacks.frame(static_cast<const Token*>(a_data)->value);
		};
		descriptor.userData = Keep(a_client, a_token);
		DMUI_FrameObserverHandle handle{};
		return s_api->registerFrameObserver(a_client, &descriptor, &handle);
	}

	Result RegisterPageActivityObserver(uint64_t a_client) noexcept
	{
		auto descriptor = Sized<DMUI_PageActivityObserverDescriptor>();
		descriptor.callback = [](const DMUI_PageActivityInfo* a_info, void*) {
			s_callbacks.pageActivity(a_info->previousPage, a_info->activePage);
		};
		DMUI_PageActivityObserverHandle handle{};
		return s_api->registerPageActivityObserver(a_client, &descriptor, &handle);
	}

	Result RegisterAction(uint64_t a_client, const Action& a_action, uint64_t& a_handle) noexcept
	{
		auto descriptor = Sized<DMUI_ActionDescriptor>();
		descriptor.flags = a_action.bindable ? DMUI_ACTION_BINDABLE : DMUI_ACTION_TOOLBAR;
		descriptor.id = a_action.id;
		descriptor.displayName = a_action.displayName;
		descriptor.icon = a_action.icon;
		descriptor.tooltip = a_action.tooltip;
		descriptor.suggestedChord = a_action.suggestedChord;
		descriptor.callback = &RunAction;
		descriptor.userData = Keep(a_client, a_action.token);
		descriptor.sortKey = a_action.sortKey;
		descriptor.contextPolicy = a_action.contextPolicy;
		return s_api->registerAction(a_client, &descriptor, &a_handle);
	}

	Result UnregisterAction(uint64_t a_client, uint64_t a_action) noexcept
	{
		return s_api->unregisterAction(a_client, a_action);
	}

	Result SetActionEnabled(uint64_t a_client, uint64_t a_action, bool a_enabled) noexcept
	{
		return s_api->setActionEnabled(a_client, a_action, a_enabled ? 1u : 0u);
	}

	Result GetActionBinding(uint64_t a_client, uint64_t a_action,
		uint32_t& a_state, char (&a_chord)[32]) noexcept
	{
		auto binding = Sized<DMUI_ActionBindingInfo>();
		const auto result = s_api->getActionBinding(a_client, a_action, &binding);
		a_state = binding.state;
		static_assert(sizeof(binding.chord) == sizeof(a_chord));
		std::memcpy(a_chord, binding.chord, sizeof(a_chord));
		return result;
	}

	Result GetState(State& a_state) noexcept
	{
		auto state = Sized<DMUI_HostStateInfo>();
		const auto result = s_api->getState(&state);
		a_state = { state.state, state.unavailableReason, state.registrationOpen,
			state.clientCount, state.pageCount, state.demandedOverlayCount, state.menuVisible };
		return result;
	}

	Result SelectPage(uint64_t a_client, uint64_t a_page) noexcept
	{
		return s_api->selectPage(a_client, a_page);
	}

	Result SetFrameDemand(uint64_t a_client, uint64_t a_page, bool a_demanded) noexcept
	{
		return s_api->setFrameDemand(a_client, a_page, a_demanded ? 1u : 0u);
	}

	Result SetStatus(uint64_t a_client, uint32_t a_severity, const char* a_message) noexcept
	{
		return s_api->setStatus(a_client, a_severity, a_message);
	}

	Result PostNotification(uint64_t a_client, uint32_t a_severity,
		const char* a_title, const char* a_message, uint32_t a_milliseconds) noexcept
	{
		auto descriptor = Sized<DMUI_NotificationDescriptor>();
		descriptor.severity = a_severity;
		descriptor.durationSeconds = static_cast<float>(a_milliseconds) / 1000.0f;
		descriptor.message = a_message;
		descriptor.title = a_title;
		return s_api->postNotification(a_client, &descriptor);
	}

	Result ReportDiagnostic(uint64_t a_client, uint32_t a_severity,
		const char* a_scope, const char* a_summary, const char* a_detail) noexcept
	{
		auto descriptor = Sized<DMUI_DiagnosticDescriptor>();
		descriptor.severity = a_severity;
		descriptor.scope = a_scope;
		descriptor.summary = a_summary;
		descriptor.detail = a_detail;
		return s_api->reportDiagnostic(a_client, &descriptor);
	}

	Result ResolveText(const char* a_owner, const char* a_key,
		char* a_buffer, uint32_t a_capacity, uint32_t* a_required) noexcept
	{
		return s_api->resolveText(a_owner, a_key, a_buffer, a_capacity, a_required);
	}

	Result RequestDialog(uint64_t a_client, const Dialog& a_dialog, uint64_t& a_handle) noexcept
	{
		auto descriptor = Sized<DMUI_DialogDescriptor>();
		descriptor.kind = a_dialog.kind;
		// ABI 2 counts the terminator.
		descriptor.maxBytes = a_dialog.maximumTextBytes - 1u;
		descriptor.title = a_dialog.title;
		descriptor.body = a_dialog.body;
		descriptor.acceptLabel = a_dialog.acceptLabel;
		descriptor.cancelLabel = a_dialog.cancelLabel;
		descriptor.hint = a_dialog.hint;
		descriptor.initialText = a_dialog.initialText;
		return s_api->requestDialog(a_client, &descriptor, &a_handle);
	}

	Result PollDialog(uint64_t a_client, uint64_t a_dialog,
		DialogEvent& a_event, char* a_text, uint32_t a_capacity) noexcept
	{
		auto event = Sized<DMUI_DialogEvent>();
		const auto result = s_api->pollDialogEvent(a_client, a_dialog, &event, a_text, a_capacity);
		a_event = { event.submissionId, event.kind, event.requiredTextCapacity };
		return result;
	}

	Result ResolveDialog(uint64_t a_client, uint64_t a_dialog,
		uint64_t a_submission, uint32_t a_accepted, const char* a_error) noexcept
	{
		return s_api->resolveDialogSubmission(a_client, a_dialog, a_submission, a_accepted, a_error);
	}

	Result CancelDialog(uint64_t a_client, uint64_t a_dialog) noexcept
	{
		return s_api->cancelDialog(a_client, a_dialog);
	}

	Result ConfigureOverlay(uint64_t a_client, uint64_t a_page, const Overlay& a_overlay) noexcept
	{
		auto options = Sized<DMUI_ManagedOverlayOptions>();
		options.anchor = a_overlay.anchor;
		options.measure = DMUI_OVERLAY_MEASURE_PIXELS;
		options.offset = Vec(a_overlay.offset);
		options.size = Vec(a_overlay.size);
		// ABI 2 scales the limits with the content, in pixels too.
		options.minimumSize = Scaled(a_overlay.minimumSize, a_overlay.contentScale);
		options.maximumSize = Scaled(a_overlay.maximumSize, a_overlay.contentScale);
		options.opacity = a_overlay.opacity;
		options.contentScale = a_overlay.contentScale;
		options.backgroundVisible = a_overlay.backgroundVisible;
		options.borderVisible = a_overlay.borderVisible;
		options.allowArrangement = a_overlay.allowArrangement;
		return s_api->configureOverlay(a_client, a_page, &options);
	}

	Result ResetOverlay(uint64_t a_client, uint64_t a_page) noexcept
	{
		return s_api->resetOverlay(a_client, a_page);
	}

	Result SetOverlayFocus(uint64_t a_client, uint64_t a_page, bool a_focused) noexcept
	{
		return s_api->setOverlayFocus(a_client, a_page, a_focused ? 1u : 0u);
	}

	Result GetOverlayInfo(uint64_t a_client, uint64_t a_page, OverlayInfo& a_info) noexcept
	{
		auto info = Sized<DMUI_OverlayInfo>();
		const auto result = s_api->getOverlayInfo(a_client, a_page, &info);
		a_info = { info.anchor, Vec(info.offset), Vec(info.position), Vec(info.size),
			info.changeGeneration, info.arrangementCompleted, info.visible,
			info.focused, info.focusEndReason, info.focusGeneration };
		return result;
	}

	Result GetPointer(uint64_t a_client, Pointer& a_pointer) noexcept
	{
		auto state = Sized<DMUI_PointerState>();
		const auto result = s_api->ui->getPointerState(a_client, &state);
		a_pointer = { state.active, state.captured, state.down, state.pressed, state.released,
			Vec(state.position), Vec(state.viewport), Vec(state.wheel) };
		return result;
	}
}
