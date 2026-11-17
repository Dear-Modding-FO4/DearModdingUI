#pragma once

#include <DearModdingUI/MCM/Keybinds.h>

#include <filesystem>
#include <functional>
#include <string>

namespace DearModdingUI::MCM
{
	struct ConfigFolder
	{
		std::filesystem::path config;
		// UTF-8 folder name, which keeps ids and translations stable per install.
		std::string name;
	};

	using ConfigVisitor =
		std::function<void(const ConfigFolder&, const UserKeybinds&)>;

	// Visits <root>\MCM\Config\*\config.json; false without that folder.
	[[nodiscard]] bool DiscoverConfigs(
		const std::filesystem::path& a_root,
		const ConfigVisitor& a_visit);
}
