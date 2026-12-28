#include "../Harness.h"

#include <Support/SubsystemHealth.h>

#include <string>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;

	namespace
	{
		class RegistryHealthReporter final : public HealthReporter
		{
		public:
			void Report(HealthEvent, const HealthSnapshot&) noexcept override {}
		};
	}

	void run_subsystem_health_checks(Runner& runner)
	{
		runner.test("health registry snapshots outlive their sources and destroyed subsystems", [] {
			RegistryHealthReporter reporter;
			SubsystemHealthRegistry registry;
			std::vector<HealthSnapshot> snapshots;
			{
				std::string identity{ "dynamic.identity" };
				std::string reason{ "temporary reason" };
				SubsystemHealth health{ identity, reporter, registry };
				health.Observe(HealthState::kDegraded, Support::Message::Text(reason));
				snapshots = registry.Snapshots();
				identity.assign("changed");
				reason.assign("destroyed");
				health.Observe(HealthState::kReady, {});
			}
			require(registry.Snapshots().empty(),
				"a destroyed subsystem left a dangling registry entry");
			require(snapshots.size() == 1 && snapshots.front().identity == "dynamic.identity" &&
					snapshots.front().state == HealthState::kDegraded &&
					snapshots.front().reason.English() == "temporary reason",
				"retained snapshot changed with its strings or subsystem");
		});
	}
}
