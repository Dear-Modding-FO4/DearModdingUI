#include "../support/DearModdingUITestSupport.h"
#include <DearModdingUI/host/Actions.h>
#include <Support/SizedStruct.h>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using namespace support::host;
	namespace Support = DearModdingUI::Support;

	namespace
	{
		struct ActionCalls
		{
			uint32_t calls{};
		};

		DMUI_Result DMUI_CALL FailingAction(const DMUI_ActionEvent*, void* a_userData) noexcept
		{
			++static_cast<ActionCalls*>(a_userData)->calls;
			return DMUI_RESULT_INVALID_ARGUMENT;
		}

		DMUI_Result DMUI_CALL ThrowingAction(const DMUI_ActionEvent*, void* a_userData)
		{
			++static_cast<ActionCalls*>(a_userData)->calls;
			throw 1;
		}

		DMUI_Result DMUI_CALL CountingAction(const DMUI_ActionEvent*, void* a_userData) noexcept
		{
			++static_cast<ActionCalls*>(a_userData)->calls;
			return DMUI_RESULT_OK;
		}
	}

	void run_registry_lifecycle_checks(Runner& runner)
	{
		runner.test("an action whose callback fails is quarantined", [] {
			ActionRegistry registry;
			ActionCalls failing;
			ActionCalls throwing;
			ActionCalls healthy;
			const auto add = [&](const char* a_id, DMUI_ActionCallback a_callback, ActionCalls& a_calls) {
				auto descriptor = Support::MakeSized<DMUI_ActionDescriptor>();
				descriptor.id = a_id;
				descriptor.displayName = a_id;
				descriptor.callback = a_callback;
				descriptor.userData = &a_calls;
				DMUI_ActionHandle handle{};
				require(registry.Register(1, descriptor, handle) == DMUI_RESULT_OK,
					"action registration failed");
				return handle;
			};
			const auto failingAction = add("Example.Fails", &FailingAction, failing);
			const auto throwingAction = add("Example.Throws", &ThrowingAction, throwing);
			const auto healthyAction = add("Example.Counts", &CountingAction, healthy);
			const auto fire = [&] {
				registry.Press(failingAction);
				registry.Press(throwingAction);
				registry.Press(healthyAction);
				registry.DispatchQueued();
			};
			fire();
			fire();
			require(failing.calls == 1 && throwing.calls == 1 && healthy.calls == 2,
				"a failed action was invoked again or isolated a healthy one");
			for (const auto& action : registry.Registered())
				require(action.callbackFailed == (action.handle != healthyAction),
					"callback failure was not recorded on exactly the failing actions");
		});

		runner.test("registry freeze rejects late clients and pages", [] {
			Registry registry;
			CallbackState state;
			const auto client = AddClient(registry, "freeze.mod", "Freeze", state);
			require(registry.Freeze(), "registry did not freeze");
			auto lateClient = Client("late.mod", "Late", state);
			DMUI_ClientHandle clientHandle{};
			require(registry.RegisterClient(
						&lateClient, &clientHandle) ==
					DMUI_RESULT_REGISTRATION_CLOSED,
				"late client was accepted");
			auto latePage = Page("late", "Late", "General", 0, DMUI_PAGE_KIND_SETTINGS, state);
			DMUI_PageHandle pageHandle{};
			require(registry.RegisterPage(client, &latePage, &pageHandle) ==
					DMUI_RESULT_REGISTRATION_CLOSED,
				"late page was accepted");
		});

		runner.test("ready and unavailable notifications happen exactly once", [] {
			CallbackState readyState;
			Registry readyRegistry;
			(void)AddClient(readyRegistry, "ready.mod", "Ready", readyState);
			require(readyRegistry.Freeze(), "ready registry did not freeze");
			readyRegistry.NotifyReady();
			readyRegistry.NotifyReady();
			readyRegistry.NotifyUnavailable(DMUI_UNAVAILABLE_BACKEND_FAILED);
			require(readyState.ready == 1 && readyState.unavailable == 0,
				"ready client received duplicate or mixed notifications");

			CallbackState unavailableState;
			Registry unavailableRegistry;
			(void)AddClient(
				unavailableRegistry, "fallback.mod", "Fallback", unavailableState);
			require(unavailableRegistry.Freeze(), "unavailable registry did not freeze");
			unavailableRegistry.NotifyUnavailable(DMUI_UNAVAILABLE_BACKEND_FAILED);
			unavailableRegistry.NotifyUnavailable(DMUI_UNAVAILABLE_HOST_DISABLED);
			unavailableRegistry.NotifyReady();
			require(unavailableState.ready == 0 && unavailableState.unavailable == 1,
				"unavailable client received duplicate or mixed notifications");
			require(unavailableState.reason == DMUI_UNAVAILABLE_BACKEND_FAILED,
				"unavailable reason changed");
		});

		runner.test("ready, page and unavailable callback failures are isolated", [] {
			CallbackState readyState;
			Registry readyRegistry;
			auto readyClient = Client("throw-ready.mod", "Throw Ready", readyState);
			readyClient.onHostReady = &ThrowReady;
			DMUI_ClientHandle readyHandle{};
			require(readyRegistry.RegisterClient(
						&readyClient, &readyHandle) == DMUI_RESULT_OK,
				"throwing ready client was not registered");
			AddCategory(readyRegistry, readyHandle, "general", "General");
			const auto readyPage = AddPage(
				readyRegistry,
				readyHandle,
				"settings",
				"Settings",
				"general",
				0,
				DMUI_PAGE_KIND_SETTINGS,
				readyState);
			require(readyRegistry.Freeze(), "throwing ready registry did not freeze");
			readyRegistry.NotifyReady();
			require(readyRegistry.PageFailed(readyPage),
				"a client with a throwing ready callback remained drawable");

			CallbackState drawState;
			Registry drawRegistry;
			const auto drawClient = AddClient(
				drawRegistry, "throw-draw.mod", "Throw Draw", drawState);
			AddCategory(drawRegistry, drawClient, "general", "General");
			auto drawPageDescriptor = Page(
				"settings", "Settings", "general", 0, DMUI_PAGE_KIND_SETTINGS, drawState);
			unsigned invocations{};
			drawPageDescriptor.userData = &invocations;
			drawPageDescriptor.draw = [](void* a_data) -> DMUI_Result {
				++*static_cast<unsigned*>(a_data);
				throw 1;
			};
			DMUI_PageHandle drawPage{};
			require(drawRegistry.RegisterPage(
						drawClient, &drawPageDescriptor, &drawPage) == DMUI_RESULT_OK,
				"throwing draw page was not registered");
			require(drawRegistry.InvokePage(drawPage) == DMUI_RESULT_CALLBACK_FAILED,
				"a throwing page escaped its host guard");
			require(drawRegistry.InvokePage(drawPage) == DMUI_RESULT_CALLBACK_FAILED &&
					invocations == 1,
				"a faulted page was invoked again");
			require(drawRegistry.PageFailed(drawPage) && drawRegistry.HasSettingsPages(),
				"faulting a page removed the host's settings shell");
			auto uiErrorDescriptor = Page(
				"ui-error", "UI error", "general", 1, DMUI_PAGE_KIND_SETTINGS, drawState);
			unsigned errorInvocations{};
			uiErrorDescriptor.userData = &errorInvocations;
			uiErrorDescriptor.draw = [](void* a_data) -> DMUI_Result {
				++*static_cast<unsigned*>(a_data);
				return DMUI_RESULT_UNSUPPORTED_ABI;
			};
			DMUI_PageHandle uiErrorPage{};
			require(
				drawRegistry.RegisterPage(
					drawClient, &uiErrorDescriptor, &uiErrorPage) == DMUI_RESULT_OK &&
					drawRegistry.InvokePage(uiErrorPage) == DMUI_RESULT_UNSUPPORTED_ABI &&
					drawRegistry.PageFailed(uiErrorPage) &&
					drawRegistry.InvokePage(uiErrorPage) == DMUI_RESULT_CALLBACK_FAILED &&
					errorInvocations == 1,
				"a page callback error was swallowed or the callback retried");
			auto linkDescriptor = Page(
				"failed-link", "Failed link", "general", 2, DMUI_PAGE_KIND_SETTINGS, drawState);
			linkDescriptor.draw = [](void*) -> DMUI_Result {
				return DMUI_RESULT_EXTERNAL_OPEN_FAILED;
			};
			DMUI_PageHandle linkPage{};
			require(
				drawRegistry.RegisterPage(
					drawClient, &linkDescriptor, &linkPage) == DMUI_RESULT_OK &&
					drawRegistry.InvokePage(linkPage) == DMUI_RESULT_OK &&
					!drawRegistry.PageFailed(linkPage),
				"a link that failed to open disabled its page");

			CallbackState unavailableState;
			CallbackState healthyState;
			Registry unavailableRegistry;
			auto unavailableClient = Client(
				"throw-unavailable.mod", "Throw Unavailable", unavailableState);
			unavailableClient.onHostUnavailable = &ThrowUnavailable;
			DMUI_ClientHandle unavailableHandle{};
			require(unavailableRegistry.RegisterClient(
						&unavailableClient,
						&unavailableHandle) == DMUI_RESULT_OK,
				"throwing unavailable client was not registered");
			(void)AddClient(
				unavailableRegistry, "healthy.mod", "Healthy", healthyState);
			require(unavailableRegistry.Freeze(), "unavailable registry did not freeze");
			unavailableRegistry.NotifyUnavailable(DMUI_UNAVAILABLE_BACKEND_FAILED);
			require(healthyState.unavailable == 1,
				"a throwing unavailable callback blocked the next client");
		});

		runner.test("frame demand is a switch for overlay pages of the owning client", [] {
			Registry registry;
			CallbackState state;
			const auto client = AddClient(registry, "frames.mod", "Frames", state);
			const auto other = AddClient(registry, "other.mod", "Other", state);
			AddCategory(registry, client, "general", "General");
			AddCategory(registry, client, "hud", "HUD");
			const auto settings = AddPage(registry, client, "settings", "Settings", "general", 0,
				DMUI_PAGE_KIND_SETTINGS, state);
			const auto overlay = AddPage(registry, client, "overlay", "Overlay", "hud", 0,
				DMUI_PAGE_KIND_OVERLAY, state);
			require(registry.SetFrameDemand(client, settings, true) == DMUI_RESULT_INVALID_PAGE_KIND,
				"settings page requested overlay frames");
			require(registry.SetFrameDemand(other, overlay, true) == DMUI_RESULT_PAGE_NOT_FOUND &&
					registry.SetFrameDemand(9999, overlay, true) == DMUI_RESULT_CLIENT_NOT_FOUND,
				"a foreign or unknown client changed the demand");
			require(registry.SetFrameDemand(client, overlay, true) == DMUI_RESULT_OK &&
					registry.SetFrameDemand(client, overlay, true) == DMUI_RESULT_OK,
				"repeated overlay request failed");
			require(registry.DemandedOverlayCount() == 1, "one overlay counted twice");
			require(registry.SetFrameDemand(client, overlay, false) == DMUI_RESULT_OK &&
					!registry.IsFrameDemanded(overlay) && registry.DemandedOverlayCount() == 0,
				"one release did not end the demand");
			require(registry.SetFrameDemand(client, overlay, false) == DMUI_RESULT_OK,
				"releasing an idle overlay failed");
			require(registry.HasSettingsPages(), "overlay behavior hid modal settings");
		});
	}
}
