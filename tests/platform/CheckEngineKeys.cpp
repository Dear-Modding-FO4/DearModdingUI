#include <Windows.h>

#include "../Harness.h"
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
			for (const auto key : { VK_END, VK_NUMPAD1, VK_NUMPAD5, VK_NUMLOCK, VK_RCONTROL })
			{
				const auto codes = ToHotkeyCode(key);
				require(codes.count == 1 && ToEngineCode(codes.values[0]) == static_cast<uint32_t>(key),
					"a captured key did not convert back to its engine code");
			}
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
			Actions::SetReservedChord(kMenuDefaultToggleChord);
			Actions::ReleaseActiveKeys();
			require(Actions::HandleKey(end, 0, true, false) == HotkeyMessageResult::kMenuToggle &&
					Actions::IsToggleChordHeld(),
				"the toggle key did not open its chord");
			(void)DearModdingUI::ReleaseHeldInput();
			require(!Actions::IsToggleChordHeld(), "the reset kept game input blocked");
			require(Actions::HandleKey(end, 0, true, false) == HotkeyMessageResult::kMenuToggle,
				"a stale hold swallowed the next toggle press");
			(void)DearModdingUI::ReleaseHeldInput();
		});
	}
}
