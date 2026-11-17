#include <DearModdingUI/MCM/ConfigDiscovery.h>

#include <Support/Utf8.h>

#include <system_error>

namespace DearModdingUI::MCM
{
	bool DiscoverConfigs(
		const std::filesystem::path& a_root,
		const ConfigVisitor& a_visit)
	{
		std::error_code error;
		std::filesystem::directory_iterator entries{
			a_root / "MCM" / "Config",
			error
		};
		if (error)
			return false;
		const auto keybinds = LoadUserKeybinds(
			a_root / "MCM" / "Settings" / "Keybinds.json");
		for (const auto& entry : entries)
		{
			if (!entry.is_directory(error))
			{
				error.clear();
				continue;
			}
			const auto config = entry.path() / "config.json";
			if (std::filesystem::is_regular_file(config, error))
				a_visit(
					{ config,
						Support::PathToUtf8(entry.path().filename())
							.value_or(std::string{}) },
					keybinds);
			error.clear();
		}
		return true;
	}
}
