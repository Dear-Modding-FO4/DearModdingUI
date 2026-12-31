#define DMUI_HOST_EXPORTS
#include <DearModdingUI/controls/Section.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/host/ModalCoordinator.h>
#include <DearModdingUI/host/FieldRegistry.h>
#include <DearModdingUI/host/PageFilter.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/ImGuiRecovery.h>
#include "ui/API.h"
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include "HostAPIEntries.h"
#include "HostContext.h"
#include "HostLegacyAbi.h"
#include "ui/Scopes.h"

#include <Support/Runtime.h>
#include <Support/SizedStruct.h>

#include <REX/REX.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <format>
#include <intrin.h>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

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

		// Pages draw inside the frame, so isolate the host's frame state.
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
				"groups {}->{}, item flags {}->{}, popups {}->{}, disabled {}->{})"sv,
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
				after.disabled);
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
			const auto result = a_invoke();
			if (result != DMUI_RESULT_OK)
			{
				const auto recovered = recovery->RecoverFailure();
				a_disable();
				LogImGuiRecovery(a_identity, recovered);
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
			.abiMajor = DMUI_ABI_MAJOR,
			.ui = &UI::API(),
			.registerClient = &ApiRegisterClient,
			.registerCategory = &ApiRegisterCategory,
			.registerPage = &ApiRegisterPage,
			.getState = &ApiGetState,
			.selectPage = &ApiSelectPage,
			.setFrameDemand = &ApiSetFrameDemand,
			.registerFrameObserver = &ApiRegisterFrameObserver,
			.registerPageActivityObserver = &ApiRegisterPageActivityObserver,
			.declareFields = &ApiDeclareFields,
			.revealField = &ApiRevealField,
			.registerAction = &ApiRegisterAction,
			.unregisterAction = &ApiUnregisterAction,
			.setActionEnabled = &ApiSetActionEnabled,
			.getActionBinding = &ApiGetActionBinding,
			.setStatus = &ApiSetStatus,
			.postNotification = &ApiPostNotification,
			.reportDiagnostic = &ApiReportDiagnostic,
			.requestDialog = &ApiRequestDialog,
			.pollDialogEvent = &ApiPollDialogEvent,
			.resolveDialogSubmission = &ApiResolveDialogSubmission,
			.cancelDialog = &ApiCancelDialog,
			.createImage = &ApiCreateImage,
			.updateImage = &ApiUpdateImage,
			.releaseImage = &ApiReleaseImage,
			.getImageInfo = &ApiGetImageInfo,
			.configureOverlay = &ApiConfigureOverlay,
			.resetOverlay = &ApiResetOverlay,
			.setOverlayFocus = &ApiSetOverlayFocus,
			.getOverlayInfo = &ApiGetOverlayInfo,
			.resolveText = &ApiResolveText,
			.resolveIconGlyph = &ApiResolveIconGlyph,
			.openExternal = &ApiOpenExternal,
			.closeMenu = &ApiCloseMenu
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

		HostSettings::RefreshGameColors();
		service.registry.NotifyReady();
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
		return ShellNeedsFrame() ||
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

	bool ShellNeedsFrame() noexcept
	{
		return IsMenuVisible() || GetService().closingFrame.load(std::memory_order_acquire);
	}

	bool TakeClosingFrame() noexcept
	{
		return GetService().closingFrame.exchange(false, std::memory_order_acq_rel);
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

	bool InputPausesGame() noexcept
	{
		return IsMenuVisible() ||
			!PresentationServices::KeepsGameRunning(GetService().overlayFocus.Holder());
	}

	DMUI_PageHandle PointerOwnerPage() noexcept
	{
		return IsMenuVisible() ? DMUI_INVALID_PAGE_HANDLE : GetService().overlayFocus.Holder();
	}

	HotkeyContextState CurrentHotkeyContext(bool a_gameplaySafe) noexcept
	{
		return { CurrentInputMode(), PresentationServices::HasActiveDialog(), a_gameplaySafe };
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
				UI::PageScopes scopes{ {
					page != pages.end() ? std::string_view{ page->clientId } : std::string_view{},
					PageFilter::BeginDraw(a_page)
				} };
				MarkSectionContentStart();
				const auto result = service.registry.InvokePage(a_page);
				// The page keeps running, so each scope kind it leaves open is said once.
				if (const auto* leftOpen = scopes.CloseLeftOpen();
					leftOpen && result == DMUI_RESULT_OK && page != pages.end())
					ReportClientProblem(
						page->client,
						DMUI_SEVERITY_WARNING,
						page->id,
						"The page left a {} scope open; the host closed it",
						leftOpen);
				if (result == DMUI_RESULT_OK && UI::IsFiltering() && scopes.Matches() == 0)
					PageFilter::DrawNoMatches(a_page);
				PageFilter::EndDraw(a_page, scopes.Rows(), scopes.Revealed());
				return result;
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

	void PressAction(DMUI_ActionHandle a_action) noexcept
	{
		Actions::Press(a_action);
	}

	void ObserveFrame() noexcept
	{
		auto& service = GetService();
		auto& registry = service.registry;
		if (!ShellNeedsFrame())
			SetActivePageState(service, DMUI_INVALID_PAGE_HANDLE);
		if (service.state.load(std::memory_order_acquire) != DMUI_HOST_STATE_READY)
			return;
		Actions::DispatchQueued(
			[](DMUI_ClientHandle a_client, std::string_view a_action, DMUI_Result a_result) noexcept {
				REX::ERROR("DearModdingUI: action \"{}\" failed with {} and was disabled"sv,
					a_action, DMUI_ResultToString(a_result));
				ReportClientProblem(
					a_client,
					DMUI_SEVERITY_ERROR,
					a_action,
					"The action failed with {} and is off until the game restarts",
					DMUI_ResultToString(a_result));
			});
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
		// Actions register at any time; the shell reads this frame's set.
		thread_local Support::Derived<uint64_t, std::vector<RegisteredAction>> actions;
		return actions.Get(Actions::Revision(), [](std::vector<RegisteredAction>& a_actions) {
			a_actions = Actions::Registered();
			const auto& clients = RegisteredClients();
			for (auto& action : a_actions)
			{
				const auto client = std::ranges::find(
					clients, action.client, &RegisteredClient::handle);
				action.clientDisplayName =
					client != clients.end() ? client->displayName : action.clientId;
				// The icon is picked from the name as registered, before translation.
				action.iconSelection = ResolveIconSelection(
					action.iconName, IconMetadata(action.clientId, action.displayLabel));
				Localization::Translate(action.displayLabel, action.clientId);
				Localization::Translate(action.tooltip, action.clientId);
			}
			std::ranges::sort(a_actions, [](const auto& a_left, const auto& a_right) {
				return std::tie(a_left.client, a_left.sortKey, a_left.id) <
					std::tie(a_right.client, a_right.sortKey, a_right.id);
			});
		});
	}

	// Fields whose page is not registered are skipped; they have nowhere to open.
	static std::vector<NavigationField> SearchableFields(const NavigationModel& a_model)
	{
		std::vector<NavigationField> fields;
		for (const auto& declared : FieldRegistry::All())
		{
			const auto* client = a_model.FindClient(declared->client);
			if (!client)
				continue;
			for (const auto& field : declared->fields)
			{
				const NavigationPage* page{};
				for (const auto& category : client->categories)
				{
					const auto found = std::ranges::find(
						category.pages, field.pageId, &NavigationPage::id);
					if (found != category.pages.end())
						page = &*found;
				}
				if (!page)
					continue;
				NavigationField entry{
					.client = client->handle,
					.page = page->handle,
					.clientId = client->id,
					.clientDisplayName = client->displayName,
					.id = field.id,
					.label = field.label,
					.help = field.help,
					.searchWords = field.searchWords,
					.path = { page->displayName },
					.iconSelection = page->iconSelection
				};
				Localization::Translate(entry.label, client->id);
				Localization::Translate(entry.help, client->id);
				for (const auto& section : field.sectionTitles)
					Localization::Translate(entry.path.emplace_back(section), client->id);
				fields.push_back(std::move(entry));
			}
		}
		return fields;
	}

	const NavigationModel& Navigation() noexcept
	{
		// Search covers actions and fields, so the index follows them too.
		thread_local Support::Derived<std::tuple<uint64_t, uint64_t, uint64_t>, NavigationModel> model;
		thread_local uint64_t builds{};
		const auto& registry = GetService().registry;
		return model.Get(
			std::tuple{ registry.Revision(), Actions::Revision(), FieldRegistry::Revision() },
			[&](NavigationModel& a_model) {
				a_model = registry.Navigation();
				a_model.BuildSearchIndex(OrderedActions(), SearchableFields(a_model));
				a_model.build = ++builds;
			});
	}

	void MarkMCMClient(std::string_view a_id) noexcept
	{
		GetService().registry.SetClientOrigin(a_id, ClientOrigin::kMCM);
	}

	DMUI_Result SetHostStatus(
		DMUI_Severity a_severity,
		std::string_view a_message) noexcept
	{
		return GetService().status.Set(
			StatusOwnerKind::kHost,
			kHostDisplayName,
			a_severity,
			a_message);
	}

	void ReportClientProblemArgs(
		DMUI_ClientHandle a_client,
		DMUI_Severity a_severity,
		std::string_view a_scope,
		std::string_view a_format,
		std::format_args a_arguments) noexcept
	{
		try
		{
			const std::string scope{ a_scope };
			const auto summary = std::vformat(a_format, a_arguments);
			auto diagnostic = Support::MakeSized<DMUI_DiagnosticDescriptor>();
			diagnostic.severity = a_severity;
			diagnostic.scope = scope.c_str();
			diagnostic.summary = summary.c_str();
			(void)GetService().diagnostics.Report(a_client, diagnostic);
		}
		catch (...)
		{}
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

	namespace
	{
		// A client asks again for each lower minor, so one line per outcome is enough.
		[[nodiscard]] bool FirstOutcome(const std::string& a_plugin, bool a_served)
		{
			static std::mutex s_mutex;
			static std::set<std::pair<std::string, bool>> s_seen;
			const std::scoped_lock lock{ s_mutex };
			return s_seen.emplace(a_plugin, a_served).second;
		}

		[[nodiscard]] std::string_view RefusalReason(uint32_t a_requested) noexcept
		{
			const auto major = DMUI_ABI_VERSION_MAJOR(a_requested);
			if (major == kLegacyAbiMajor && !LegacyHostLoaded())
				return "DearModdingUI-ABI2.dll is missing or did not load, so reinstall DearModdingUI"sv;
			if (major < kLegacyAbiMajor)
				return "that ABI is no longer supported, so update the mod"sv;
			return "the mod is newer than this host, so update DearModdingUI"sv;
		}

		const DMUI_HostAPI* ServeAbi(uint32_t a_requested, const void* a_caller) noexcept
		{
			const auto major = DMUI_ABI_VERSION_MAJOR(a_requested);
			const auto minor = DMUI_ABI_VERSION_MINOR(a_requested);
			const DMUI_HostAPI* api{};
			if (ServesAbiVersion(a_requested))
				api = &HostAPI();
			else if (major == kLegacyAbiMajor)
				api = LegacyHostAPI(a_requested);

			// A refused client cannot describe itself, so name its module.
			auto plugin = Support::GetModuleNameAt(a_caller);
			if (plugin.empty())
				plugin = "<unknown plugin>";
			if (!FirstOutcome(plugin, api != nullptr))
				return api;
			if (api)
			{
				REX::INFO("DearModdingUI: {} uses ABI {}.{}{}"sv, plugin, major, minor,
					major == kLegacyAbiMajor ? ", served by DearModdingUI-ABI2.dll"sv : ""sv);
				return api;
			}
			const auto reason = RefusalReason(a_requested);
			const auto* const code = DMUI_ResultToString(DMUI_RESULT_UNSUPPORTED_ABI);
			REX::WARN("DearModdingUI: {} was refused ABI {}.{} ({}); this host has {}.{}: {}"sv,
				plugin, major, minor, code, DMUI_ABI_MAJOR, DMUI_ABI_MINOR, reason);
			// A client refused only for its minor still gets a lower one.
			const auto served = major == DMUI_ABI_MAJOR ||
				(major == kLegacyAbiMajor && LegacyHostLoaded());
			if (!served)
				ReportClientProblem(DMUI_INVALID_CLIENT_HANDLE, DMUI_SEVERITY_ERROR, plugin,
					"Refused ABI {}.{} ({}): {}", major, minor, code, reason);
			return api;
		}
	}
}

DMUI_EXPORT const DMUI_HostAPI* DMUI_CALL DMUI_GetAPI(
	uint32_t a_requestedAbiVersion) noexcept
{
	return DearModdingUI::ServeAbi(a_requestedAbiVersion, _ReturnAddress());
}
