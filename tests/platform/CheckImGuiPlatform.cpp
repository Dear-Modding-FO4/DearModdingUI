#include "../Harness.h"
#include <Platform/rendering/ImGuiPlatformTargets.h>

namespace vmm_tests
{
	void run_gamepad_input_checks(Runner& runner);

	void run_imgui_platform_checks(Runner& runner)
	{
		using namespace DearModdingUI::PlatformImGui;
		run_gamepad_input_checks(runner);
		runner.test("Escape capture survives host close without claiming a fresh press", [] {
			require(
				DecideEscapeEdge(true, false, true, false) == EscapeDecision::kCapture,
				"a fresh visible-host Escape was not captured");
			require(
				DecideEscapeEdge(true, true, false, true) == EscapeDecision::kConsume,
				"a held captured Escape leaked after the host closed");
			require(
				DecideEscapeEdge(false, false, false, true) == EscapeDecision::kConsumeAndRelease,
				"the captured Escape release leaked after host close");
			require(
				DecideEscapeEdge(true, false, false, true) == EscapeDecision::kReleaseAndForward,
				"a new closed-host Escape inherited stale ownership");
		});
	}
}
