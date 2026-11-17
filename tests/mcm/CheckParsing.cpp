#include "../support/MCMTestSupport.h"
#include <fstream>
#include <optional>
#include <string>
#include <variant>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using namespace support::mcm;

	void run_mcm_parsing_checks(Runner& runner)
	{
		runner.test("MCM malformed JSON returns a located diagnostic", [] {
			const auto result = ParseConfig(
				R"({"modName":"Broken","content":[)",
				"truncated-config.json");
			require(!result.configuration && result.pages.empty(),
				"truncated JSON produced configuration data");
			require(HasDiagnostic(result, "invalid JSON", "$"),
				"truncated JSON was not diagnosed");
			require(result.diagnostics.front().source == "truncated-config.json",
				"malformed JSON diagnostic lost its source");
		});

		runner.test("MCM missing setting metadata remains total and visible", [] {
			const auto result = ParseConfig(R"({
				"minMcmVersion": 2,
				"modName": "Incomplete",
				"displayName": "Incomplete",
				"content": [
					{"id":"switch","text":"Switch","type":"switch"},
					{"id":"slider","text":"Slider","type":"slider",
					 "valueOptions":{"sourceType":"ModSettingFloat"}},
					{"id":"typeless","text":"Typeless"},
					{"id":"unknown","text":"Unknown","type":"dial"}
				]
			})", "incomplete-config.json");
			require(result.configuration && result.pages.size() == 1 &&
					EmittedRowCount(result.pages.front()) == 4,
				"incomplete controls disappeared");
			require(std::holds_alternative<ToggleControl>(
						RowNamed(result.pages.front(), "switch").control),
				"switch without valueOptions did not preserve its shape");
			require(std::holds_alternative<DoubleControl>(
						RowNamed(result.pages.front(), "slider").control),
				"range-less slider did not preserve its shape");
			const auto& slider =
				std::get<DoubleControl>(
					RowNamed(result.pages.front(), "slider").control);
			require(slider.minimum == std::optional<double>{ 0.0 } &&
					slider.maximum == std::optional<double>{ 1.0 } &&
					!slider.quantization &&
					RowNamed(
						result.pages.front(),
						"slider").sliderNormalization,
				"range-less slider did not inherit MCM widget defaults");
			require(std::holds_alternative<UnsupportedControl>(
						RowNamed(result.pages.front(), "typeless").control),
				"typeless control did not degrade to unsupported");
			require(std::holds_alternative<UnsupportedControl>(
						RowNamed(result.pages.front(), "unknown").control) &&
					HasDiagnostic(
						result,
						"unknown MCM control type 'dial' maps to unsupported",
						"$.content[3]"),
				"unknown control did not degrade with its diagnostic");
			require(HasDiagnostic(result, "missing valueOptions",
						"$.content[0]") &&
					HasDiagnostic(result, "missing required string",
						"$.content[2].type"),
				"incomplete controls were not fully diagnosed");
		});

		runner.test("MCM deeply nested conditions are diagnosed not fatal", [] {
			std::string json =
				R"({"minMcmVersion":2,"modName":"Deep","displayName":"Deep",)"
				R"("content":[{"id":"target","type":"switch",)"
				R"("valueOptions":{"sourceType":"ModSettingBool"},)"
				R"("groupCondition":)";
			constexpr size_t depth = 5000;
			for (size_t index = 0; index < depth; ++index)
				json += R"({"AND":[)";
			json += "1";
			for (size_t index = 0; index < depth; ++index)
				json += "]}";
			json += "}]}";

			const auto result = ParseConfig(json, "deep-config.json");
			require(result.configuration.has_value(),
				"deeply nested condition prevented parsing");
			require(HasDiagnostic(result, "condition nesting exceeds"),
				"excessive condition nesting was not diagnosed");
			const auto& control =
				result.configuration->pages.front().controls.front();
			require(control.groupCondition.has_value(),
				"deep condition produced no partial result");
		});

	}
}
