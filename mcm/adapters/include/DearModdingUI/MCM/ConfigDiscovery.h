#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/Keybinds.h>

#include <filesystem>
#include <functional>
#include <string>

namespace DearModdingUI::MCM
{
	// MCM names translation files after the config folder.
	// Lookup failures throw so the mapper reports them apart from misses.
	[[nodiscard]] TextResolver HostTextResolver(std::string a_owner);

	using ConfigVisitor = std::function<void(
		const std::filesystem::path& a_config,
		const UserKeybinds& a_keybinds)>;

	// Visits each <a_dataRoot>\MCM\Config\<folder>\config.json. False when
	// there is no config directory.
	[[nodiscard]] bool DiscoverConfigs(
		const std::filesystem::path& a_dataRoot,
		const ConfigVisitor& a_visit);
}
