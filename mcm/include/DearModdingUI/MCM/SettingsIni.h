#pragma once

#include <DearModdingUI/MCM/Compatibility.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI::MCM
{
	struct SettingIdentifier
	{
		std::string key;
		std::string section;

		[[nodiscard]] bool operator==(
			const SettingIdentifier&) const noexcept = default;
	};

	struct SettingsIni
	{
		struct Setting
		{
			SettingIdentifier id;
			std::string value;
		};

		bool available{};
		std::vector<Setting> settings;

		// Null when the file does not declare the setting.
		[[nodiscard]] const std::string* Find(
			const SettingIdentifier& a_setting) const noexcept;
	};

	[[nodiscard]] std::optional<SettingIdentifier> ParseSettingIdentifier(
		std::string_view a_id) noexcept;

	[[nodiscard]] SettingsIni ParseSettingsIni(
		std::string_view a_ini) noexcept;

	[[nodiscard]] SettingsIni LoadSettingsIni(
		const std::filesystem::path& a_path) noexcept;

	// Settings are declared by either file; reset values come from the mod's own.
	void ApplyDeclarations(
		MappedPage& a_page,
		const SettingsIni& a_defaults,
		const SettingsIni& a_saved = {});
}
