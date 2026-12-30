#include <Support/CaseFold.h>

#include <Windows.h>

namespace DearModdingUI::Support
{
	namespace
	{
		// tolower and toupper map only ASCII; text may be Cyrillic or accented.
		[[nodiscard]] std::string MapCase(std::string_view a_text, DWORD a_mapping)
		{
			const auto length = static_cast<int>(a_text.size());
			std::wstring wide(a_text.size(), L'\0');
			wide.resize(MultiByteToWideChar(CP_UTF8, 0, a_text.data(), length, wide.data(), length));
			const auto units = static_cast<int>(wide.size());
			(void)LCMapStringEx(LOCALE_NAME_INVARIANT, a_mapping,
				wide.data(), units, wide.data(), units, nullptr, nullptr, 0);
			std::string result(wide.size() * 3, '\0');
			result.resize(WideCharToMultiByte(CP_UTF8, 0, wide.data(), units,
				result.data(), static_cast<int>(result.size()), nullptr, nullptr));
			return result;
		}
	}

	std::string FoldCase(std::string_view a_text) { return MapCase(a_text, LCMAP_LOWERCASE); }
	std::string UpperCase(std::string_view a_text) { return MapCase(a_text, LCMAP_UPPERCASE); }
}
