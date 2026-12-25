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
		runner.test("FallUI menu translations stay local and fall back per key", [] {
			const TemporaryFileCleanup root{ TemporaryConfigPath("translations").replace_extension() };
			const TemporaryFileCleanup folder{ root.path / "Bench" };
			const TemporaryFileCleanup tables{ folder.path / "Translation" };
			const TemporaryFileCleanup config{ folder.path / "config.json" };
			const TemporaryFileCleanup english{ tables.path / "MCM_Short_en.txt" };
			const TemporaryFileCleanup russian{ tables.path / "MCM_Short_ru.txt" };
			std::filesystem::create_directories(tables.path);
			std::ofstream(config.path) << R"json({
				"modName":"Workshop","displayName":"Workshop",
				"content":[
					{"type":"dropdown","id":"sMode:List","text":"    - ${Key}","help":"${Hint} (${ItemInfo_WT})",
					 "$fallUILanguageFile":"../MCM/Config/Bench/Translation/MCM_Short_${LANGUAGE_CODE}.txt",
					 "valueOptions":{"sourceType":"ModSettingString",
					 "default":"$Filter","options":["$Filter","$Key"]}}
				]
			})json";
			std::ofstream(english.path, std::ios::binary)
				<< "\xEF\xBB\xBF$Filter\tFilter\r\n$Key\tKey\n$Hint\tChoose a key\n";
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
			const auto& mode = SettingNamed(result.pages.at(0), "sMode:List");
			const auto& options = std::get<dmui::ChoiceSettingControl>(mode.control).options;
			const std::string key = "\xD0\x9A\xD0\xBB\xD1\x8E\xD1\x87";
			require(mode.label == "    - " + key && mode.description == "Choose a key (WT)" &&
					options.at(0).label == "Filter" && options.at(1).label == key,
				"menu, English and game strings did not resolve in order");
			require(options.at(0).value == "$Filter" && options.at(1).value == "$Key" &&
					std::get<std::string>(mode.defaultValue) == "$Filter",
				"translation changed a stored choice or default");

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
			const TemporaryFileCleanup config{ folder.path / "config.json" };
			const TemporaryFileCleanup table{ tables.path / "MCMConfig_en.txt" };
			std::filesystem::create_directories(folder.path);
			std::filesystem::create_directories(tables.path);
			std::ofstream(config.path) << R"json({"modName":"Example","displayName":"Example","content":[
				{"type":"switcher","text":"Clock","$text":"$Title","help":"Info","$help":"$Hint",
				 "$fallUILanguageFile":"Old Menu/Translation/MCMConfig_${LANGUAGE_CODE}.txt",
				 "id":"bClock:Display","valueOptions":{"sourceType":"ModSettingBool"}}]})json";
			std::ofstream(table.path) << "$Title\tOld\nbad line\n$Title\tShow clock\n$Hint\tDetails\n";
			const auto result = LoadConfig(config.path, {}, DearModdingUI::Support::EnglishCatalog(),
				{ "fr", DearModdingUI::ReadTranslationFile });
			const auto& setting = SettingNamed(result.pages.at(0), "bClock:Display");
			require(setting.label == "Show clock" && setting.description == "Details",
				"legacy explicit keys were skipped or the last valid duplicate was lost");
		});

		runner.test("FallUI only reads translations from valid menu declarations", [] {
			const TemporaryFileCleanup root{ TemporaryConfigPath("paths").replace_extension() };
			const TemporaryFileCleanup folder{ root.path / "Example" };
			const TemporaryFileCleanup config{ folder.path / "config.json" };
			std::filesystem::create_directories(folder.path);
			static bool readerCalled{};
			const auto load = [&](std::string_view path) {
				readerCalled = false;
				std::ofstream(config.path)
					<< R"({"modName":"Example","displayName":"$Title","content":[)"
					<< R"({"type":"image","libName":"Example","className":"Intro","$fallUILanguageFile":")"
					<< path << R"("}]})";
				return LoadConfig(config.path, {}, DearModdingUI::Support::EnglishCatalog(), {
					"en", [](const std::filesystem::path& file) noexcept -> std::optional<std::string> {
						readerCalled = true;
						if (file.filename() == "MCM_Example_en.txt")
							return "$Title\tResolved";
						return std::nullopt;
					}
				});
			};
			const auto valid = load("../MCM/Config/{libName}/Translation/MCM_{libName}_${LANGUAGE_CODE}.txt");
			require(readerCalled && valid.displayName == "Resolved",
				"library tokens did not use the declaring menu");
			for (const auto path : {
				"../MCM/Config/Other/Translation/MCM_Example_${LANGUAGE_CODE}.txt",
				"../../Other/Translation/MCM_Example_${LANGUAGE_CODE}.txt",
				"C:/Other/Translation/MCM_Example_${LANGUAGE_CODE}.txt" })
			{
				const auto rejected = load(path);
				require(!readerCalled && rejected.displayName == "$Title",
					"an unsafe declaration reached the translation reader");
			}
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

		runner.test("MCM incomplete controls have no binding and do not block valid neighbors", [] {
			const auto result = ParseConfig(R"({
				"modName":"Incomplete","displayName":"Incomplete",
				"content":[
					{"id":"switch","text":"Switch","type":"switch"},
					{"id":"typeless","text":"Typeless"},
					{"id":"bEnabled:Main","type":"switcher","valueOptions":{"sourceType":"ModSettingBool"}}
				]
			})", "incomplete-config.json");
			require(result.configuration && result.pages.size() == 1,
				"incomplete controls prevented the menu from mapping");
			const auto& page = result.pages.front();
			require(!RowNamed(page, "switch").binding && !RowNamed(page, "typeless").binding &&
					RowNamed(page, "bEnabled:Main").binding &&
					std::holds_alternative<dmui::UnsupportedSettingControl>(SettingNamed(page, "typeless").control),
				"incomplete controls became writable or broke the valid setting");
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
