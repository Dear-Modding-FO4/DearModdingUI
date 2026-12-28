#include "../support/MCMTestSupport.h"

#include <string>
#include <utility>
#include <variant>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using namespace support::mcm;

	void run_mcm_mapping_structure_checks(Runner& runner)
	{
		runner.test("MCM requirements gate menus and individual pages before binding", [] {
			constexpr auto config = R"({
				"modName":"Weather","displayName":"Weather","pluginRequirements":["Weather.esm"],
				"content":[{"type":"text","text":"Base"}],
				"pages":[
					{"id":"patch","pageDisplayName":"Patch","pluginRequirements":["Rain.esp"],
					 "content":[{"type":"button","id":"apply",
					 "action":{"type":"CallGlobalFunction","script":"Weather","function":"Apply"}}]},
					{"id":"optional","pageDisplayName":"Optional","pluginRequirements":["Rain.esp"],"hideIfMissingReqs":true,
					 "content":[{"type":"text","text":"Rain"}]},
					{"id":"advanced","pageDisplayName":"Advanced","minMcmVersion":9,
					 "content":[{"type":"text","text":"Advanced"}]}
				]})";
			const auto load = [&](RequirementContext context) {
				return ParseConfig(config, "weather.json", {}, DearModdingUI::Support::EnglishCatalog(), context);
			};
			const auto missing = load({ [](auto) { return false; }, 9 });
			require(missing.pages.size() == 1 && missing.pages.front().rows.empty(),
				"missing menu dependency left accessible controls or subpages");
			const auto partial = load({ [](auto name) { return name == "Weather.esm"; }, 8 });
			require(partial.pages.size() == 3 && !partial.pages[0].rows.empty() &&
					partial.pages[1].id == "patch" && partial.pages[1].rows.empty() &&
					partial.pages[2].id == "advanced" && partial.pages[2].rows.empty(),
				"missing page requirements did not block or hide the affected pages");
			const auto ready = load({ [](auto) { return true; }, 9 });
			require(ready.pages.size() == 4 && RowNamed(ready.pages[1], "apply").action &&
					ready.pages[2].id == "optional" && !ready.pages[2].rows.empty() &&
					!ready.pages[3].rows.empty(),
				"met requirements still filtered the menu");
		});

		runner.test("MCM sliders distinguish null bounds and reject unsafe ranges", [] {
			const auto result = ParseConfig(R"json({
				"modName":"SliderEdges",
				"content":[
					{"id":"fNullMax:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":7,"max":null,"step":2}},
					{"id":"fNullMin:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":null,"max":10,"step":1}},
					{"id":"fMaxOnly:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","max":10}},
					{"id":"fBackwards:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":10,"max":1,"step":1}},
					{"id":"iHuge:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingInt","min":1,"max":9223372036854775808,"step":1}},
					{"id":"fHuge:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":0,"max":1e308,"step":1e-300}}
				]
			})json", "slider-edges.json");
			const auto& page = result.pages.at(0);
			for (const auto& [id, maximum] : {
					 std::pair{ "fNullMax:S", 1.0 }, std::pair{ "fNullMin:S", 10.0 } })
			{
				const auto* slider = std::get_if<DoubleControl>(&RowNamed(page, id).control);
				require(slider && slider->minimum == 0.0 &&
						slider->maximum == maximum && !slider->quantization &&
						RowNamed(page, id).sliderNormalization,
					"explicit null bounds did not follow MCM slider semantics");
			}
			for (const auto id : { "fMaxOnly:S", "fBackwards:S", "iHuge:S", "fHuge:S" })
				require(RowNamed(page, id).unsupported,
					"malformed slider stayed operable: " + std::string{ id });
		});

		runner.test("MCM page-only menus accept string versions and preserve shared option indexes", [] {
			const auto result = ParseConfig(R"json({
				"modName":"Shared","displayName":"Shared","minMcmVersion":"6",
				"sharedLists":{"weather":["Random","Clear","Rain"]},
				"pages":[{"pageDisplayName":"Main","content":[
					{"id":"iWeather:Main","type":"dropdown","valueOptions":{
						"sourceType":"ModSettingInt","sharedOptions":"weather"}}]}]
			})json");
			require(result.configuration && result.diagnostics.empty() && result.pages.size() == 1 &&
					result.configuration->requirements.minimumMcmVersion == 6.0,
				"a valid page-only menu or string version was rejected");
			const auto& choice = std::get<ChoiceControl>(
				RowNamed(result.pages.front(), "iWeather:Main").control);
			require(choice.options.size() == 3 && choice.options[2].label == "Rain" &&
					choice.options[2].value == "2",
				"a shared option lost its stored index");
		});

		runner.test("MCM numeric formats must be printf formats of the row's type", [] {
			const auto result = ParseConfig(R"json({
				"modName":"Formats","displayName":"Formats",
				"content":[
					{"id":"fKept:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":0,"max":1,"step":0.1,
						"format":"%.1f m/s %%"}},
					{"id":"fInt:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":0,"max":1,"step":0.1,
						"format":"%d"}},
					{"id":"fBrace:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat","min":0,"max":1,"step":0.1,
						"format":"{0}"}},
					{"id":"iKept:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingInt","min":0,"max":9,"step":1,
						"format":"%03d"}}
				]
			})json", "formats.json");
			const auto format = [&](std::string_view a_id) {
				const auto& control = RowNamed(result.pages.front(), a_id).control;
				if (const auto* number = std::get_if<DoubleControl>(&control))
					return number->format;
				return std::get<SignedControl>(control).format;
			};
			require(format("fKept:S") == "%.1f m/s %%" &&
					format("iKept:S") == "%03d" &&
					format("fInt:S").empty() &&
					format("fBrace:S").empty(),
				"a numeric format was kept or dropped against its type");
			require(result.diagnostics.size() == 2 &&
					HasDiagnostic(result, "not a printf format", "$.content[1]") &&
					HasDiagnostic(result, "not a printf format", "$.content[2]"),
				"dropped numeric formats were not diagnosed");
		});
	}
}
