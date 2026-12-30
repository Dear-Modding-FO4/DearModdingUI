#pragma once

#include <DearModdingUI/settings/HostSettings.h>
#include <Support/Message.h>

#include <toml.hpp>

#include <exception>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// Reading shared by the settings file and the preset files.
namespace DearModdingUI::SettingsToml
{
	inline constexpr Support::Phrase kWrongType{
		"$DMUI_Config_CorrectionWrongType",
		"{} had the wrong value type and used its default"
	};
	inline constexpr Support::Phrase kReplaced{
		"$DMUI_Config_CorrectionReplaced",
		"{} {} used {}"
	};

	template <class T>
	struct PresetSetting
	{
		const char* key;
		T HostInterfaceSettings::* member;
	};

	// What a preset decides; the rest of the settings are the player's alone.
	inline constexpr std::tuple kPresetSettings{
		PresetSetting{ "bMenuMonochromeIcons", &HostInterfaceSettings::iconColorMode },
		PresetSetting{ "sMenuAccentColor", &HostInterfaceSettings::accentColor },
		PresetSetting{ "fMenuWindowOpacity", &HostInterfaceSettings::windowBackgroundOpacity },
		PresetSetting{ "bMenuBackgroundBlur", &HostInterfaceSettings::backgroundBlur },
		PresetSetting{ "fMenuBackgroundBlurStrength", &HostInterfaceSettings::backgroundBlurStrength },
		PresetSetting{ "fMenuUiScale", &HostInterfaceSettings::uiScale },
		PresetSetting{ "sMenuBodyFontFamily", &HostInterfaceSettings::bodyFontFamily },
		PresetSetting{ "sMenuInfoColor", &HostInterfaceSettings::infoColor },
		PresetSetting{ "sMenuWarningColor", &HostInterfaceSettings::warningColor },
		PresetSetting{ "sMenuErrorColor", &HostInterfaceSettings::errorColor },
		PresetSetting{ "sMenuLogoColors", &HostInterfaceSettings::logoColors }
	};

	// Values read as the TOML file spells them.
	[[nodiscard]] inline Support::Message Quoted(std::string_view a_text)
	{
		return Support::Message::Text(std::format("\"{}\"", a_text));
	}

	template <class T>
	[[nodiscard]] T Read(
		const toml::value& a_section,
		std::string_view a_key,
		T a_fallback,
		std::vector<Support::Message>& a_corrections)
	{
		const std::string key{ a_key };
		if (!a_section.contains(key))
			return a_fallback;
		try
		{
			return toml::find<T>(a_section, key);
		}
		catch (const std::exception&)
		{
			a_corrections.push_back(Support::Message{ kWrongType, a_key });
			return a_fallback;
		}
	}

	// The menu's settings; a key that is absent keeps a_base's value.
	[[nodiscard]] HostInterfaceSettings ReadSettings(
		const toml::value& a_section,
		const PersistedHostInterfaceSettings& a_base,
		std::vector<Support::Message>& a_corrections);
}
