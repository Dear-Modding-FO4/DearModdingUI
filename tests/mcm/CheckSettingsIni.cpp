#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/SettingsIni.h>

#include "../support/MCMTestSupport.h"

namespace vmm_tests
{
	void run_mcm_settings_ini_checks(Runner& runner)
	{
		using namespace DearModdingUI::MCM;
		using support::mcm::RowNamed;

		runner.test("MCM settings declarations match implicit and explicit sections", [] {
			const auto settings = ParseSettingsIni(R"ini(
; ignored comment
malformed
bImplicit=1
[Advanced]
sProfile=Default:Careful
sProfile=Other
)ini");
			require(settings.available && settings.declarations.size() == 2 &&
					settings.Contains({ "bImplicit", "Main" }) &&
					settings.Contains({ "sProfile", "Advanced" }),
				"malformed lines or duplicates changed the parsed sections");

			auto result = ParseConfig(R"json({
				"modName":"DeclarationFixture",
				"content":[
					{"id":"bImplicit","type":"switcher","valueOptions":{"sourceType":"ModSettingBool"}},
					{"id":"bMissing:Advanced","type":"switcher","valueOptions":{"sourceType":"ModSettingBool"}}
				]
			})json", "declarations.json");
			auto& page = result.pages.at(0);
			ApplyDeclarations(page, settings);
			require(std::get<ModSettingBinding>(RowNamed(page, "bImplicit").binding.value().source).declaration ==
						DeclarationState::kDeclared &&
					std::get<ModSettingBinding>(RowNamed(page, "bMissing:Advanced").binding.value().source).declaration ==
						DeclarationState::kUndeclared,
				"declarations did not distinguish a stored setting from an absent one");
		});
	}
}
