#include <Windows.h>

#include "../Harness.h"
#include <Platform/input/BindingCapture.h>
#include <Platform/input/EngineKeys.h>
#include <DearModdingUI/host/HeldInput.h>
#include <DearModdingUI/host/MenuToggleChord.h>
#include <Support/KeyCatalog.h>

#include <array>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using namespace DearModdingUI::EngineKeys;

	void run_engine_key_checks(Runner& runner)
	{
		runner.test("binding capture ignores prompt clicks but accepts a new side button", [] {
			BindingKeys previous;
			previous.down.set(VK_LBUTTON);
			auto current = previous;
			require(!current.PressedSince(previous), "the held activation click became a binding");
			previous = {};
			current.down.set(VK_RBUTTON);
			require(!current.PressedSince(previous), "a click in the prompt became a binding");
			previous = current;
			current.down.set(VK_XBUTTON2);
			const auto mouse = current.PressedSince(previous);
			require(mouse && mouse->code == KeyCatalog::kMouseButtonOffset + 4, "wrong mouse binding");
		});

		runner.test("engine key mapping preserves dedicated End, keypad and ambiguous keys", [] {
			const auto end = ToHotkeyCode(VK_END);
			const auto numpad = ToHotkeyCode(VK_NUMPAD1);
			require(end.count == 1 && end.values[0] == 0xCF &&
					numpad.count == 1 && numpad.values[0] == 0x4F,
				"dedicated End and numpad End did not retain distinct bindings");
			const auto pause = ToHotkeyCode(VK_PAUSE);
			const auto numlock = ToHotkeyCode(VK_NUMLOCK);
			require(pause.count == 1 && pause.values[0] == 0xC5 &&
					numlock.count == 1 && numlock.values[0] == 0x45,
				"Pause and Num Lock did not retain distinct bindings");
			const auto enter = ToHotkeyCode(VK_RETURN);
			require(enter.count == 2 &&
					((enter.values[0] == 0x1C && enter.values[1] == 0x9C) ||
						(enter.values[0] == 0x9C && enter.values[1] == 0x1C)),
				"engine Enter lost a candidate");
		});

		runner.test("modifier batches retain either held Ctrl until reset", [] {
			const std::array batch{
				KeyEdge{ VK_END, Edge::kPress },
				KeyEdge{ VK_LCONTROL, Edge::kPress } };
			ModifierShadow shadow;
			shadow.FoldBatch(batch);
			require(shadow.Mask() == kHotkeyModifierControl, "folding lost the Ctrl press");
			shadow.Apply(VK_RCONTROL, Edge::kPress);
			shadow.Apply(VK_LCONTROL, Edge::kRelease);
			require(shadow.Mask() == kHotkeyModifierControl, "releasing one Ctrl dropped the other");
			shadow.Reset();
			require(shadow.Mask() == 0, "reset left a modifier down");
		});

		runner.test("releasing held input clears toggle ownership for the next press", [] {
			const auto end = ToHotkeyCode(VK_END).values[0];
			Hotkeys::SetReservedChord(kMenuDefaultToggleChord);
			Hotkeys::ReleaseActiveKeys();
			require(Hotkeys::HandleKey(end, 0, true, false) == HotkeyMessageResult::kMenuToggle &&
					Hotkeys::IsToggleChordHeld(),
				"the toggle key did not open its chord");
			(void)DearModdingUI::ReleaseHeldInput();
			require(!Hotkeys::IsToggleChordHeld(), "the reset kept game input blocked");
			require(Hotkeys::HandleKey(end, 0, true, false) == HotkeyMessageResult::kMenuToggle,
				"a stale hold swallowed the next toggle press");
			(void)DearModdingUI::ReleaseHeldInput();
		});
	}
}
