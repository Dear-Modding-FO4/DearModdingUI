#include "../Harness.h"
#include "../support/DearModdingUITestSupport.h"
#include "../support/LanguageScope.h"

#include <DearModdingUI/host/Registry.h>
#include <DearModdingUI/localization/Localization.h>
#include <Platform/localization/TranslationFiles.h>
#include <Support/Runtime.h>
#include <Support/Translations.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <optional>

namespace vmm_tests
{
	namespace
	{
		namespace Localization = DearModdingUI::Localization;
		namespace Support = DearModdingUI::Support;

		constexpr Support::PluralPhrase kErrorCount{ "$DMUI_Health_ErrorCount", "{} error", "{} errors" };

		using support::LanguageScope;

		[[nodiscard]] std::filesystem::path TranslationDirectory()
		{
			return std::filesystem::path{ Support::GetRuntimeDirectory() } /
				"Data/Interface/Translations";
		}

		// Shipped keys mapped to their number of replacement fields.
		[[nodiscard]] std::map<std::string, size_t> ShippedFields(std::string_view a_language)
		{
			const auto file = TranslationDirectory() /
				std::format("{}_{}.txt", Localization::kHostOwner, a_language);
			const auto text = DearModdingUI::ReadTranslationFile(file);
			require(text.has_value(), "missing " + file.string());

			const auto parsed = Support::ParseTranslations(*text);
			require(parsed.firstIssue.empty(), file.string() + ": " + parsed.firstIssue);
			std::map<std::string, size_t> fields;
			for (const auto& [key, value] : parsed.strings)
			{
				require(Localization::IsTextKey(key), file.string() + ": invalid host key " + key);
				size_t count = 0;
				for (size_t index = 0; index < value.size(); ++index)
				{
					if (value[index] == '{' && index + 1 < value.size() && value[index + 1] == '{')
						++index;
					else if (value[index] == '{')
						++count;
				}
				fields.emplace(key, count);
			}
			return fields;
		}

		[[nodiscard]] bool IsPluralVariant(
			const std::map<std::string, size_t>& a_english,
			std::string_view a_key)
		{
			for (const std::string_view suffix : { "Few", "Many" })
			{
				if (a_key.ends_with(suffix))
				{
					const auto base = std::string{ a_key.substr(0, a_key.size() - suffix.size()) };
					return a_english.contains(base + "One") && a_english.contains(base + "Other");
				}
			}
			return false;
		}

		class TemporaryTranslation
		{
		public:
			TemporaryTranslation(std::string_view a_name, std::string_view a_bytes) :
				m_path(TranslationDirectory() / a_name)
			{
				std::filesystem::create_directories(m_path.parent_path());
				std::ofstream file{ m_path, std::ios::binary | std::ios::trunc };
				file.write(a_bytes.data(), static_cast<std::streamsize>(a_bytes.size()));
				require(file.good(), "could not write " + m_path.string());
			}

			~TemporaryTranslation()
			{
				std::error_code error;
				std::filesystem::remove(m_path, error);
			}

			TemporaryTranslation(const TemporaryTranslation&) = delete;
			TemporaryTranslation& operator=(const TemporaryTranslation&) = delete;

		private:
			std::filesystem::path m_path;
		};
	}

