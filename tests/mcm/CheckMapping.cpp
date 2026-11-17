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
			const auto& root = result.pages[0].rows;
			require(
				root.size() == 4 &&
					root[0].kind == RowKind::kSection &&
					root[0].id == "shared" &&
					root[0].label == "Primary" &&
					root[1].kind == RowKind::kSetting &&
					root[1].id == "first" &&
					root[2].kind == RowKind::kSection &&
					root[2].id == "shared-2" &&
					root[2].label == "Secondary" &&
					root[3].kind == RowKind::kSetting &&
					root[3].id == "second",
				"duplicate group ids or section boundaries changed");
			const auto& named = result.pages[1].rows;
			require(
				named.size() == 2 &&
					named[0].kind == RowKind::kSection &&
					named[0].id == "shared" &&
					named[1].kind == RowKind::kSetting &&
					named[1].id == "third",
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
			const auto& dividedRows = divided.pages.front().rows;
			require(dividedRows.size() == 4 &&
					dividedRows[0].kind == RowKind::kSection &&
					dividedRows[1].kind == RowKind::kSetting &&
					dividedRows[2].kind == RowKind::kDivider &&
					dividedRows[3].kind == RowKind::kSetting,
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
			const auto* nullMax = std::get_if<DoubleControl>(
				&RowNamed(result.pages.front(), "fNullMax:S").control);
			const auto* nullMin = std::get_if<DoubleControl>(
				&RowNamed(result.pages.front(), "fNullMin:S").control);
			require(nullMax &&
					nullMax->minimum == std::optional<double>{ 0.0 } &&
					nullMax->maximum == std::optional<double>{ 1.0 } &&
					!nullMax->quantization &&
					RowNamed(
						result.pages.front(),
						"fNullMax:S").sliderNormalization &&
					nullMin &&
					nullMin->minimum == std::optional<double>{ 0.0 } &&
					nullMin->maximum == std::optional<double>{ 10.0 } &&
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

		runner.test("MCM numeric formats must be printf formats of the row's type", [] {
			const auto result = ParseConfig(R"json({
				"modName":"Formats",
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
			require(DiagnosticCount(result, "not a printf format") == 2 &&
					HasDiagnostic(result, "not a printf format", "$.content[1]") &&
					HasDiagnostic(result, "not a printf format", "$.content[2]"),
				"dropped numeric formats were not diagnosed");
		});

	}
}
