#include "../support/MCMTestSupport.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <variant>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using namespace support::mcm;

	void run_mcm_text_checks(Runner& runner)
	{
		runner.test("MCM localization leaves stored choices and script arguments unchanged", [] {
			const TextResolver resolver = [](std::string_view a_key) -> std::optional<std::string> {
				if (a_key == "$OPTION" || a_key == "$EVENT" || a_key == "$ARG")
					return "Localized text";
				return std::nullopt;
			};
			const auto result = ParseConfig(R"json({
				"modName":"IdentityMod","displayName":"Identity Mod","content":[
					{"id":"sMode:Main","type":"dropdown","valueOptions":{
					 "sourceType":"ModSettingString","default":"$OPTION","options":["$OPTION"]}},
					{"id":"action","type":"button",
					 "action":{"type":"CallGlobalFunction","script":"Fixture","function":"$EVENT","params":["$ARG"]}}
				]
			})json", "localized.json", resolver);
			require(result.diagnostics.empty(), "localized fixture did not map cleanly");
			const auto& page = result.pages.at(0);
			const auto& choice = SettingNamed(page, "sMode:Main");
			const auto& option = std::get<dmui::ChoiceSettingControl>(choice.control).options.at(0);
			require(option.value == "$OPTION" && option.label == "Localized text" &&
					std::get<std::string>(choice.defaultValue) == "$OPTION",
				"choice localization changed its stored value or default");

			const auto& action = std::get<CallGlobalFunctionAction>(RowNamed(page, "action").action.value());
			require(action.function == "$EVENT" &&
					std::get<std::string>(action.arguments.at(0)) == "$ARG",
				"localization changed raw action arguments");
		});

		runner.test("MCM failed text resolvers preserve tokens", [] {
			const TextResolver failed = [](std::string_view) -> std::optional<std::string> {
				throw std::runtime_error("resolver offline");
			};
			const auto failure = ParseConfig(R"json({
				"modName":"Failure","displayName":"$TITLE",
				"content":[{"id":"text","type":"text","text":"$BODY"}]
			})json", "failed-resolver.json", failed);
			const auto& page = failure.pages.at(0);
			require(ErrorCount(failure) == 1 && page.displayName == "$TITLE" &&
					std::get<std::string>(SettingNamed(page, "text").defaultValue) == "$BODY",
				"a failed resolver discarded tokens or masqueraded as missing keys");
		});
	}
}
