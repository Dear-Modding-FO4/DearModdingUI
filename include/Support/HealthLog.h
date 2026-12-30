#pragma once

#include <Support/SubsystemHealth.h>

#include <REX/REX.h>

namespace DearModdingUI
{
	// Writes the state changes of the host's own subsystems to the log.
	class HealthLog final : public HealthReporter
	{
	public:
		void Report(
			HealthEvent a_event,
			const HealthSnapshot& a_snapshot) noexcept override
		{
			using namespace std::literals;
			const auto* name = a_snapshot.name.english;
			const auto state = a_event == HealthEvent::kRecovery ?
				"Recovered"sv : HealthStateLabel(a_snapshot.state);
			const auto reason = a_snapshot.reason.English();
			if (a_snapshot.state == HealthState::kFailed)
				REX::ERROR("[{}] {} {}: {}"sv, a_snapshot.identity, name, state, reason);
			else if (a_snapshot.state == HealthState::kDegraded)
				REX::WARN("[{}] {} {}: {}"sv, a_snapshot.identity, name, state, reason);
			else
				REX::INFO("[{}] {} {}: {}"sv, a_snapshot.identity, name, state, reason);
		}
	};

	[[nodiscard]] inline HealthReporter& HostHealthLog()
	{
		static HealthLog log;
		return log;
	}
}
