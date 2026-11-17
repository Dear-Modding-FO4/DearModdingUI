#include "Scenarios.h"

#include <Support/SubsystemHealth.h>

#include <memory>
#include <string>
#include <vector>

namespace DearModdingUIPreview
{
	using namespace DearModdingUI;

	namespace
	{
		class SilentReporter final : public HealthReporter
		{
		public:
			void Report(HealthEvent, const HealthSnapshot&) noexcept override {}
		};
	}

	void Scenarios::RegisterSyntheticHealth()
	{
		static SilentReporter reporter;
		static std::vector<std::unique_ptr<SubsystemHealth>> entries;
		const auto add = [](std::string_view a_identity, HealthState a_state, std::string a_reason) {
			auto& health = entries.emplace_back(std::make_unique<SubsystemHealth>(
				a_identity, reporter, HostSubsystemHealthRegistry()));
			health->Observe(a_state, Support::Message::Text(std::move(a_reason)));
		};
		add("preview.synthetic.configuration", HealthState::kReady,
			"Synthetic: using defaults; configuration file is absent.");
		add("preview.synthetic.typography", HealthState::kDegraded,
			"Synthetic: requested family is unavailable; using Jost with text-only labels.");
		add("preview.synthetic.input", HealthState::kFailed,
			"Synthetic: PlayerCamera receiver patch failed; check for an incompatible input hook.");
	}
}
