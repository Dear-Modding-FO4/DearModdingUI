#pragma once

#include <DearModdingUI/settings/HostSettings.h>
#include <Platform/settings/GameColors.h>
#include <Support/Message.h>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI
{
	struct Preset
	{
		// The file's name without its extension; what the settings file stores.
		std::string name{ kDefaultPresetName };
		std::string label{ "$DMUI_Preset_Default" };
		std::string description;
		// What the player's settings are until they are changed.
		HostInterfaceSettings settings;
		// This color of the game replaces the accent when it can be read.
		std::optional<GameColorSource> gameAccent;
		Theme::Look look;
	};

	struct PresetLoadResult
	{
		// Default comes first and has no file.
		std::vector<Preset> presets{ Preset{} };
		std::vector<Support::Message> problems;
	};

	[[nodiscard]] PresetLoadResult LoadPresets(const std::filesystem::path& a_folder);

	// Default for a name that is not there.
	[[nodiscard]] const Preset& FindPreset(
		std::span<const Preset> a_presets,
		std::string_view a_name) noexcept;

	// Settings the player left at a_from's values take a_to's.
	void SwitchPreset(
		HostInterfaceSettings& a_settings,
		const HostInterfaceSettings& a_from,
		const HostInterfaceSettings& a_to);
}
