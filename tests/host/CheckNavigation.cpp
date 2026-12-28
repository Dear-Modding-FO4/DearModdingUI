#include "../Harness.h"
#include <DearModdingUI/navigation/Navigation.h>

namespace vmm_tests
{
	using namespace DearModdingUI;

	void run_navigation_checks(Runner& runner)
	{
		runner.test("page row labels namespace duplicate page IDs by mod", [] {
			const NavigationPage firstPage{
				10, 1, "settings", "Settings", "General", {}, 0
			};
			const NavigationPage secondPage{
				20, 2, "settings", "Settings", "General", {}, 0
			};
			const NavigationClient firstClient{
				1, "first.mod", "First", DMUI_MAKE_VERSION(1, 0), {}
			};
			const NavigationClient secondClient{
				2, "second.mod", "Second", DMUI_MAKE_VERSION(1, 0), {}
			};

			const auto firstLabel = PageRowLabel(firstClient, firstPage);
			const auto secondLabel = PageRowLabel(secondClient, secondPage);
			require(firstLabel != secondLabel,
				"duplicate page IDs in different mods produced colliding row labels");
		});
	}
}
