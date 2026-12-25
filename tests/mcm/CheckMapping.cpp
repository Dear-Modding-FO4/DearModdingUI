#include "../support/MCMTestSupport.h"
#include <algorithm>
#include <optional>
#include <string>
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
					{"pageDisplayName":"Patch","pluginRequirements":["Weather.esm","Rain.esp","Sky.esl"],
					 "messageIfMissingReqs":"$Install","content":[{"type":"button","id":"apply",
					 "action":{"type":"CallGlobalFunction","script":"Weather","function":"Apply"}}]},
					{"pageDisplayName":"Optional","pluginRequirements":["Rain.esp"],"hideIfMissingReqs":true,
					 "content":[{"type":"text","text":"Rain"}]},
					{"pageDisplayName":"Advanced","minMcmVersion":9,"content":[{"type":"text","text":"Advanced"}]}
				]})";
			const TextResolver text = [](std::string_view key) -> std::optional<std::string> {
				return key == "$Install" ? "Install the patch." : std::optional<std::string>{};
			};
			const auto load = [&](RequirementContext context) {
				return ParseConfig(config, "weather.json", text, DearModdingUI::Support::EnglishCatalog(), context);
			};
			const auto missing = load({ [](auto) { return false; }, 9 });
			require(missing.pages.size() == 1 && missing.pages.front().rows.empty() &&
					HasDiagnostic(missing, "Weather.esm"),
				"missing menu dependency left accessible controls or subpages");
			const auto partial = load({ [](auto name) { return name == "Weather.esm"; }, 8 });
			require(partial.pages.size() == 3 && !partial.pages[0].rows.empty() &&
					partial.pages[1].id == "patch" && partial.pages[1].rows.empty() &&
					partial.pages[1].settings.notes.at(0).text.find("Rain.esp, Sky.esl") != std::string::npos &&
					partial.pages[1].settings.notes.at(1).text == "Install the patch." &&
					!HasDiagnostic(partial, "Rain.esp", "$.pages[1]") &&
					partial.pages[2].rows.empty() && HasDiagnostic(partial, "version code", "$.pages[2]"),
				"missing page requirements lost the reason, custom message or visibility policy");
			const auto ready = load({ [](auto) { return true; }, 9 });
			require(ready.pages.size() == 4 && ready.pages[1].rows.at(0).action &&
					!ready.pages[3].rows.empty() && load({}).pages.size() == 4,
				"met or unevaluated requirements filtered the menu");
		});

		runner.test("MCM mapping preserves root and group boundaries", [] {
			const auto result = ParseConfig(R"json({
				"modName":"Structure",
				"displayName":"Structure",
				"content":[
					{"id":"shared","type":"section","text":"Primary"},
					{"id":"first","type":"text","text":"First"},
					{"id":"shared","type":"section","text":"Secondary"},
					{"id":"second","type":"text","text":"Second"}
				],
				"pages":[{
					"id":"advanced",
					"pageDisplayName":"Advanced",
					"content":[
						{"id":"shared","type":"section","text":"Advanced"},
						{"id":"third","type":"text","text":"Third"}
					]
				}]
			})json", "mapping-structure.json");
			require(result.configuration.has_value(),
				"mapping structure fixture did not parse");
			require(ErrorCount(result) == 0,
				"mapping structure fixture produced parse errors: " +
					ErrorMessages(result));
			require(result.pages.size() == 2 &&
					result.configuration->pages[0].root &&
					result.pages[0].id == "main" &&
					!result.configuration->pages[1].root &&
					result.pages[1].id == "advanced",
				"root and named page ordering changed");
			const auto& rootGroups = result.pages[0].settings.groups;
			require(
				rootGroups.size() == 2 &&
					rootGroups[0].id == "shared" &&
					rootGroups[0].label == "Primary" &&
					rootGroups[0].settings.size() == 1 &&
					rootGroups[0].settings.front().id == "first" &&
					rootGroups[1].id == "shared-2" &&
					rootGroups[1].label == "Secondary" &&
					rootGroups[1].settings.size() == 1 &&
					rootGroups[1].settings.front().id == "second",
				"duplicate group ids or section boundaries changed");
			require(
				result.pages[1].settings.groups.size() == 1 &&
					result.pages[1].settings.groups.front().id == "shared" &&
					result.pages[1].settings.groups.front().settings.size() == 1 &&
					result.pages[1].settings.groups.front().settings.front().id ==
						"third",
				"group identity leaked across page boundaries");

			const auto divided = ParseConfig(R"json({
				"modName":"Divided",
				"content":[
					{"id":"heading","type":"section","text":"Questions"},
					{"id":"first","type":"switcher"},
					{"id":"divider","type":"section","text":""},
					{"id":"second","type":"switcher"}
				]
			})json", "divided-section.json");
			const auto& dividedGroups = divided.pages.front().settings.groups;
			require(dividedGroups.size() == 1 &&
					dividedGroups[0].settings.size() == 2 &&
					dividedGroups[0].rows.size() == 3 &&
					std::holds_alternative<dmui::SettingGroup::DividerRow>(
						dividedGroups[0].rows[1]),
				"empty section did not divide the existing named group");
		});

		runner.test("MCM slider parameter edge cases stay explicit and safe", [] {
			const auto result = ParseConfig(R"json({
				"modName":"SliderEdges",
				"content":[
					{"id":"fNullMax:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat",
						"min":7,"max":null,"step":2}},
					{"id":"fNullMin:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat",
						"min":null,"max":10,"step":1}},
					{"id":"fMaxOnly:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat",
						"max":10}},
					{"id":"fBadMax:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat",
						"min":0,"max":"ten","step":1}},
					{"id":"fBackwards:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat",
						"min":10,"max":1,"step":1}},
					{"id":"iHuge:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingInt",
						"min":1,"max":9223372036854775808,"step":1}},
					{"id":"fHuge:S","type":"slider","valueOptions":{
						"sourceType":"ModSettingFloat",
						"min":0,"max":1e308,"step":1e-300}}
				]
			})json", "slider-edges.json");
			const auto* nullMax = std::get_if<dmui::DoubleSettingControl>(
				&SettingNamed(result.pages.front(), "fNullMax:S").control);
			const auto* nullMin = std::get_if<dmui::DoubleSettingControl>(
				&SettingNamed(result.pages.front(), "fNullMin:S").control);
			require(nullMax && nullMax->range &&
					nullMax->range->minimum == std::optional<double>{ 0.0 } &&
					nullMax->range->maximum == std::optional<double>{ 1.0 } &&
					!nullMax->quantization &&
					RowNamed(
						result.pages.front(),
						"fNullMax:S").sliderNormalization &&
					nullMin && nullMin->range &&
					nullMin->range->minimum == std::optional<double>{ 0.0 } &&
					nullMin->range->maximum == std::optional<double>{ 10.0 } &&
					!nullMin->quantization &&
					RowNamed(
						result.pages.front(),
						"fNullMin:S").sliderNormalization,
				"null max/min did not follow verified AVM2 slider semantics");
			for (const auto id : {
					"fMaxOnly:S",
					"fBadMax:S",
					"fBackwards:S",
					"iHuge:S",
					"fHuge:S" })
			{
				const auto row = std::ranges::find(
					result.pages.front().rows,
					id,
					&MappedRow::id);
				require(row != result.pages.front().rows.end() &&
						row->unsupported,
					"malformed slider stayed operable: " +
						std::string{ id });
			}
			require(HasDiagnostic(
						result,
						"requires finite numeric min, max, and positive step",
						"$.content[2]") &&
					HasDiagnostic(result, "expected a number", "$.content[3]") &&
					HasDiagnostic(result, "maximum is less", "$.content[4]"),
				"malformed slider diagnostics were incomplete");
		});

		runner.test("MCM number boxes, shared lists and page-only menus map without faults", [] {
			const auto result = ParseConfig(R"json({
				"modName":"Shared","displayName":"Shared","minMcmVersion":"6",
				"sharedLists":{"weather":["Random","Clear","Rain"]},
				"pages":[{"pageDisplayName":"Main","content":[
					{"id":"fX:Main","type":"textinputFloat","valueOptions":{"sourceType":"ModSettingFloat"}},
					{"id":"iCount:Main","type":"textinputInt","valueOptions":{"sourceType":"ModSettingInt"}},
					{"id":"iWeather:Main","type":"dropdown","valueOptions":{
						"sourceType":"ModSettingInt","sharedOptions":"weather"}}]}]
			})json");
			require(result.diagnostics.empty() && result.pages.size() == 1 &&
					result.configuration->requirements.minimumMcmVersion == 6.0,
				"a valid menu was reported as faulty" + ErrorMessages(result));
			const auto& page = result.pages.front();
			require(std::holds_alternative<dmui::DoubleSettingControl>(SettingNamed(page, "fX:Main").control) &&
					std::holds_alternative<dmui::SignedSettingControl>(SettingNamed(page, "iCount:Main").control),
				"a number box lost its stored type");
			const auto& choice = std::get<dmui::ChoiceSettingControl>(SettingNamed(page, "iWeather:Main").control);
			require(choice.options.size() == 3 && choice.options[2].label == "Rain" && choice.options[2].value == "2",
				"a shared list did not fill its dropdown");
		});
	}
}
