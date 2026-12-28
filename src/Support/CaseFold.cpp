#include <Support/CaseFold.h>

#include <Windows.h>

namespace DearModdingUI::Support
{
	std::string FoldCase(std::string_view a_text)
	{
		// tolower only folds ASCII; names and queries may be Cyrillic or accented.
		const auto length = static_cast<int>(a_text.size());
		std::wstring wide(a_text.size(), L'\0');
		wide.resize(MultiByteToWideChar(CP_UTF8, 0, a_text.data(), length, wide.data(), length));
		const auto units = static_cast<int>(wide.size());
		(void)LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE,
			wide.data(), units, wide.data(), units, nullptr, nullptr, 0);
		std::string result(wide.size() * 3, '\0');
		result.resize(WideCharToMultiByte(CP_UTF8, 0, wide.data(), units,
			result.data(), static_cast<int>(result.size()), nullptr, nullptr));
		return result;
	}
}
