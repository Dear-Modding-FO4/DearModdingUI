#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI::FontCatalog
{
	struct FontFamily
	{
		std::string name;
		std::string regularFile;

		[[nodiscard]] bool operator==(const FontFamily&) const noexcept = default;
	};

	[[nodiscard]] std::vector<FontFamily> Enumerate(
		const std::filesystem::path& a_root) noexcept;
	// File names a family may use for a style of a_file, best first.
	[[nodiscard]] std::vector<std::string> StyledFiles(
		std::string_view a_file,
		bool a_bold,
		bool a_italic);
	[[nodiscard]] const FontFamily* Find(
		std::string_view a_requested,
		const std::vector<FontFamily>& a_families) noexcept;
	[[nodiscard]] const FontFamily* Resolve(
		std::string_view a_requested,
		const std::vector<FontFamily>& a_families,
		std::string_view a_fallback) noexcept;
}
