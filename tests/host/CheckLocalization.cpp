#include "../Harness.h"
#include "../support/LanguageScope.h"

#include <DearModdingUI/localization/Localization.h>
#include <Support/Runtime.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string_view>
#include <system_error>

namespace vmm_tests
{
	namespace
	{
		namespace Localization = DearModdingUI::Localization;
		namespace Support = DearModdingUI::Support;

		class TemporaryTranslation
		{
		public:
			TemporaryTranslation(std::string_view a_name, std::string_view a_text) :
				m_path(std::filesystem::path{ Support::GetRuntimeDirectory() } /
					"Data/Interface/Translations" / a_name)
			{
				std::filesystem::create_directories(m_path.parent_path());
				std::ofstream file{ m_path, std::ios::binary | std::ios::trunc };
				file.write(a_text.data(), static_cast<std::streamsize>(a_text.size()));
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
		runner.test("empty client translations fall back to English", [] {
			const TemporaryTranslation translated{ "DmuiCatalogCheck_xx.txt", "$DMUI_Check_EnglishOnly\t \n" };
			const TemporaryTranslation english{ "DmuiCatalogCheck_en.txt", "$DMUI_Check_EnglishOnly Only English\n" };
			const support::LanguageScope language{ "xx" };
			const auto* fallback = Localization::FindTranslation("DmuiCatalogCheck", "$DMUI_Check_EnglishOnly");
			require(fallback && *fallback == "Only English", "an empty value masked the English fallback");
		});

		runner.test("an out-of-range translated placeholder falls back to English", [] {
			struct Broken final : Support::TextCatalog
			{
				[[nodiscard]] std::optional<std::string_view> Find(std::string_view) const noexcept override
				{
					return "{1} broken";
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
