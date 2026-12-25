#include "../support/DearModdingUITestSupport.h"

#include <algorithm>
#include <string>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using namespace support::host;

	void run_registry_registration_checks(Runner& runner)
	{
		runner.test("registration rejects duplicate IDs in their scopes and unknown capabilities", [] {
			Registry registry;
			CallbackState state;
			const auto first = AddClient(registry, "a.mod", "A", state);
			auto duplicate = Client("a.mod", "Other", state);
			DMUI_ClientHandle client{};
			require(registry.RegisterClient(&duplicate, &client) ==
					DMUI_RESULT_DUPLICATE_CLIENT_ID,
				"duplicate client ID was accepted");
			auto unknown = Client("c.mod", "C", state);
			unknown.capabilities = UINT32_C(0x80000000);
			require(registry.RegisterClient(&unknown, &client) == DMUI_RESULT_INVALID_DESCRIPTOR,
				"a capability this host lacks was accepted");
			const auto second = AddClient(registry, "b.mod", "B", state);
			AddCategory(registry, first, "general", "General");
			AddCategory(registry, second, "general", "General");
			(void)AddPage(registry, first, "settings", "Settings", "general", 0,
				DMUI_PAGE_KIND_SETTINGS, state);
			auto page = Page("settings", "Duplicate", "general", 0,
				DMUI_PAGE_KIND_SETTINGS, state);
			DMUI_PageHandle pageHandle{};
			require(registry.RegisterPage(first, &page, &pageHandle) ==
					DMUI_RESULT_DUPLICATE_PAGE_ID,
				"duplicate page ID in one client was accepted");
			require(registry.RegisterPage(second, &page, &pageHandle) == DMUI_RESULT_OK,
				"same page ID in another client was rejected");
		});

		runner.test("action IDs are client scoped and registration closes on freeze", [] {
			Registry registry;
			CallbackState state;
			const auto first = AddClient(registry, "actions.first", "First", state);
			const auto second = AddClient(registry, "actions.second", "Second", state);
			auto action = Action(
				"copy-diagnostics", "Copy diagnostics", "clipboard-text", 0, state);
			DMUI_ActionHandle handle{};
			require(registry.RegisterAction(first, &action, &handle) == DMUI_RESULT_OK,
				"valid action was rejected");
			require(registry.RegisterAction(first, &action, &handle) ==
					DMUI_RESULT_DUPLICATE_ACTION_ID,
				"duplicate action ID in one client was accepted");
			require(registry.RegisterAction(second, &action, &handle) == DMUI_RESULT_OK,
				"same action ID in another client was rejected");
			require(registry.Freeze(), "action registry did not freeze");
			action.id = "late";
			require(registry.RegisterAction(first, &action, &handle) ==
					DMUI_RESULT_REGISTRATION_CLOSED,
				"action registration remained open after freeze");
		});

		runner.test("frame observers dispatch, disable on failure, and cannot register after freeze", [] {
			Registry registry;
			CallbackState state;
			const auto client = AddClient(registry, "observer.mod", "Observer", state);
			const auto healthy = FrameObserver(state);
			DMUI_FrameObserverHandle healthyHandle{};
			require(registry.RegisterFrameObserver(client, &healthy, &healthyHandle) ==
					DMUI_RESULT_OK &&
					healthyHandle != DMUI_INVALID_FRAME_OBSERVER_HANDLE &&
					registry.HasActiveFrameObservers(),
				"valid frame observer was rejected");
			require(registry.InvokeFrameObserver(healthyHandle) == DMUI_RESULT_OK && state.draws == 1,
				"valid frame observer was not dispatched");

			unsigned invocations{};
			const DMUI_FrameObserverDescriptor throwing{
				[](void* a_data) {
					++*static_cast<unsigned*>(a_data);
					throw 1;
				},
				&invocations
			};
			DMUI_FrameObserverHandle failedHandle{};
			require(registry.RegisterFrameObserver(client, &throwing, &failedHandle) ==
					DMUI_RESULT_OK,
				"throwing frame observer registration failed");
			require(registry.Freeze(), "frame observer registry did not freeze");
			DMUI_FrameObserverHandle lateHandle{};
			require(registry.RegisterFrameObserver(client, &healthy, &lateHandle) ==
					DMUI_RESULT_REGISTRATION_CLOSED,
				"frame observer registration remained open after freeze");
			require(registry.InvokeFrameObserver(failedHandle) == DMUI_RESULT_CALLBACK_FAILED,
				"throwing frame observer escaped its guard");
			require(registry.InvokeFrameObserver(failedHandle) == DMUI_RESULT_CALLBACK_FAILED &&
					invocations == 1 && registry.HasActiveFrameObservers(),
				"observer failure was retried or disabled an unrelated observer");
			registry.MarkFrameObserverFailed(healthyHandle);
			require(!registry.HasActiveFrameObservers(), "failed frame observers remained active");
		});

		runner.test("category IDs and page references are scoped to their client", [] {
			Registry registry;
			CallbackState state;
			const auto first = AddClient(registry, "first.categories", "First", state);
			const auto second = AddClient(registry, "second.categories", "Second", state);
			AddCategory(registry, first, "general", "General");
			AddCategory(registry, second, "general", "Other General");
			AddCategory(registry, second, "second-only", "Second Only");

			DMUI_CategoryDescriptor category{ "general", "Renamed", 99, 0 };
			require(registry.RegisterCategory(first, &category) == DMUI_RESULT_DUPLICATE_CATEGORY_ID,
				"duplicate category ID was merged or replaced");
			auto page = Page("cross", "Cross", "second-only", 0,
				DMUI_PAGE_KIND_SETTINGS, state);
			DMUI_PageHandle handle{};
			require(registry.RegisterPage(first, &page, &handle) == DMUI_RESULT_CATEGORY_NOT_FOUND,
				"another client's category reference was accepted");
			require(registry.Freeze(), "category registry did not freeze");
			category.id = "late";
			require(registry.RegisterCategory(first, &category) == DMUI_RESULT_REGISTRATION_CLOSED,
				"category registration remained open after freeze");
		});

		runner.test("registration owns descriptor strings and grows beyond the old capacity", [] {
			Registry registry;
			CallbackState state;
			char clientId[]{ "copy.mod" };
			char clientName[]{ "Copy" };
			char clientIcon[]{ "gauge" };
			auto descriptor = Client(clientId, clientName, state);
			descriptor.iconName = clientIcon;
			DMUI_ClientHandle client{};
			require(registry.RegisterClient(&descriptor, &client) == DMUI_RESULT_OK,
				"copy client failed");
			clientId[0] = clientName[0] = clientIcon[0] = 'x';

			char actionId[]{ "copy" };
			char actionLabel[]{ "Copy diagnostics" };
			char actionIcon[]{ "clipboard-text" };
			char actionTooltip[]{ "Copy a summary." };
			auto action = Action(actionId, actionLabel, actionIcon, 0, state);
			action.tooltip = actionTooltip;
			DMUI_ActionHandle actionHandle{};
			require(registry.RegisterAction(client, &action, &actionHandle) == DMUI_RESULT_OK,
				"copy action failed");
			actionId[0] = actionLabel[0] = actionIcon[0] = actionTooltip[0] = 'x';

			char categoryIcon[]{ "sun-horizon" };
			char pageIcon[]{ "sliders-horizontal" };
			AddCategory(registry, client, "general", "General", 0, categoryIcon);
			const auto page = AddPage(registry, client, "settings", "Settings", "general", 0,
				DMUI_PAGE_KIND_SETTINGS, state, pageIcon);
			categoryIcon[0] = pageIcon[0] = 'x';
			for (size_t index = 1; index < 32; ++index)
			{
				const auto id = "page-" + std::to_string(index);
				(void)AddPage(registry, client, id.c_str(), id.c_str(), "general",
					static_cast<int32_t>(index), DMUI_PAGE_KIND_SETTINGS, state);
			}

			char sourceLabel[]{ "MCM" };
			auto bridged = Client("bridged.mod", "Bridged", state);
			bridged.origin = DMUI_CLIENT_ORIGIN_BRIDGED;
			bridged.bridgeSourceLabel = sourceLabel;
			DMUI_ClientHandle bridgedHandle{};
			require(registry.RegisterClient(&bridged, &bridgedHandle) == DMUI_RESULT_OK,
				"a bridged client was rejected");
			sourceLabel[0] = 'x';

			require(registry.Freeze(), "registry did not freeze");
			require(registry.PageCount() == 32, "dynamic registry retained a fixed capacity");
			require(registry.OrderedPages().front().clientId == "copy.mod" &&
					registry.OrderedPages().front().clientDisplayName == "Copy",
				"client strings were not copied");
			const auto& clients = registry.RegisteredClients();
			const auto bridge = std::ranges::find(clients, "bridged.mod", &RegisteredClient::id);
			require(bridge != clients.end() && bridge->origin == DMUI_CLIENT_ORIGIN_BRIDGED &&
					bridge->bridgeSourceLabel == "MCM",
				"the bridge source label was not copied");
			const auto& navigation = registry.Navigation().clients;
			const auto mod = std::ranges::find(navigation, "copy.mod", &NavigationClient::id);
			require(mod != navigation.end() && mod->iconName == "gauge",
				"the client icon name was not copied");
			const auto category = std::ranges::find(mod->categories, "general", &NavigationCategory::id);
			const auto* navPage = registry.Navigation().FindPage(page);
			require(category != mod->categories.end() && category->iconName == "sun-horizon" &&
					navPage && navPage->iconName == "sliders-horizontal",
				"navigation lost copied category or page icon metadata");
			const auto& actions = registry.OrderedActions();
			const auto copied = std::ranges::find(actions, "copy", &RegisteredAction::id);
			require(copied != actions.end() && copied->displayLabel == "Copy diagnostics" &&
					copied->iconName == "clipboard-text" && copied->tooltip == "Copy a summary.",
				"action descriptor strings were not copied");
		});
	}
}