	void run_localization_checks(Runner& runner)
	{
		runner.test("shipped host translations match English keys and fields", [] {
			const auto english = ShippedFields("en");
			require(!english.empty(), "the English catalog is empty");
			for (const std::string_view language : { "de", "fr", "ru" })
			{
				const auto translated = ShippedFields(language);
				for (const auto& [key, count] : english)
				{
					const auto found = translated.find(key);
					require(found != translated.end(), std::string{ language } + " lacks " + key);
					require(
						found->second == count,
						std::string{ language } + " changes the fields of " + key);
				}
				for (const auto& [key, count] : translated)
				{
					require(
						english.contains(key) || IsPluralVariant(english, key),
						std::string{ language } + " has a key English lacks: " + key);
				}
			}
		});

		runner.test("plural text follows each language's rules and reports stay English", [] {
			const auto render = [](uint64_t a_count, bool a_localized = true) {
				return Localization::Render(Support::Message::Plural(kErrorCount, a_count, a_count), a_localized);
			};
			{
				const LanguageScope language{ "ru" };
				require(render(1) == "1 \xD0\xBE\xD1\x88\xD0\xB8\xD0\xB1\xD0\xBA\xD0\xB0", "ru one");
				require(render(21) == "21 \xD0\xBE\xD1\x88\xD0\xB8\xD0\xB1\xD0\xBA\xD0\xB0", "ru 21 is one");
				require(render(3) == "3 \xD0\xBE\xD1\x88\xD0\xB8\xD0\xB1\xD0\xBA\xD0\xB8", "ru few");
				require(render(12) == "12 \xD0\xBE\xD1\x88\xD0\xB8\xD0\xB1\xD0\xBE\xD0\xBA", "ru 12 is many");
				require(render(3, false) == "3 errors", "reports stay English");
			}
			{
				const LanguageScope language{ "fr" };
				require(render(0) == "0 erreur", "French zero is singular");
			}
			{
				// No host file: the compiled English text must use English rules.
				const LanguageScope language{ "ja" };
				require(render(1) == "1 error", "ja without a file kept English singular");
			}
			{
				const LanguageScope language{ "ptbr" };
				require(render(0) == "0 errors", "ptbr without a file kept English plural");
			}
		});

		runner.test("client translations preserve spacing and fall back for empty values", [] {
			const TemporaryTranslation translated{
				"DmuiCatalogCheck_xx.txt",
				"$DMUI_Check_Greeting\told\r\n  $DMUI_Check_Greeting  \t\t Hello {} \r\n$DMUI_Check_EnglishOnly\t \n"
			};
			const TemporaryTranslation english{
				"DmuiCatalogCheck_en.txt",
				"$DMUI_Check_EnglishOnly Only English\n"
			};
			const LanguageScope language{ "xx" };
			const auto* greeting = Localization::FindTranslation("DmuiCatalogCheck", "$DMUI_Check_Greeting");
			require(greeting && *greeting == " Hello {} ", "the last translation lost its spacing");
			const auto* fallback = Localization::FindTranslation("DmuiCatalogCheck", "$DMUI_Check_EnglishOnly");
			require(fallback && *fallback == "Only English", "an empty value masked the English fallback");
			require(
				Localization::FindTranslation("DmuiCatalogCheck", "$DMUI_Check_Missing") == nullptr,
				"an unknown key resolved");
		});

		runner.test("a keyed page guesses its icon from English once the language is known", [] {
			using namespace support::host;
			const TemporaryTranslation translated{
				"DmuiIconCheck_xx.txt",
				"$DMUI_Check_Page\tBeleuchtung\n"
			};
			const TemporaryTranslation english{
				"DmuiIconCheck_en.txt",
				"$DMUI_Check_Page\tLighting\n"
			};
			// Mods register before the game's language is readable.
			DearModdingUI::Registry registry;
			CallbackState state;
			const auto client = AddClient(registry, "DmuiIconCheck", "Icon Check", state);
			const auto keyed = AddPage(registry, client, "keyed", "$DMUI_Check_Page", nullptr, 0,
				DMUI_PAGE_KIND_SETTINGS, state);
			const auto literal = AddPage(registry, client, "literal", "Lighting", nullptr, 1,
				DMUI_PAGE_KIND_SETTINGS, state);
			const auto missing = AddPage(registry, client, "missing", "$DMUI_Check_Missing", nullptr, 2,
				DMUI_PAGE_KIND_SETTINGS, state);
			const LanguageScope language{ "xx" };
			require(registry.Freeze(), "the registry did not freeze");

			const auto* keyedPage = registry.Navigation().FindPage(keyed);
			const auto* literalPage = registry.Navigation().FindPage(literal);
			const auto* missingPage = registry.Navigation().FindPage(missing);
			require(keyedPage && literalPage && missingPage, "a registered page left navigation");
			require(keyedPage->displayName == "Beleuchtung", "the keyed page was not translated");
			require(keyedPage->iconSelection.GlyphOr({}) != char32_t{} &&
					keyedPage->iconSelection.GlyphOr({}) == literalPage->iconSelection.GlyphOr({}),
				"a keyed page and its English name chose different icons");
			require(missingPage->iconSelection.GlyphOr({}) == char32_t{},
				"a key without English text guessed an icon from the key");
		});

		runner.test("a malformed translated template shows English", [] {
			struct Broken final : Support::TextCatalog
			{
				[[nodiscard]] std::optional<std::string_view> Find(std::string_view) const noexcept override
				{
					return "{1} {:x} broken";
				}

				[[nodiscard]] Support::PluralCategory Plural(uint64_t) const noexcept override
				{
					return Support::PluralCategory::kOther;
				}
			};
			const Broken catalog;
			const Support::Message message{ Support::Phrase{ "$DMUI_Check_Template", "Saved {}." }, "file.toml" };
			require(message.Render(catalog) == "Saved file.toml.", "the English template was not used");
		});
	}
}
