#include "../support/MCMTestSupport.h"

#include <string>
#include <variant>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using namespace support::mcm;

	void run_mcm_condition_checks(Runner& runner)
	{
		runner.test("MCM hidden controls retain nonvisual typed bindings", [] {
			const auto result = ParseConfig(R"json({
				"modName":"HiddenValueType",
				"content":[{"id":"iState:Main","type":"hiddenSwitcher",
					"groupControl":1,"valueOptions":{
						"sourceType":"PropertyValueInt",
						"sourceForm":"Fixture.esp|1",
						"propertyName":"State"}}]
			})json", "hidden-value-type.json");
			const auto& row = RowNamed(result.pages.front(), "iState:Main");
			require(!row.emitted && row.binding &&
					std::holds_alternative<PropertyBinding>(
						row.binding->source) &&
					row.binding->valueKind == SourceValueKind::kInt &&
					std::holds_alternative<int64_t>(row.binding->target),
				"hidden control lost its nonvisual typed property binding");
		});

		runner.test("MCM rejects local ownership for unreferenced or invalid controllers", [] {
			for (const auto* content : {
					 R"({"type":"switcher","groupControl":1,"valueOptions":{"sourceType":"ModSettingBool"}})",
					 R"({"type":"switcher","groupControl":1,"valueOptions":{"sourceType":"GlobalValue"}},
						{"id":"dependent","type":"text","groupCondition":1})",
					 R"({"id":"bInvalid:","type":"switcher","groupControl":1,"valueOptions":{"sourceType":"ModSettingBool"}},
						{"id":"dependent","type":"text","groupCondition":1})" })
			{
				const auto result = ParseConfig(
					std::string{ R"({"modName":"Guardrail","displayName":"Guardrail","content":[)" } +
					content + "]}");
				require(result.pages.size() == 1 && ErrorCount(result) == 1,
					"invalid persistent control lost its diagnostic");
				const auto& row = FirstControl(result.pages.front());
				require(row.valueRoute == ValueRoute::kSource &&
						!row.binding && row.unmappedSource,
					"invalid persistent control became local");
			}
		});

		runner.test("MCM repairs invalid path escapes without altering valid JSON escapes", [] {
			const auto result = ParseConfig(R"json({
				"modName":"EscapeFixture",
				"content":[
					{"id":"path","type":"text","help":"C:\User\Folder"},
					{"id":"escaped","type":"text","help":"quote \" slash \\"}
				]
			})json", "invalid-escape.json");
			require(result.configuration && result.pages.size() == 1,
				"invalid path escape was not normalized");
			const auto& page = result.configuration->pages.at(0);
			require(ControlNamed(page, "path").help == R"(C:\User\Folder)" &&
					ControlNamed(page, "escaped").help == "quote \" slash \\",
				"escape repair changed the path or a valid escape");
		});
	}
}
