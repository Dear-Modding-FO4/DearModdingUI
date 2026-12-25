#include "../Harness.h"

#include <DearModdingUI/host/Status.h>

namespace vmm_tests
{
	using namespace DearModdingUI;

	void run_status_checks(Runner& runner)
	{
		runner.test("stale dismissal leaves a replacement status intact", [] {
			const auto start = StatusClock::time_point{};
			StatusModel model;
			require(model.Set(StatusOwnerKind::kClient, "Client", DMUI_STATUS_SEVERITY_ERROR,
						"Persistent", start) == DMUI_RESULT_OK,
				"persistent status was rejected");
			const auto persistent = model.Snapshot(start);
			require(persistent && model.Dismiss(persistent->generation) && !model.Snapshot(start),
				"persistent status was not dismissed");

			require(model.Set(StatusOwnerKind::kClient, "Client", DMUI_STATUS_SEVERITY_WARNING,
						"Older", start) == DMUI_RESULT_OK,
				"older persistent status was rejected");
			const auto older = model.Snapshot(start);
			require(model.Set(StatusOwnerKind::kClient, "Client", DMUI_STATUS_SEVERITY_ERROR,
						"Replacement", start) == DMUI_RESULT_OK,
				"replacement status was rejected");
			require(older && !model.Dismiss(older->generation), "stale dismissal was accepted");
			const auto replacement = model.Snapshot(start);
			require(replacement && replacement->message == "Replacement",
				"replacement was lost after stale dismissal");
		});
	}
}
