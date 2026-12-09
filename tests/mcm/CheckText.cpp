#include "../support/MCMTestSupport.h"

#include "../support/PresentationTestSupport.h"
#include <DearModdingUI/MCM/PageLookup.h>
#include <DearModdingUI/MCM/TextRendering.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <imgui/imgui_internal.h>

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

		class SnapshotSource final : public ValueSource
		{
		public:
			[[nodiscard]] bool Supports(SourceFamily) const noexcept override
			{
				return true;
			}

			[[nodiscard]] ValueSnapshot Read(const MappedBinding&) const override
			{
				return snapshot;
			}

			[[nodiscard]] uint64_t Refresh(const MappedBinding&) override
			{
				return Generation(snapshot);
			}

			[[nodiscard]] ValueSnapshot Write(
				const MappedBinding&,
				const dmui::SettingValue&) override
			{
				return snapshot;
			}

			ValueSnapshot snapshot{ PendingValue{ 1 } };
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

		[[nodiscard]] const dmui::SettingsPageNote* FindNote(
			const MappedPage& a_page,
			std::string_view a_id)
		{
			const auto found = std::ranges::find(
				a_page.settings.notes,
				a_id,
				&dmui::SettingsPageNote::noteId);
			return found == a_page.settings.notes.end() ? nullptr : &*found;
		}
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
					{"id":"sMode:Main","type":"dropdown","text":"$LABEL","help":"<font color='#fff'>$LABEL</font><br>Details",
					 "valueOptions":{"sourceType":"ModSettingString",
					 "default":"$OPTION","options":["$OPTION","literal"]}},
					{"id":"action","type":"button","text":"$LABEL","help":"<b>$OPTION</b>",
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
			const auto& choice = SettingNamed(root, "sMode:Main");
			const auto* actionRow = FindActionRow(root.settings, "action");
			require(choice.description == "Localized Label\nDetails" && actionRow &&
						actionRow->description == "Localized Option",
				"translated help must hide Scaleform formatting on both settings and actions");
			const auto* choiceControl =
				std::get_if<dmui::ChoiceSettingControl>(&choice.control);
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
			const auto& rich = SettingNamed(root, "rich");
			const auto& literal = SettingNamed(root, "literal");
			require(std::get<std::string>(rich.defaultValue) ==
						"Prefix Localized Option" &&
					std::get<std::string>(literal.defaultValue) ==
						"<b>Prefix</b> $OPTION",
				"prose HTML opt-in or literal markup mapping changed");
		});

		runner.test("MCM sections and buttons handle authored markup without changing bindings",
			[]
			{
				const auto result = ParseConfig(R"json({"modName":"Markup","content":[
				{"type":"section","text":"<font size='20'><b>$SECTION</b></font>"},
				{"id":"sChoice:Main","type":"dropdown","html":true,"text":"<p align='right'>Current Preset</p>",
				 "valueOptions":{"sourceType":"ModSettingString","options":["<b>Fancy</b>"]}},
				{"type":"button","html":true,"text":"<p>Explanation</p>","help":"Hover help"},
				{"type":"button","html":true,"text":"<p><font size='8'></font></p>"},
				{"type":"button","id":"save","html":true,"text":"<font size='14'>Save</font>",
				 "action":{"type":"SendEvent","event":"KeepMyEvent"}}]})json",
					"labels.json",
					[](std::string_view key) -> std::optional<std::string>
					{
						return key == "$SECTION" ? std::optional<std::string>{"Settings"}
												 : std::nullopt;
					});
				const auto& page = result.pages.at(0);
				const auto& group = page.settings.groups.at(0);
				const auto& choice = SettingNamed(page, "sChoice:Main");
				const auto& opt =
					std::get<dmui::ChoiceSettingControl>(choice.control).options.at(0);
				require(group.label == "Settings" && choice.label == "Current Preset" &&
							opt.label == "Fancy" && opt.value == "<b>Fancy</b>" &&
							group.actionRows.size() == 1 &&
							group.actionRows[0].buttonLabel == "Save" &&
							group.settings.size() == 2 && group.settings[1].description.empty() &&
							RowNamed(page, group.settings[1].id).hoverHelp == "Hover help",
					"incorrect MCM presentation");
			});

		runner.test("MCM information sections center each displayed line at wide and narrow widths",
			[]
			{
				auto result = ParseConfig(
					R"({"modName":"Info","content":[{"id":"details","type":"text","html":true,
				"text":"<p align='right'>AAAA<br><br>AAAA AAAA AAAA AAAA AAAA</p>"}]})");
				auto& page = result.pages.at(0);
				AttachTextRendering(page);
				const auto& control =
					std::get<dmui::ReadOnlySettingControl>(SettingNamed(page, "details").control);
				support::presentation::InteractiveImGui gui;
				DearModdingUI::RenderExecution::Guard rendering{
					DearModdingUI::RenderExecution::Phase::kFrameDraw};
				DearModdingUI::RenderExecution::ClientGuard drawing{1, true};
				for (const float width : {400.f, 90.f})
				{
					gui.Begin({}, false);
					auto pos = ImGui::GetCursorScreenPos();
					pos.x += ImGui::GetContentRegionAvail().x - width;
					ImGui::SetCursorScreenPos(pos);
					auto* list = ImGui::GetWindowDrawList();
					const int start = list->VtxBuffer.Size;
					control.draw();
					// Each quad contains one visible A. Group ink bounds by baseline.
					std::map<float, std::pair<float, float>> lines;
					for (int v = start; v + 3 < list->VtxBuffer.Size; v += 4)
					{
						const auto left = list->VtxBuffer[v].pos;
						const auto right = list->VtxBuffer[v + 2].pos;
						auto [it, inserted] = lines.try_emplace(left.y, left.x, right.x);
						it->second.second = right.x;
					}
					const auto font = ImGui::GetFontSize();
					gui.End();
					require(lines.size() == (width == 400.f ? 2u : 4u),
						"unexpected number of displayed lines");
					require(std::next(lines.begin())->first - lines.begin()->first >= font * 2.f,
						"lost the blank line after the heading");
					for (const auto& [baseline, bounds] : lines)
					{
						const auto center = (bounds.first + bounds.second) * 0.5f;
						require(std::abs(center - (pos.x + width * 0.5f)) <= 2.f,
							"line was not centered in its row");
					}
				}
			});

		runner.test("MCM hover help wraps to readable lines in an auto-sized tooltip",
			[]
			{
				auto result = ParseConfig(R"({"modName":"Help","content":[{"id":"tip","type":"text",
				"text":"Hover here","help":"A long tooltip should wrap across a few readable lines and preserve literal values such as 75% when the cursor rests on a menu item."}]})");
				auto& page = result.pages.at(0);
				AttachTextRendering(page);
				const auto& control =
					std::get<dmui::ReadOnlySettingControl>(SettingNamed(page, "tip").control);
				support::presentation::InteractiveImGui gui;
				DearModdingUI::RenderExecution::Guard rendering{
					DearModdingUI::RenderExecution::Phase::kFrameDraw};
				DearModdingUI::RenderExecution::ClientGuard drawing{1, true};
				ImVec2 content{};
				float font{};
				for (int frame = 0; frame < 60; ++frame)
				{
					gui.Begin({25, 25}, false);
					font = ImGui::GetFontSize();
					control.draw();
					gui.End();
					for (const auto* window : ImGui::GetCurrentContext()->Windows)
						if (window->Active && (window->Flags & ImGuiWindowFlags_Tooltip))
							content = window->ContentSize;
				}
				require(content.x > 12 * font && content.y >= 2 * font && content.y < 8 * font,
					"tooltip did not wrap within a readable width and height");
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
					std::get<std::string>(
						SettingNamed(failure.pages.front(), "text").defaultValue) ==
						"$BODY",
				"a failed resolver discarded tokens or masqueraded as missing keys");
		});

		runner.test("MCM mapped fallbacks follow the supplied catalog and ids stay English", [] {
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
			require(english.pages[0].settings.groups.front().label == "General" &&
					english.pages[1].displayName == "Page 1",
				"the default catalog changed the English fallbacks");
			const auto& group = translated.pages[0].settings.groups.front();
			require(group.label == "x:General" &&
					group.id == "general" &&
					translated.pages[1].displayName == "x:Page 1" &&
					translated.pages[1].id == "page-1",
				"fallback labels were not translated or an id followed the language");
			const auto* idle = FindActionRow(translated.pages[1].settings, "idle");
			require(idle && idle->description == "x:No action",
				"an action-less button kept English text");
		});

		runner.test("MCM bound rows and notes render in the supplied language every frame", [] {
			TaggedCatalog catalog;
			catalog.texts = {
				{ "$DMUI_MCM_ReasonConditionPending", "x:Waiting" },
				{ "$DMUI_MCM_LoadingVisibility", "x:Loading" },
				{ "$DMUI_MCM_ConditionsNotApplied", "x:unapplied {}" },
				{ "$DMUI_MCM_CompatibilitySummary", "x:Summary {}" }
			};
			auto result = ParseConfig(kBridgeConfig, "bridge.json");
			auto page = std::move(result.pages.front());
			SnapshotSource source;
			BindPage(
				page,
				source,
				[] { return McmState{ true, true }; },
				catalog);

			// A pending controller hides every dependent row, buttons included.
			page.settings.prepareView(page.settings);
			const auto* first = FindSettingDescriptor(page.settings, "first");
			const auto* goRow = FindActionRow(page.settings, "go");
			require(goRow, "the bound button row was missing");
			const auto& go = *goRow;
			const auto* loading =
				FindNote(page, "dearmodding.mcm.condition.pending");
			require(first && first->resolveDescription &&
					first->resolveDescription() == "x:Waiting" &&
					go.description == "x:Waiting" &&
					loading && loading->text == "x:Loading",
				"pending-state text ignored the supplied catalog");

			// Once the controller resolves, a button must not keep its stale sentence.
			source.snapshot = ReadyValue{ true, 2 };
			page.settings.prepareView(page.settings);
			require(go.description.empty() &&
					!FindNote(page, "dearmodding.mcm.condition.pending"),
				"an action row kept the explanation it had when it was bound");

			// A failed controller shows its content and counts the unapplied conditions.
			source.snapshot = FailedValue{ 3 };
			page.settings.prepareView(page.settings);
			const auto* unapplied =
				FindNote(page, "dearmodding.mcm.condition.unavailable");
			require(unapplied && unapplied->text == "x:unapplied 3",
				"the unapplied-condition note did not render through the catalog");

			for (auto& row : page.rows)
			{
				if (row.id == "go")
					row.actionInertReason = InertReason::kUnsupportedAction;
			}
			const auto summary = SummarizeActionableCompatibility(page);
			require(summary.English() == "Compatibility: unsupported actions: 1." &&
					summary.Render(catalog) == "x:Summary unsupported actions: 1",
				"the summary did not render per viewer");
		});

	}
}
