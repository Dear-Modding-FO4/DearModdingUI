#pragma once

#include <Support/TextMap.h>
#include <Support/Utf8.h>

#include <format>

namespace DearModdingUI::Support
{
	struct TranslationFile
	{
		TextMap<std::string> strings;
		size_t rejected{};
		size_t duplicates{};
		std::string firstIssue;

		[[nodiscard]] std::string Summary() const
		{
			return std::format("loaded: {}, rejected: {}, duplicates: {}; {}",
				strings.size(), rejected, duplicates, firstIssue);
		}
	};

	[[nodiscard]] inline TranslationFile ParseTranslations(std::string_view a_text)
	{
		TranslationFile file;
		for (size_t number = 1; !a_text.empty(); ++number)
		{
			const auto end = a_text.find_first_of("\r\n");
			auto line = a_text.substr(0, end);
			a_text.remove_prefix(line.size());
			if (!a_text.empty())
				a_text.remove_prefix(a_text.starts_with("\r\n") ? 2 : 1);

			const auto start = line.find_first_not_of(" \t");
			if (start == line.npos)
				continue;
			line.remove_prefix(start);
			const auto reject = [&](std::string_view reason) {
				++file.rejected;
				if (file.firstIssue.empty())
					file.firstIssue = std::format("line {}: {}", number, reason);
			};
			if (!IsValidUtf8(line.data(), line.size()))
			{
				reject("invalid UTF-8");
				continue;
			}
			const auto tab = line.find('\t');
			const auto split = tab == line.npos ? line.find(' ') : tab;
			auto key = line.substr(0, split);
			key = key.substr(0, key.find_last_not_of(' ') + 1);
			if (!key.starts_with('$') || key.size() < 2 || split == line.npos)
			{
				reject("expected $Key followed by a separator and text");
				continue;
			}
			if (line.find_first_not_of(" \t", split) == line.npos)
			{
				reject("empty translation");
				continue;
			}
			const auto value = line.substr(line.find_first_not_of(line[split], split));
			if (!file.strings.insert_or_assign(std::string{ key }, value).second)
			{
				++file.duplicates;
				if (file.firstIssue.empty())
					file.firstIssue = std::format("line {}: duplicate key '{}'", number, key);
			}
		}
		return file;
	}
}
