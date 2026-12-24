#pragma once

#include <algorithm>
#include <string_view>

namespace DearModdingUI::MCM::detail
{
	[[nodiscard]] inline bool IsPathComponent(std::string_view a_name)
	{
		return !a_name.empty() && !a_name.ends_with('.') && !a_name.ends_with(' ') &&
			a_name.find_first_of("/\\:*?\"<>|") == a_name.npos &&
			std::ranges::none_of(a_name, [](unsigned char c) { return c < ' '; });
	}
}
