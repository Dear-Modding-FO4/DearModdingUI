#include "../Harness.h"
#include "../support/LanguageScope.h"

#include <DearModdingUI/host/Registry.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/pages/Health.h>
#include <DearModdingUI/presentation/TypographyHealth.h>

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;

	namespace
	{
		[[nodiscard]] bool Contains(std::string_view a_text, std::string_view a_part)
		{
			return a_text.find(a_part) != std::string_view::npos;
		}

		[[nodiscard]] Theme::TypographyLoadOutcome LoadedOutcome()
		{
			Theme::TypographyLoadOutcome outcome;
			outcome.requestedFamily = "Jost";
			outcome.effectiveFamily = "Jost";
			outcome.requestedFamilyFound = true;
			outcome.requestedBodyLoaded = true;
			outcome.rolesLoaded.fill(true);
			outcome.iconsLoaded = true;
			outcome.systemFallbacksLoaded = 1;
			outcome.usableAtlas = true;
			return outcome;
		}

		// The Typography subsystem name in Cyrillic.
		constexpr std::string_view kRussianTypography{
			"\xD0\xA2\xD0\xB8\xD0\xBF\xD0\xBE\xD0\xB3\xD1\x80\xD0\xB0\xD1\x84\xD0\xB8\xD0\xBA\xD0\xB0"
		};
	}

	void run_health_text_checks(Runner& runner)
	{
		runner.test("health rows translate names and reasons while reports keep identities and English", [] {
			const auto now = HealthClock::now();
			auto outcome = LoadedOutcome();
			outcome.iconsLoaded = false;
			const auto degraded = Theme::ClassifyTypographyHealth(outcome);
			const std::array snapshots{
				HealthSnapshot{ "fixture.unlisted", HealthState::kReady, now, {}, Support::Message::Text("raw") },
				HealthSnapshot{
					"dmui.typography",
					degraded.state,
					now,
					{},
					degraded.reason,
					{ "$DMUI_Health_SubsystemTypography", "Typography" } }
			};
			const auto english = degraded.reason.English();

			{
				const support::LanguageScope language{ "ru" };
				const auto rows = BuildHealthSubsystemRows(snapshots, now);
				require(
					rows.size() == 2 &&
						rows[0].identity == "dmui.typography" &&
						rows[0].displayName == kRussianTypography &&
						rows[0].reason != english &&
						rows[1].identity == "fixture.unlisted" &&
						rows[1].displayName == "fixture.unlisted" &&
						rows[1].reason == "raw",
					"rows did not translate known subsystems or kept stale identities");

				const auto report = BuildHealthDiagnosticsReport(
					"Host",
					"1.0",
					snapshots,
					std::vector<RegisteredClient>{},
					std::span<const ClientStatus>{},
					std::span<const ClientDiagnosticSnapshot>{},
					now);
				require(
					Contains(report, "- dmui.typography: Degraded - " + english) &&
						Contains(report, "- fixture.unlisted: Ready - raw"),
					"the diagnostics report followed the display language");
			}

			const auto rows = BuildHealthSubsystemRows(snapshots, now);
			require(
				rows[0].displayName == "Typography" && rows[0].reason == english,
				"English rows changed their names or reasons");
		});
	}
}
