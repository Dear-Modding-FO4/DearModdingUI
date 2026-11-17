#include <DearModdingUI/MCM/ConfigDiscovery.h>

#include <DearModdingUI/Client.h>

#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

namespace DearModdingUI::MCM
{
	TextResolver HostTextResolver(std::string a_owner)
	{
		return [owner = std::move(a_owner)](
				   std::string_view a_key) -> std::optional<std::string> {
			const std::string key{ a_key };
			auto text = dmui::ResolveText(owner, key);
			if (text)
				return std::move(*text);
			if (text.error() == DMUI_RESULT_TEXT_NOT_FOUND)
				return std::nullopt;
			throw std::runtime_error(
				std::string{ "host text lookup failed: " } +
				DMUI_ResultToString(text.error()));
		};
	}

	bool DiscoverConfigs(
		const std::filesystem::path& a_dataRoot,
		const ConfigVisitor& a_visit)
	{
		std::error_code error;
		std::filesystem::directory_iterator entries{
			a_dataRoot / "MCM" / "Config",
			error
		};
		if (error)
			return false;
		const auto keybinds = LoadUserKeybinds(
			a_dataRoot / "MCM" / "Settings" / "Keybinds.json");
		for (const auto& entry : entries)
		{
			if (!entry.is_directory(error))
			{
				error.clear();
				continue;
			}
			const auto config = entry.path() / "config.json";
			if (std::filesystem::is_regular_file(config, error))
				a_visit(config, keybinds);
			error.clear();
		}
		return true;
	}
}
