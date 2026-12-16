#include "MenuTranslations.h"
#include "JsonReading.h"

#include <Support/Utf8.h>
#include <nlohmann/json.hpp>

#include <algorithm>

namespace DearModdingUI::MCM::detail
{
	namespace
	{
		constexpr std::string_view kLanguage = "${LANGUAGE_CODE}";

		[[nodiscard]] bool IsComponent(std::string_view a_name)
		{
			return !a_name.empty() && !a_name.ends_with('.') && !a_name.ends_with(' ') &&
				a_name.find_first_of("/\\:*?\"<>|") == a_name.npos &&
				std::ranges::none_of(a_name, [](unsigned char c) { return c < ' '; });
		}

		// Scaleform starts in Data/Interface. The only parent hop we accept is
		// the route back to the declaring mod's own MCM translation directory.
		[[nodiscard]] std::filesystem::path TableDirectory(
			const std::filesystem::path& a_folder, std::string_view a_directory)
		{
			constexpr std::string_view prefix = "../MCM/Config/";
			if (a_directory.starts_with(prefix))
			{
				a_directory.remove_prefix(prefix.size());
				if (IsComponent(a_directory) && Support::PathFromUtf8(a_directory) == a_folder.filename())
					return a_folder / "Translation";
			}
			else if (IsComponent(a_directory))
			{
				const auto config = a_folder.parent_path();
				const auto mcm = config.parent_path();
				if (config.filename() == "Config" && mcm.filename() == "MCM")
					return mcm.parent_path() / "Interface" / Support::PathFromUtf8(a_directory) / "Translation";
			}
			return {};
		}

		void ReadTable(MenuTranslations& a_menu, std::string_view a_text)
		{
			while (!a_text.empty())
			{
				const auto end = a_text.find_first_of("\r\n");
				const auto line = a_text.substr(0, end);
				a_text.remove_prefix(end == a_text.npos ? a_text.size() : end + 1);
				const auto tab = line.find('\t');
				if (line.starts_with('$') && tab != line.npos && tab > 1 &&
					tab + 1 < line.size() && tab == line.rfind('\t') &&
					Support::IsValidUtf8(line.data(), line.size()))
					a_menu.strings.insert_or_assign(std::string{ line.substr(0, tab) }, line.substr(tab + 1));
			}
		}
	}

	MenuTranslations ReadMenuTranslations(const nlohmann::json& a_document,
		const std::filesystem::path& a_folder, MenuTranslationSource a_files, Diagnostics a_diagnostics)
	{
		if (!a_files.read)
			return {};
		const auto content = a_document.find("content");
		if (content == a_document.end() || !content->is_array())
			return {};
		for (size_t i = 0; i < content->size(); ++i)
		{
			const auto& row = (*content)[i];
			if (!row.contains("$fallUILanguageFile"))
				continue;
			const auto location = "$.content[" + std::to_string(i) + "]";
			auto pattern = ReadJsonString(row, "$fallUILanguageFile", location, true, a_diagnostics);
			if (!pattern)
				return {};
			std::ranges::replace(*pattern, '\\', '/');
			constexpr std::string_view lib = "{libName}";
			if (pattern->contains(lib))
			{
				const auto name = ReadJsonString(row, "libName", location, true, a_diagnostics);
				if (!name)
					return {};
				if (!IsComponent(*name))
				{
					a_diagnostics.Warn(location + ".libName", "invalid translation library name");
					return {};
				}
				size_t pos = 0;
				while ((pos = pattern->find(lib, pos)) != pattern->npos)
				{
					pattern->replace(pos, lib.size(), *name);
					pos += name->size();
				}
			}

			constexpr std::string_view separator = "/Translation/";
			const auto split = pattern->rfind(separator);
			const auto directory = TableDirectory(a_folder, pattern->substr(0, split));
			const auto file = split == pattern->npos ? std::string{} : pattern->substr(split + separator.size());
			const auto offset = file.find(kLanguage);
			if (directory.empty() || !IsComponent(file) || !file.ends_with(".txt") || offset == file.npos)
			{
				a_diagnostics.Warn(location + ".$fallUILanguageFile", "invalid menu translation path");
				return {};
			}

			MenuTranslations menu;
			menu.enabled = true;
			const auto onlyKeys = row.find("$translateOnlyTextWith$");
			menu.translateLabels = onlyKeys != row.end() && *onlyKeys == false;
			const auto load = [&](std::string_view code) {
				auto name = file;
				name.replace(offset, kLanguage.size(), code);
				if (const auto text = a_files.read(directory / Support::PathFromUtf8(name)))
					ReadTable(menu, *text);
			};
			load("en");
			const auto language = ToLowerAscii(a_files.language);
			if (!language.empty() && language != "en" && IsComponent(language))
				load(language);
			if (menu.strings.empty())
				a_diagnostics.Warn(location + ".$fallUILanguageFile", "no menu translations loaded");
			return menu;
		}
		return {};
	}
}
