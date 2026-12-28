#include "../support/MCMTestSupport.h"

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using namespace support::mcm;

	namespace
	{
		namespace Support = DearModdingUI::Support;

		// Tags every translated template so tests see which text was rendered.
		class TaggedCatalog final : public Support::TextCatalog
		{
		public:
			[[nodiscard]] std::optional<std::string_view> Find(
				std::string_view a_key) const noexcept override
			{
				const auto found = texts.find(a_key);
				if (found == texts.end())
					return std::nullopt;
				return std::string_view{ found->second };
			}

			[[nodiscard]] Support::PluralCategory Plural(
				uint64_t a_count) const noexcept override
			{
				return Support::EnglishCatalog().Plural(a_count);
			}

			std::map<std::string, std::string, std::less<>> texts;
		};

		constexpr auto kBridgeConfig = R"json({
			"modName":"BridgeText",
			"content":[
				{"id":"bController:Main","type":"hiddenSwitcher","groupControl":1,
				 "valueOptions":{"sourceType":"ModSettingBool","default":false}},
				{"id":"first","type":"text","text":"First","groupCondition":1},
				{"id":"second","type":"text","text":"Second","groupCondition":1},
				{"id":"go","type":"button","text":"Go","groupCondition":1,
				 "action":{"type":"CallFunction","form":"Fixture.esp|1","function":"Apply"}}
			],
			"pages":[{"content":[
				{"id":"plain","type":"text","text":"Plain"},
				{"id":"idle","type":"button","text":"Idle"}
			]}]
		})json";
	}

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
			const auto& choice = RowNamed(page, "sMode:Main");
			const auto& option = std::get<ChoiceControl>(choice.control).options.at(0);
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
					DisplayedText(RowNamed(page, "text")) == "$BODY",
				"a failed resolver discarded tokens or masqueraded as missing keys");
		});

		runner.test("MCM a translated catalog changes labels while ids stay English", [] {
			TaggedCatalog catalog;
			catalog.texts = {
				{ "$DMUI_MCM_General", "x:General" },
				{ "$DMUI_MCM_ButtonNoAction", "x:No action" },
				{ "$DMUI_MCM_PageName", "x:Page {}" }
			};
			const auto english = ParseConfig(kBridgeConfig, "bridge.json");
			auto translated =
				ParseConfig(kBridgeConfig, "bridge.json", {}, catalog);
			require(english.pages.size() == 2 && translated.pages.size() == 2,
				"bridge fixture did not map two pages");
			require(english.pages[0].rows.front().label == "General" &&
					english.pages[1].displayName == "Page 1",
				"the default catalog changed the English fallbacks");
			const auto& group = translated.pages[0].rows.front();
			require(group.label == "x:General" &&
					group.id == "general" &&
					translated.pages[1].displayName == "x:Page 1" &&
					translated.pages[1].id == "page-1",
				"fallback labels were not translated or an id followed the language");
			const auto& idle = RowNamed(translated.pages[1], "idle");
			require(idle.help == "x:No action",
				"an action-less button kept English text");
		});
	}
}
