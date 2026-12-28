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
			require(settings.available && settings.settings.size() == 2 &&
					settings.Find({ "bImplicit", "Main" }) &&
					settings.Find({ "sProfile", "Advanced" }),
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

		runner.test("MCM resets use only the mod's own defaults", [] {
			auto result = ParseConfig(R"json({
				"modName":"DefaultFixture",
				"content":[
					{"id":"fScale:Main","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":0.5,"max":2.0,"step":0.25}},
					{"id":"bLarge:Main","type":"dropdown","valueOptions":{
						"sourceType":"ModSettingBool","options":["Small","Large"]}},
					{"id":"fFlag:Main","type":"switcher","valueOptions":{"sourceType":"ModSettingFloat"}},
					{"id":"iSaved:Main","type":"slider","valueOptions":{
						"sourceType":"ModSettingInt","min":1,"max":9,"step":1}}
				]
			})json", "defaults.json");
			auto& page = result.pages.at(0);
			ApplyDeclarations(page,
				ParseSettingsIni("[Main]\nfScale=1.25\nbLarge=1\nfFlag=0.0\n"),
				ParseSettingsIni("[Main]\nfScale=2.0\niSaved=7\n"));
			const auto& scale = RowNamed(page, "fScale:Main");
			const auto& large = RowNamed(page, "bLarge:Main");
			require(scale.declaresDefault && scale.defaultValue == Scalar{ 1.25 } &&
					large.declaresDefault && large.defaultValue == Scalar{ std::string{ "1" } } &&
					RowNamed(page, "fFlag:Main").defaultValue == Scalar{ false },
				"a declared default did not reach the control in its own type");
			require(!RowNamed(page, "iSaved:Main").declaresDefault,
				"a setting without a declared default offered a reset");
		});
	}
}
