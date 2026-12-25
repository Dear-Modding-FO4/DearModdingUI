#include "../Harness.h"
#include "../support/ImGuiTestContext.h"
#include <Support/KeyCatalog.h>
#include <Platform/input/GameInput.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/host/MenuToggleChord.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <imgui/imgui_internal.h>

#include <array>

namespace vmm_tests
{
	using namespace DearModdingUI::KeyCatalog;

	namespace
	{
		void RequireHeldOpeningChordIsSuppressed()
		{
			using namespace DearModdingUI;
			using namespace ControllerNavigation;
			support::ImGuiTestContext imgui{ { .disableInputTrickle = true } };
			Reset();
			ResetMenuEscapeRequest();
			Hotkeys::ReleaseActiveKeys();
			Hotkeys::SetReservedChord(kMenuDefaultGamepadToggleChord, HotkeySlot::kGamepad);
			auto& io = ImGui::GetIO();
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
			io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
			bool visible = false;
			const auto route = [&](uint32_t a_code, bool a_pressed, bool a_repeat = false) {
				const auto result = RouteButton(a_code, a_pressed, a_repeat, a_pressed ? 1.0f : 0.0f,
					{ visible ? HostInputMode::kShell : HostInputMode::kGameplay, false, !visible });
				if (result == HotkeyMessageResult::kMenuToggle)
					visible = !visible;
				return result;
			};
			constexpr std::array chord{ kPadB, kPadStart, kPadLB, kPadRB, kPadBack };
			for (const auto code : chord)
				(void)route(code, true);
			require(visible && IsNavigating(), "opening chord did not toggle into navigation");
			for (int frame = 0; frame < 3; ++frame)
			{
				for (const auto code : chord)
					(void)route(code, true, true);
				if (PrepareFrame(visible ? HostInputMode::kShell : HostInputMode::kGameplay))
					visible = !visible;
				imgui.BeginWindow("routing-sidebar");
				require(visible && !ConsumeMenuEscapeTarget(MenuEscapeTarget::kHost),
					"held opening chord dismissed the menu");
				for (const auto key : kButtonKeys)
					require(!ImGui::GetKeyData(key)->Down, "suppressed button reached ImGui as down");
				imgui.EndWindow();
			}
			for (const auto code : chord)
				(void)route(code, false);
			Reset();
			Hotkeys::ReleaseActiveKeys();
			ResetMenuEscapeRequest();
		}
	}

	void run_gamepad_input_checks(Runner& runner)
	{
		runner.test("toggle chord holds suppression until release without leaking into the shell", [] {
			using namespace DearModdingUI;
			using namespace DearModdingUI::GameInput;
			HotkeyRegistry registry;
			registry.SetReservedChord(kMenuDefaultGamepadToggleChord, HotkeySlot::kGamepad);
			const auto decide = [&] {
				return SuppressesGameInput(false, registry.IsToggleChordHeld());
			};
			(void)registry.HandleKey(kPadLB, 0, true, false);
			(void)registry.HandleKey(kPadRB, 0, true, false);
			require(registry.HandleKey(kPadBack, 0, true, false) == HotkeyMessageResult::kMenuToggle &&
					registry.IsToggleChordHeld() && decide(),
				"closing chord leaked into gameplay");
			(void)registry.HandleKey(kPadBack, 0, false, false);
			(void)registry.HandleKey(kPadLB, 0, true, true);
			(void)registry.HandleKey(kPadRB, 0, false, false);
			require(registry.IsToggleChordHeld() && decide(),
				"trigger release allowed a remaining shoulder hold into gameplay");
			(void)registry.HandleKey(kPadLB, 0, false, false);
			require(!registry.IsToggleChordHeld() && !decide(),
				"final release kept gameplay blocked");
			RequireHeldOpeningChordIsSuppressed();
		});
	}
}
