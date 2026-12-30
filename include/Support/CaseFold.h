#pragma once

#include <string>
#include <string_view>

namespace DearModdingUI::Support
{
	// Lowercases UTF-8 in any alphabet, for search.
	[[nodiscard]] std::string FoldCase(std::string_view a_text);
	[[nodiscard]] std::string UpperCase(std::string_view a_text);
}
