#pragma once

#include "../support/Diagnostics.h"

#include <Support/TextMap.h>
#include <nlohmann/json_fwd.hpp>

namespace DearModdingUI::MCM::detail
{
	struct MenuTranslations
	{
		Support::TextMap<std::string> strings;
		bool enabled{};
		bool translateLabels{};
	};

	[[nodiscard]] MenuTranslations ReadMenuTranslations(
		const nlohmann::json& a_document,
		const std::filesystem::path& a_folder,
		MenuTranslationSource a_files,
		Diagnostics a_diagnostics);
}
