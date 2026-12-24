#include "../support/MCMTestSupport.h"
#include <Platform/localization/TranslationFiles.h>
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
		runner.test("MCM LoadConfig reads a minimal temporary file", [] {
			const auto path = TemporaryConfigPath("load-success");
			const TemporaryFileCleanup cleanup{ path };
			{
				std::ofstream file(path, std::ios::binary);
				require(file.is_open(),
					"temporary MCM configuration could not be created");
				file << R"json({
					"modName":"FileFixture",
					"displayName":"$FILE_TITLE",
					"content":[
						{"id":"summary","type":"text","text":"Loaded from disk"}
					]
				})json";
				require(file.good(),
					"temporary MCM configuration could not be written");
			}

			const auto result = LoadConfig(path);
			require(result.configuration &&
					result.configuration->modName == "FileFixture" &&
					result.pages.size() == 1 &&
					DescriptorCount(result.pages.front()) == 1 &&
					ErrorCount(result) == 0,
				"temporary MCM configuration did not load");
			const auto localized = LoadConfig(
				path,
				[](std::string_view a_key) -> std::optional<std::string> {
					return a_key == "$FILE_TITLE" ?
						std::optional<std::string>{ "Localized file title" } :
						std::optional<std::string>{ std::string{ a_key } };
				});
			require(localized.pages.front().displayName ==
						"Localized file title" &&
					localized.configuration->displayName == "$FILE_TITLE",
				"LoadConfig did not thread display localization");

			const auto missingPath = TemporaryConfigPath("does-not-exist");
			const auto missing = LoadConfig(missingPath);
			require(!missing.configuration && missing.pages.empty() &&
					HasDiagnostic(missing, "could not open") &&
					missing.diagnostics.front().source.find(
						"does-not-exist") != std::string::npos,
				"absent file did not return an empty path-located diagnostic");
		});

		runner.test("FallUI menu translations stay local and fall back per key", [] {
			const TemporaryFileCleanup root{ TemporaryConfigPath("translations").replace_extension() };
			const TemporaryFileCleanup folder{ root.path / "Bench" };
			const TemporaryFileCleanup tables{ folder.path / "Translation" };
			std::filesystem::create_directories(tables.path);
			const TemporaryFileCleanup config{ folder.path / "config.json" };
			const TemporaryFileCleanup english{ tables.path / "MCM_Short_en.txt" };
			const TemporaryFileCleanup russian{ tables.path / "MCM_Short_ru.txt" };
			std::ofstream(config.path) << R"json({
				"modName":"Workshop","displayName":"Workshop",
				"content":[
					{"type":"text","id":"title","text":"<b>${Workbench_list}</b>","html":true},
					{"type":"image","libName":"Bench","className":"Intro",
					 "$fallUILanguageFile":"../MCM/Config/Bench/Translation/MCM_Short_${LANGUAGE_CODE}.txt"}],
				"pages":[{"pageDisplayName":"$Workbench_list","content":[
					{"type":"section","text":"$Filter"},
					{"type":"dropdown","id":"sMode:List","text":"    - ${Key}",
					 "help":"${Hint} (${Default}: ${ItemInfo_WT})",
					 "valueOptions":{"sourceType":"ModSettingString",
					 "default":"$Filter","options":["$Filter","$Key"]}},
					{"type":"switcher","id":"bKey:List","text":"$Enable","help":"$HintKey",
					 "valueOptions":{"sourceType":"ModSettingBool"}},
					{"type":"switcher","id":"bScale:List","text":"Scale",
					 "help":"Scale <font color='#aaaaaa'>(Default: 100)</font>",
					 "valueOptions":{"sourceType":"ModSettingBool"}},
					{"type":"text","id":"html","html":true,"text":"<b>${Enable}</b>"},
					{"type":"text","id":"missing","text":"${Unknown} - ${Key} - ${Unknown}"}
				]}]
			})json";
			std::ofstream(english.path, std::ios::binary)
				<< "\xEF\xBB\xBF$Workbench_list\tWorkbench list\r\n$Filter\tFilter\r\n"
				   "$Key\tKey\n$Hint\tChoose a key\n$Default\tDefault\n"
				   "$Enable\tEnable &lt;Activate&gt; key\n$HintKey\t<Key> &amp; &amp;lt;";
			constexpr char16_t localized[] = u"\uFEFF$Key\t\u041A\u043B\u044E\u0447\r\n$Filter\t\r\n";
			std::ofstream(russian.path, std::ios::binary).write(
				reinterpret_cast<const char*>(localized), sizeof(localized) - sizeof(char16_t));
			const TextResolver fallback = [](std::string_view key) -> std::optional<std::string> {
				if (key == "$Key")
					return "Other menu";
				if (key == "$ItemInfo_WT")
					return "WT";
				return std::nullopt;
			};
			const auto result = LoadConfig(config.path, fallback, DearModdingUI::Support::EnglishCatalog(),
				{ "RU", DearModdingUI::ReadTranslationFile });
			const auto& page = result.pages.at(1);
			const auto& mode = SettingNamed(page, "sMode:List");
			const auto& keySetting = SettingNamed(page, "bKey:List");
			require(keySetting.label == "Enable <Activate> key" && keySetting.description == "<Key> & &lt;" &&
					std::get<std::string>(SettingNamed(page, "html").defaultValue) == keySetting.label,
				"translated labels and HTML text must decode entities exactly once");
			require(SettingNamed(page, "bScale:List").description == "Scale (Default: 100)",
				"a help string showed the font tag around its default value");
			const auto& options = std::get<dmui::ChoiceSettingControl>(mode.control).options;
			const std::string key = "\xD0\x9A\xD0\xBB\xD1\x8E\xD1\x87";
			require(page.id == "workbench-list" && page.displayName == "Workbench list" &&
					page.settings.groups.at(0).label == "Filter" &&
					std::get<std::string>(SettingNamed(result.pages.at(0), "title").defaultValue) == "Workbench list",
				"English fallback lost the page name, section or HTML title");
			require(mode.label == "    - " + key && mode.description == "Choose a key (Default: WT)" &&
					options.at(0).label == "Filter" && options.at(1).label == key,
				"menu, English and game strings did not resolve in order");
			require(options.at(1).value == "$Key" && std::get<std::string>(mode.defaultValue) == "$Filter" &&
					result.configuration->pages.at(1).displayName == "$Workbench_list",
				"translation changed a stored choice, default or page identity");
			require(std::get<std::string>(SettingNamed(page, "missing").defaultValue) ==
						"${Unknown} - " + key + " - ${Unknown}" &&
					DiagnosticCount(result, "localization key not found: $Unknown") == 1,
				"missing tokens must stay visible and produce one diagnostic per key");

			const auto other = ParseConfig(R"({"modName":"Other","displayName":"$Key",
				"content":[{"type":"text","id":"note","text":"${Key}"}]})", "other.json", fallback);
			require(other.displayName == "Other menu" &&
					std::get<std::string>(SettingNamed(other.pages.at(0), "note").defaultValue) == "${Key}",
				"a menu's translations or inline syntax leaked into another mod");
		});

		runner.test("FallUI handles legacy Interface tables and explicit text and help keys", [] {
			const TemporaryFileCleanup root{ TemporaryConfigPath("legacy").replace_extension() };
			const TemporaryFileCleanup mcm{ root.path / "MCM" };
			const TemporaryFileCleanup configs{ mcm.path / "Config" };
			const TemporaryFileCleanup folder{ configs.path / "Example" };
			const TemporaryFileCleanup ui{ root.path / "Interface" };
			const TemporaryFileCleanup mod{ ui.path / "Old Menu" };
			const TemporaryFileCleanup tables{ mod.path / "Translation" };
			std::filesystem::create_directories(folder.path);
			std::filesystem::create_directories(tables.path);
			const TemporaryFileCleanup config{ folder.path / "config.json" };
			const TemporaryFileCleanup library{ folder.path / "lib.swf" };
			const TemporaryFileCleanup table{ tables.path / "MCMConfig_en.txt" };
			std::ofstream(library.path) << "library";
			std::ofstream(config.path) << R"json({"modName":"Example","displayName":"Example","content":[
				{"type":"image","libName":"Example","className":"Intro","$translateOnlyTextWith$":false,
				 "$fallUILanguageFile":"Old Menu/Translation/MCMConfig_${LANGUAGE_CODE}.txt"},
				{"type":"section","text":"Time format"},
				{"type":"image","id":"clock","libName":"Example","className":"Clock","help":"Info","$help":"$Caption"},
				{"type":"switcher","text":"Clock","$text":"$Title","help":"Info","$help":"$Hint",
				 "id":"bClock:Display","valueOptions":{"sourceType":"ModSettingBool"}},
				{"type":"text","text":"   - $Title","id":"note"}]})json";
			std::ofstream(table.path) << "$Time_format\tTime\n$Title\tOld\n$Title\tShow clock\nbad line\n$Hint\tDetails\n"
				<< "$Caption\t<b>Time &amp; date</b><br>&lt;Clock&gt;\n";
			const auto result = LoadConfig(config.path, {}, DearModdingUI::Support::EnglishCatalog(),
				{ "fr", DearModdingUI::ReadTranslationFile });
			const auto& page = result.pages.at(0);
			const auto& setting = SettingNamed(page, "bClock:Display");
			require(HasDiagnostic(result, "rejected: 1, duplicates: 1", "MCMConfig_en.txt") &&
					HasDiagnostic(result, "line 3: duplicate key '$Title'"),
				"the translation warning did not identify the file and conflicting line");
			const auto& image = RowNamed(page, "clock");
			require(image.emitted && image.image && image.image->file == library.path &&
					image.hoverHelp == "Time & date\n<Clock>",
				"image library or translated hover text was lost");
			require(page.settings.groups.back().label == "Time" && setting.label == "Show clock" &&
					setting.description == "Details" &&
					std::get<std::string>(SettingNamed(page, "note").defaultValue) == "   - Show clock",
				"legacy labels, explicit overrides or indented keys were skipped");
		});

		runner.test("FallUI file declarations cannot select another menu or escape Data", [] {
			const TemporaryFileCleanup root{ TemporaryConfigPath("paths").replace_extension() };
			const TemporaryFileCleanup folder{ root.path / "Example" };
			std::filesystem::create_directories(folder.path);
			const TemporaryFileCleanup config{ folder.path / "config.json" };
			const auto load = [&](std::string_view path) {
				std::ofstream(config.path)
					<< R"({"modName":"Example","displayName":"$Title","content":[)"
					<< R"({"type":"image","libName":"Example","className":"Intro","$fallUILanguageFile":")"
					<< path << R"("}]})";
				return LoadConfig(config.path, {}, DearModdingUI::Support::EnglishCatalog(), {
					"en", [](const std::filesystem::path& file) noexcept -> std::optional<std::string> {
						if (file.filename() == "MCM_Example_en.txt")
							return "$Title\tResolved";
						return std::nullopt;
					}
				});
			};
			const auto valid = load("../MCM/Config/{libName}/Translation/MCM_{libName}_${LANGUAGE_CODE}.txt");
			require(valid.displayName == "Resolved", "library tokens did not use the declaring menu");
			for (const auto path : {
				"../MCM/Config/Other/Translation/MCM_Example_${LANGUAGE_CODE}.txt",
				"../../Other/Translation/MCM_Example_${LANGUAGE_CODE}.txt",
				"C:/Other/Translation/MCM_Example_${LANGUAGE_CODE}.txt" })
			{
				const auto rejected = load(path);
				require(rejected.displayName == "$Title" && HasDiagnostic(rejected, "invalid menu translation path"),
					"an unsafe translation path was accepted");
			}
			const auto missing = load("../MCM/Config/Example/Translation/Absent_${LANGUAGE_CODE}.txt");
			require(missing.displayName == "$Title" && HasDiagnostic(missing, "no menu translations loaded"),
				"a missing file hid the original menu text or kept the previous table");
		});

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
					DescriptorCount(result.pages.front()) == 4,
				"incomplete controls disappeared");
			require(std::holds_alternative<dmui::CheckboxSettingControl>(
						SettingNamed(result.pages.front(), "switch").control),
				"switch without valueOptions did not preserve its shape");
			require(std::holds_alternative<dmui::DoubleSettingControl>(
						SettingNamed(result.pages.front(), "slider").control),
				"range-less slider did not preserve its shape");
			const auto& slider =
				std::get<dmui::DoubleSettingControl>(
					SettingNamed(result.pages.front(), "slider").control);
			require(slider.range &&
					slider.range->minimum == std::optional<double>{ 0.0 } &&
					slider.range->maximum == std::optional<double>{ 1.0 } &&
					!slider.quantization &&
					RowNamed(
						result.pages.front(),
						"slider").sliderNormalization,
				"range-less slider did not inherit MCM widget defaults");
			require(std::holds_alternative<dmui::UnsupportedSettingControl>(
						SettingNamed(result.pages.front(), "typeless").control),
				"typeless control did not degrade to unsupported");
			require(std::holds_alternative<dmui::UnsupportedSettingControl>(
						SettingNamed(result.pages.front(), "unknown").control) &&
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
