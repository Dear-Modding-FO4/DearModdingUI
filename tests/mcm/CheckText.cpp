#include "../support/MCMTestSupport.h"

#include <algorithm>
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
		runner.test("MCM display localization preserves identities and stored values", [] {
			const TextResolver resolver = [](std::string_view a_key)
				-> std::optional<std::string> {
				if (a_key == "$CLIENT NAME")
					return "Localized Client";
				if (a_key == "$LABEL")
					return "Localized Label";
				if (a_key == "$OPTION")
					return "Localized Option";
				return std::nullopt;
			};
			constexpr auto json = R"json({
				"modName":"IdentityMod",
				"displayName":"$CLIENT NAME",
				"content":[
					{"id":"sMode:Main","type":"dropdown","text":"$LABEL",
					 "valueOptions":{"sourceType":"ModSettingString",
					 "default":"$OPTION","options":["$OPTION","literal"]}},
					{"id":"action","type":"button","text":"$LABEL",
					 "action":{"type":"SendEvent","event":"$EVENT","params":["$ARG"]}},
					{"id":"rich","type":"text",
					 "text":"<b>Prefix</b> $OPTION","html":true},
					{"id":"literal","type":"text",
					 "text":"<b>Prefix</b> $OPTION"}
				]
			})json";
			const auto result = ParseConfig(json, "localized.json", resolver);
			require(result.configuration && result.pages.size() == 1 &&
					result.diagnostics.empty(),
				"localized fixture did not map cleanly");
			require(result.configuration->modName == "IdentityMod" &&
					result.configuration->displayName == "$CLIENT NAME" &&
					result.displayName == "Localized Client" &&
					result.pages.front().id == "main",
				"localized presentation changed raw configuration identity");

			const auto& root = result.pages.front();
			const auto& choice = RowNamed(root, "sMode:Main");
			const auto* choiceControl =
				std::get_if<ChoiceControl>(&choice.control);
			require(choice.label == "Localized Label" &&
					choiceControl &&
					choiceControl->options.size() == 2 &&
					choiceControl->options[0].value == "$OPTION" &&
					choiceControl->options[0].label == "Localized Option" &&
					std::get<std::string>(choice.defaultValue) == "$OPTION",
				"choice localization changed its stored value or default");

			const auto& action =
				std::get<SendEventAction>(*RowNamed(root, "action").action);
			require(action.event == "$EVENT" &&
					std::get<std::string>(action.arguments.front()) == "$ARG",
				"localization changed raw action arguments");
			require(DisplayedText(RowNamed(root, "rich")) ==
						"Prefix Localized Option" &&
					DisplayedText(RowNamed(root, "literal")) ==
						"<b>Prefix</b> $OPTION",
				"prose HTML opt-in or literal markup mapping changed");
		});

		runner.test("MCM failed text resolvers preserve tokens", [] {
			const TextResolver failed =
				[](std::string_view) -> std::optional<std::string> {
					throw std::runtime_error("resolver offline");
				};
			const auto failure = ParseConfig(R"json({
				"modName":"Failure","displayName":"$TITLE",
				"content":[{"id":"text","type":"text","text":"$BODY"}]
			})json", "failed-resolver.json", failed);
			require(ErrorCount(failure) == 1 &&
					HasDiagnostic(
						failure,
						"text resolver failed; localization keys were preserved") &&
					failure.pages.front().displayName == "$TITLE" &&
					DisplayedText(RowNamed(failure.pages.front(), "text")) ==
						"$BODY",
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
