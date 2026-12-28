#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/MenuToggleChord.h>
#include <Support/SizedStruct.h>
#include "../Harness.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace vmm_tests
{
	namespace
	{
		using namespace DearModdingUI;
		namespace Support = DearModdingUI::Support;

		struct CallbackState
		{
			uint32_t pressed{ 0 };
			uint32_t released{ 0 };
			std::array<bool, kHotkeyEventQueueCapacity> edges{};
			size_t edgeCount{ 0 };
		};

		DMUI_Result DMUI_CALL HotkeyCallback(
			const DMUI_ActionEvent* a_event,
			void* a_userData) noexcept
		{
			auto& state = *static_cast<CallbackState*>(a_userData);
			const auto pressed = a_event->kind == DMUI_ACTION_EVENT_PRESSED;
			if (pressed)
				++state.pressed;
			else
				++state.released;
			state.edges[state.edgeCount++] = pressed;
			return DMUI_RESULT_OK;
		}

		struct CallbackGate
		{
			std::mutex mutex;
			std::condition_variable condition;
			bool entered{};
			bool released{};
			bool finished{};
		};

		DMUI_Result DMUI_CALL BlockingCallback(
			const DMUI_ActionEvent*,
			void* a_userData) noexcept
		{
			auto& gate = *static_cast<CallbackGate*>(a_userData);
			std::unique_lock lock{ gate.mutex };
			gate.entered = true;
			gate.condition.notify_all();
			gate.condition.wait(lock, [&] { return gate.released; });
			gate.finished = true;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_ActionDescriptor Descriptor(
			const char* a_id,
			const char* a_chord,
			CallbackState& a_state) noexcept
		{
			auto descriptor = Support::MakeSized<DMUI_ActionDescriptor>();
			descriptor.flags = DMUI_ACTION_BINDABLE;
			descriptor.id = a_id;
			descriptor.displayName = a_id;
			descriptor.suggestedChord = a_chord;
			descriptor.callback = &HotkeyCallback;
			descriptor.userData = &a_state;
			return descriptor;
		}

		[[nodiscard]] DMUI_ActionHandle Register(
			ActionRegistry& a_registry,
			DMUI_ClientHandle a_client,
			const char* a_id,
			const char* a_chord,
			CallbackState& a_state)
		{
			auto descriptor = Descriptor(a_id, a_chord, a_state);
			DMUI_ActionHandle handle{};
			require(a_registry.Register(a_client, descriptor, handle) == DMUI_RESULT_OK,
				"hotkey registration failed");
			return handle;
		}

		[[nodiscard]] DMUI_ActionBindingInfo Query(
			const ActionRegistry& a_registry,
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action)
		{
			auto binding = Support::MakeSized<DMUI_ActionBindingInfo>();
			require(a_registry.Query(a_client, a_action, binding) == DMUI_RESULT_OK,
				"hotkey query failed");
			return binding;
		}
	}

	void run_hotkey_checks(Runner& runner)
	{
		runner.test("gamepad capture ignores the activation button already held", [] {
			ActionRegistry registry;
			registry.SetContext({ HostInputMode::kShell });
			(void)registry.HandleKey(KeyCatalog::kPadA, 0, true, false);
			registry.BeginCapture(HotkeySlot::kGamepad);
			(void)registry.HandleKey(KeyCatalog::kPadA, 0, true, true);
			(void)registry.HandleKey(KeyCatalog::kPadA, 0, false, false);
			require(registry.IsCapturing() && !registry.TakeCapture(),
				"the A that opened capture was bound on release");
			(void)registry.HandleKey(KeyCatalog::kPadY, 0, true, false);
			(void)registry.HandleKey(KeyCatalog::kPadY, 0, false, false);
			const auto captured = registry.TakeCapture();
			require(captured && SerializeHotkeyChord(*captured) == "PadY",
				"fresh gamepad press failed after pre-held A was released");
		});

		runner.test("saved menu toggles accept Page Up and Page Down aliases", [] {
			const auto pageDown = ParseMenuToggleChord("Pgdn");
			const auto pageUp = ParseMenuToggleChord("PgUp");
			require(
				pageDown.recognized && pageDown.chord == HotkeyChord{ 0xD1, 0 } &&
					SerializeHotkeyChord(pageDown.chord) == "PageDown" &&
					ParseMenuToggleChord("PageDown").chord == pageDown.chord &&
					pageUp.recognized && pageUp.chord == HotkeyChord{ 0xC9, 0 } &&
					ParseMenuToggleChord("PageUp").chord == pageUp.chord,
				"Page Up/Down names or aliases were not accepted");
		});

		runner.test("key capture owns edges before actions and cancels cleanly", [] {
			ActionRegistry registry;
			CallbackState state;
			(void)Register(registry, 1, "Example.Capture", "Ctrl+F5", state);
			registry.SetContext({ HostInputMode::kShell });
			registry.BeginCapture();
			require(registry.HandleKey(0x3F, kHotkeyModifierControl, true, false) ==
					HotkeyMessageResult::kConsumed && registry.IsCapturing() &&
					!registry.TakeCapture(),
				"capture did not consume the fresh press");
			require(registry.HandleKey(0x3F, 0, true, true) ==
					HotkeyMessageResult::kConsumed &&
					registry.HandleKey(0x3F, 0, false, false) ==
						HotkeyMessageResult::kConsumed,
				"capture did not retain the repeat and release");
			const auto captured = registry.TakeCapture();
			require(captured && *captured == HotkeyChord{ 0x3F, kHotkeyModifierControl } &&
					!registry.TakeCapture() && !registry.IsCapturing(),
				"capture lost modifiers or was delivered twice");
			registry.DispatchQueued();
			require(state.edgeCount == 0, "capture also fired the bound action");
			registry.BeginCapture();
			require(registry.CancelCapture() && !registry.CancelCapture() &&
					!registry.TakeCapture(),
				"cancel did not clear capture exactly once");
			registry.BeginCapture();
			registry.SetContext({});
			require(registry.HandleKey(0x3E, 0, true, false) ==
					HotkeyMessageResult::kPassThrough &&
					!registry.IsCapturing() && !registry.TakeCapture(),
				"hidden host captured a key");
		});

		runner.test("hotkey registration rejects malformed and cross-client duplicate IDs", [] {
			ActionRegistry registry;
			CallbackState state;
			auto malformed = Descriptor("ToggleOverlay", "F11", state);
			DMUI_ActionHandle handle{};
			require(registry.Register(1, malformed, handle) ==
					DMUI_RESULT_MALFORMED_ACTION_ID,
				"registration did not report a malformed id");
			auto valid = Descriptor("Example.Toggle", "F10", state);
			require(registry.Register(1, valid, handle) == DMUI_RESULT_OK,
				"valid hotkey registration failed");
			auto duplicate = Descriptor("Example.Toggle", "F11", state);
			require(registry.Register(2, duplicate, handle) ==
					DMUI_RESULT_DUPLICATE_ACTION_ID,
				"a cross-client duplicate was accepted");
		});

		runner.test("hotkey parser preserves unbinds and chord identity within ABI limits", [] {
			const auto unbound = ParseHotkeyChord("none");
			require(unbound.recognized && unbound.chord.IsNone() &&
					SerializeHotkeyChord(unbound.chord) == "none",
				"an explicit unbind did not round trip");
			const auto combo = ParseHotkeyChord("PadRB+PadLB+PadBack");
			const auto reordered = ParseHotkeyChord("PadLB+PadBack+PadRB");
			require(combo.recognized && reordered.recognized && combo.chord == reordered.chord,
				"reordering a gamepad chord changed its identity");
			for (const auto invalid : { "Meta+F11", "A+PadA", "Ctrl+Alt+Shift+PgDn+PgUp+End" })
				require(!ParseHotkeyChord(invalid).recognized,
					std::string{ invalid } + " was accepted");
			const auto capacity = ParseHotkeyChord("Ctrl+Alt+Shift+NumpadDecimal+F1");
			require(capacity.recognized && SerializeHotkeyChord(capacity.chord).size() == 31,
				"largest ABI-compatible chord was rejected");
		});

		runner.test("dual slots match held combinations and release the triggering key", [] {
			ActionRegistry registry;
			CallbackState state;
			(void)Register(registry, 1, "Example.Combo", "Ctrl+Mouse3", state);
			require(registry.SetOverride("Example.Combo", "PadLB+PadRB+PadBack", HotkeySlot::kGamepad) ==
					DMUI_RESULT_OK,
				"gamepad override was not accepted");
			for (const auto keys : {
					 std::array{ KeyCatalog::kPadBack, KeyCatalog::kPadLB, KeyCatalog::kPadRB },
					 std::array{ KeyCatalog::kPadRB, KeyCatalog::kPadLB, KeyCatalog::kPadBack } })
			{
				require(registry.HandleKey(keys[0], 0, true, false) == HotkeyMessageResult::kPassThrough &&
						registry.HandleKey(keys[1], 0, true, false) == HotkeyMessageResult::kPassThrough,
					"subset fired a three-button chord");
				require(registry.HandleKey(keys[2], 0, true, false) == HotkeyMessageResult::kConsumed &&
						registry.HandleKey(keys[2], 0, true, true) == HotkeyMessageResult::kConsumed,
					"last press did not activate or retain repeats");
				registry.DispatchQueued();
				require(state.pressed == state.released + 1, "press did not reach the action");
				(void)registry.HandleKey(keys[0], 0, false, false);
				require(registry.HandleKey(keys[0], 0, true, false) == HotkeyMessageResult::kPassThrough,
					"repressing a non-trigger key duplicated the active slot");
				(void)registry.HandleKey(keys[0], 0, false, false);
				registry.DispatchQueued();
				require(state.pressed == state.released + 1, "non-trigger release ended activation");
				require(registry.HandleKey(keys[2], 0, false, false) == HotkeyMessageResult::kConsumed,
					"trigger release was not owned");
				(void)registry.HandleKey(keys[1], 0, false, false);
				registry.DispatchQueued();
				require(state.pressed == state.released, "trigger release was not dispatched");
			}
			require(registry.HandleKey(KeyCatalog::kMouseButtonOffset + 2, kHotkeyModifierControl, true, false) ==
					HotkeyMessageResult::kConsumed,
				"keyboard/mouse slot stopped working after assigning gamepad");
			(void)registry.HandleKey(KeyCatalog::kPadBack, 0, true, false);
			(void)registry.HandleKey(KeyCatalog::kPadLB, 0, true, false);
			require(registry.HandleKey(KeyCatalog::kPadRB, kHotkeyModifierControl, true, false) ==
					HotkeyMessageResult::kConsumed,
				"keyboard activation or modifiers blocked the gamepad slot");
			registry.DispatchQueued();
			require(state.pressed == 4 && state.released == 2,
				"slots could not activate independently");
			(void)registry.HandleKey(KeyCatalog::kMouseButtonOffset + 2, 0, false, false);
			registry.ReleaseActiveKeys();
			registry.DispatchQueued();
			require(state.pressed == 4 && state.released == 4,
				"dual-slot reconciliation lost an owned release");
		});

		runner.test("An earlier action id cannot displace another user hotkey",
			[]
			{
				ActionRegistry registry;
				CallbackState state;
				const auto earlier = Register(registry, 1, "A.Toggle", "F5", state);
				const auto later = Register(registry, 2, "Z.Toggle", "F6", state);
				require(registry.SetOverride("Z.Toggle", "Ctrl+F9") == DMUI_RESULT_OK &&
							registry.SetOverride("A.Toggle", "Ctrl+F9") ==
								DMUI_RESULT_DUPLICATE_ACTION_ID,
					"duplicate edit displaced the later action");
				require(Query(registry, 2, later).state == DMUI_ACTION_BINDING_BOUND &&
							Query(registry, 1, earlier).state == DMUI_ACTION_BINDING_BOUND &&
							std::string{ Query(registry, 2, later).chord } == "Ctrl+F9" &&
							std::string{ Query(registry, 1, earlier).chord } == "F5" &&
							!registry.Overrides().contains("A.Toggle"),
					"rejected edit changed the registry");
			});

		runner.test("reserved menu toggles reject client conflicts and own their edges", [] {
			ActionRegistry registry;
			CallbackState state;
			registry.SetReservedChord(ParseHotkeyChord("Ctrl+F5").chord);
			registry.SetReservedChord(ParseHotkeyChord("PadLB+PadRB+PadBack").chord, HotkeySlot::kGamepad);
			const auto action = Register(registry, 1, "Example.First", "Ctrl+F5", state);
			(void)Register(registry, 2, "Example.Second", "F6", state);
			require(registry.SetOverride("Example.Second", "Ctrl+F5") ==
						DMUI_RESULT_DUPLICATE_ACTION_ID,
				"a conflicting edit bypassed the toggle chord reservation");
			require(Query(registry, 1, action).state == DMUI_ACTION_BINDING_UNBOUND_DEFAULT_CONFLICT &&
					registry.SetOverride("Example.First", "PadBack+PadRB+PadLB", HotkeySlot::kGamepad) ==
						DMUI_RESULT_DUPLICATE_ACTION_ID,
				"reserved toggle did not block a same-slot client");
			require(registry.HandleKey(0x3F, 0, true, false) == HotkeyMessageResult::kPassThrough,
				"toggle ignored exact modifiers");
			(void)registry.HandleKey(0x3F, 0, false, false);
			require(registry.HandleKey(0x3F, kHotkeyModifierControl, true, false) ==
					HotkeyMessageResult::kMenuToggle &&
					registry.HandleKey(0x3F, 0, false, false) == HotkeyMessageResult::kConsumed,
				"keyboard toggle did not own the press and release");
			(void)registry.HandleKey(KeyCatalog::kPadLB, 0, true, false);
			(void)registry.HandleKey(KeyCatalog::kPadRB, 0, true, false);
			require(registry.HandleKey(KeyCatalog::kPadBack, 0, true, false) == HotkeyMessageResult::kMenuToggle &&
					registry.HandleKey(KeyCatalog::kPadBack, 0, false, false) == HotkeyMessageResult::kConsumed,
				"gamepad toggle did not own the press and release");
			registry.DispatchQueued();
			require(state.edgeCount == 0, "reserved toggle called a client");
			registry.SetReservedChord({ 0x3F, 0 });
			require(Query(registry, 1, action).state == DMUI_ACTION_BINDING_BOUND,
				"changing the toggle chord did not recompute exact conflicts");
		});

		runner.test("capture accumulates only the selected slot and consumes remaining releases", [] {
			ActionRegistry registry;
			registry.SetReservedChord(ParseHotkeyChord("PadLB+PadRB+PadBack").chord, HotkeySlot::kGamepad);
			registry.SetContext({ HostInputMode::kShell });
			registry.BeginCapture(HotkeySlot::kGamepad);
			for (const auto code : { KeyCatalog::kPadRB, KeyCatalog::kPadBack, KeyCatalog::kPadLB })
				require(registry.HandleKey(code, 7, true, false) == HotkeyMessageResult::kConsumed &&
						registry.IsCapturing() && !registry.TakeCapture(),
					"gamepad capture completed before release");
			require(registry.HandleKey(KeyCatalog::kPadBack, 0, false, false) == HotkeyMessageResult::kConsumed &&
					registry.TakeCapture() == ParseHotkeyChord("PadLB+PadRB+PadBack").chord &&
					!registry.IsCapturing(),
				"first release lost the held set or retained keyboard modifiers");
			for (const auto code : { KeyCatalog::kPadLB, KeyCatalog::kPadRB })
				require(registry.HandleKey(code, 0, false, false) == HotkeyMessageResult::kConsumed,
					"remaining capture release escaped");
			registry.BeginCapture();
			require(registry.HandleKey(KeyCatalog::kPadA, 0, true, false) == HotkeyMessageResult::kPassThrough &&
					registry.IsCapturing(),
				"keyboard capture accepted gamepad input");
			for (const auto code : { 0x1Eu, 0x30u, 0x2Eu, 0x20u })
				(void)registry.HandleKey(code, 0, true, false);
			(void)registry.HandleKey(0x1E, 0, false, false);
			require(!registry.IsCapturing() && !registry.TakeCapture(),
				"over-capacity capture silently bound a subset");
			registry.ReleaseActiveKeys();
			registry.SetContext({ HostInputMode::kShell });
			registry.BeginCapture();
			for (const auto code : { 0xD1u, 0xC9u, 0xCFu })
				(void)registry.HandleKey(code, 7, true, false);
			(void)registry.HandleKey(0xCF, 0, false, false);
			require(!registry.TakeCapture() && !registry.IsCapturing(),
				"captured canonical chord exceeded the ABI buffer");
		});

		runner.test("hotkey contexts are checked before consuming presses", [] {
			ActionRegistry registry;
			CallbackState state;
			auto descriptor = Descriptor("Example.Context", "Ctrl+P", state);
			descriptor.contextPolicy =
				DMUI_ACTION_CONTEXT_GAMEPLAY_UNOBSTRUCTED;
			DMUI_ActionHandle action{};
			require(registry.Register(1, descriptor, action) == DMUI_RESULT_OK,
				"contextual hotkey registration failed");
			registry.SetContext({});
			require(registry.HandleKey(0x19, kHotkeyModifierControl, true, false) ==
					HotkeyMessageResult::kPassThrough,
				"unsafe gameplay context consumed a press");
			registry.SetContext({ HostInputMode::kGameplay, false, true });
			(void)registry.HandleKey(0x19, 0, false, false);
			require(registry.HandleKey(0x19, kHotkeyModifierControl, true, false) ==
					HotkeyMessageResult::kConsumed,
				"safe gameplay context did not consume a press");
			registry.SetContext({ HostInputMode::kShell });
			require(registry.HandleKey(0x19, 0, false, false) ==
					HotkeyMessageResult::kConsumed,
				"an owned release was lost after the context changed");
			registry.DispatchQueued();
			require(state.pressed == 1 && state.released == 1,
				"context transition broke the owned edge pair");
		});

		runner.test("disabled hotkeys yield but retain owned releases", [] {
			ActionRegistry registry;
			CallbackState state;
			const auto action = Register(
				registry, 1, "Example.Enabled", "G", state);
			require(registry.HandleKey(0x22, 0, true, false) ==
					HotkeyMessageResult::kConsumed,
				"enabled alphanumeric action did not consume");
			require(registry.SetEnabled(1, action, false) == DMUI_RESULT_OK,
				"hotkey disable failed");
			require(registry.HandleKey(0x22, 0, false, false) ==
					HotkeyMessageResult::kConsumed,
				"disable lost the owned release");
			require(registry.HandleKey(0x22, 0, true, false) ==
					HotkeyMessageResult::kPassThrough,
				"disabled action consumed a new press");
			registry.DispatchQueued();
			require(state.pressed == 1 && state.released == 1,
				"disable changed an already-owned pair");
		});

		runner.test("input reconciliation synthesizes one ordered release per owned press", [] {
			ActionRegistry registry;
			CallbackState state;
			(void)Register(registry, 1, "Example.Focus", "H", state);
			require(registry.HandleKey(0x23, 0, true, false) ==
					HotkeyMessageResult::kConsumed,
				"focus test press was not consumed");
			registry.ReleaseActiveKeys();
			require(registry.HandleKey(0x23, 0, false, false) ==
					HotkeyMessageResult::kPassThrough,
				"physical release after reconciliation was swallowed");
			registry.DispatchQueued();
			require(state.edgeCount == 2 &&
					state.edges[0] &&
					!state.edges[1],
				"focus reconciliation did not preserve edge order");
		});

		runner.test("default conflicts reassign when the winning action unregisters", [] {
			ActionRegistry registry;
			CallbackState state;
			const auto later = Register(registry, 1, "Zulu.Toggle", "F10", state);
			const auto earlier = Register(registry, 2, "Alpha.Toggle", "F10", state);
			require(Query(registry, 2, earlier).state == DMUI_ACTION_BINDING_BOUND,
				"stable id ordering did not select the winner");
			require(Query(registry, 1, later).state ==
					DMUI_ACTION_BINDING_UNBOUND_DEFAULT_CONFLICT,
				"the taken default was not distinguished");
			require(registry.Unregister(2, earlier) == DMUI_RESULT_OK,
				"winning hotkey unregister failed");
			require(Query(registry, 1, later).state == DMUI_ACTION_BINDING_BOUND,
				"the freed chord was not reassigned");
		});

		runner.test("exportable shortcut overrides survive unregister and re-registration", [] {
			ActionRegistry registry;
			registry.InitializeOverrides({
				{ "RemovedMod.Toggle", "Shift+F11" }
			});
			registry.InitializeOverrides({
				{ "Example.Toggle", "PadB" }
			}, HotkeySlot::kGamepad);
			CallbackState state;
			auto action = Register(registry, 1, "Example.Toggle", "F10", state);
			require(registry.SetOverride("Example.Toggle", "Ctrl+F11") ==
					DMUI_RESULT_OK,
				"override setup failed");
			require(registry.Unregister(1, action) == DMUI_RESULT_OK,
				"hotkey unregister failed");
			const auto keyboard = registry.Overrides();
			const auto gamepad = registry.Overrides(HotkeySlot::kGamepad);
			require(keyboard.contains("RemovedMod.Toggle") && keyboard.at("RemovedMod.Toggle") == "Shift+F11" &&
					keyboard.contains("Example.Toggle") && keyboard.at("Example.Toggle") == "Ctrl+F11" &&
					gamepad.contains("Example.Toggle") && gamepad.at("Example.Toggle") == "PadB",
				"orphaned overrides were not retained for persistence");
			const auto stale = action;
			action = Register(registry, 1, "Example.Toggle", "F10", state);
			require(registry.HandleKey(KeyCatalog::kPadB, 0, true, false) == HotkeyMessageResult::kConsumed,
				"re-registration lost the gamepad override");
			(void)registry.HandleKey(KeyCatalog::kPadB, 0, false, false);
			const auto binding = Query(registry, 1, action);
			require(action > stale &&
					binding.state == DMUI_ACTION_BINDING_BOUND &&
					std::string{ binding.chord } == "Ctrl+F11",
				"re-registration reused a handle or lost its persisted override");
		});

		runner.test("hotkey callbacks defer both edges to dispatch", [] {
			ActionRegistry registry;
			CallbackState state;
			(void)Register(registry, 1, "Example.Toggle", "Shift+F11", state);
			require(registry.HandleKey(0x57, kHotkeyModifierShift, true, false) ==
					HotkeyMessageResult::kConsumed,
				"the bound press was not consumed");
			require(registry.HandleKey(0x57, kHotkeyModifierShift, true, true) ==
					HotkeyMessageResult::kConsumed,
				"the bound repeat was not consumed");
			require(registry.HandleKey(0x57, 0, false, false) ==
					HotkeyMessageResult::kConsumed,
				"the matching release was not consumed");
			require(state.pressed == 0 && state.released == 0,
				"a callback edge ran before render dispatch");
			registry.DispatchQueued();
			require(state.pressed == 1, "the press was not dispatched");
			require(state.released == 1, "the release was not dispatched");
			require(state.edgeCount == 2 && state.edges[0] && !state.edges[1],
				"same-frame edges were collapsed, repeated, or reordered");
		});

		runner.test("unregister refuses a foreign client and waits for a running callback", [] {
			ActionRegistry registry;
			CallbackState state;
			const auto action = Register(registry, 1, "Example.Toggle", "F10", state);
			require(registry.Unregister(2, action) == DMUI_RESULT_ACTION_NOT_FOUND,
				"another client unregistered the action");
			require(Query(registry, 1, action).state == DMUI_ACTION_BINDING_BOUND,
				"rejected unregister removed the action");

			CallbackGate gate;
			auto blocking = Descriptor("Example.Blocking", "G", state);
			blocking.callback = &BlockingCallback;
			blocking.userData = &gate;
			DMUI_ActionHandle blockingAction{};
			require(registry.Register(1, blocking, blockingAction) == DMUI_RESULT_OK,
				"blocking action registration failed");
			require(registry.HandleKey(0x22, 0, true, false) == HotkeyMessageResult::kConsumed,
				"the blocking action was not queued");
			std::thread dispatcher{ [&] { registry.DispatchQueued(); } };
			{
				std::unique_lock lock{ gate.mutex };
				gate.condition.wait(lock, [&] { return gate.entered; });
			}
			DMUI_Result result{ DMUI_RESULT_CALLBACK_FAILED };
			bool callbackFinished{};
			std::thread unregister{ [&] {
				result = registry.Unregister(1, blockingAction);
				const std::scoped_lock lock{ gate.mutex };
				callbackFinished = gate.finished;
			} };
			std::this_thread::sleep_for(std::chrono::milliseconds{ 100 });
			{
				const std::scoped_lock lock{ gate.mutex };
				gate.released = true;
			}
			gate.condition.notify_all();
			dispatcher.join();
			unregister.join();
			require(result == DMUI_RESULT_OK && callbackFinished,
				"unregister returned while its callback was still running");
		});

		runner.test("unregister invalidates queued hotkey events", [] {
			ActionRegistry registry;
			CallbackState state;
			const auto action = Register(registry, 1, "Example.Toggle", "F10", state);
			require(registry.HandleKey(0x44, 0, true, false) ==
					HotkeyMessageResult::kConsumed,
				"the bound press was not queued");
			require(registry.Unregister(1, action) == DMUI_RESULT_OK,
				"hotkey unregister failed");
			registry.DispatchQueued();
			require(state.edgeCount == 0, "a queued event survived unregister");
			require(registry.HandleKey(0x44, 0, false, false) ==
					HotkeyMessageResult::kConsumed,
				"the canceled pair release was not swallowed");
			registry.DispatchQueued();
			require(state.edgeCount == 0, "a dead action release was dispatched");
			auto stale = Support::MakeSized<DMUI_ActionBindingInfo>();
			require(registry.Query(1, action, stale) ==
					DMUI_RESULT_ACTION_NOT_FOUND,
				"a stale handle resolved after unregister");
			require(registry.HandleKey(0x44, 0, true, false) ==
					HotkeyMessageResult::kPassThrough,
				"an unregistered action consumed a new press");
		});

		runner.test("hotkey queue overflow drops only complete pairs", [] {
			ActionRegistry registry;
			CallbackState state;
			(void)Register(registry, 1, "Example.Toggle", "F10", state);
			for (size_t index = 0; index < kHotkeyEventQueueCapacity / 2; ++index)
			{
				require(registry.HandleKey(0x44, 0, true, false) ==
						HotkeyMessageResult::kConsumed,
					"an in-capacity press was dropped");
				require(registry.HandleKey(0x44, 0, false, false) ==
						HotkeyMessageResult::kConsumed,
					"an in-capacity release was dropped");
			}
			require(registry.HandleKey(0x44, 0, true, false) ==
					HotkeyMessageResult::kConsumedPairDropped,
				"overflow did not drop the new whole pair");
			require(registry.HandleKey(0x44, 0, false, false) ==
					HotkeyMessageResult::kConsumed,
				"the dropped pair release was not swallowed");
			registry.DispatchQueued();
			require(state.pressed == kHotkeyEventQueueCapacity / 2 &&
					state.released == kHotkeyEventQueueCapacity / 2,
				"overflow delivered half a pair");
			require(state.edgeCount == kHotkeyEventQueueCapacity,
				"the bounded queue exceeded its capacity");
		});
	}
}
