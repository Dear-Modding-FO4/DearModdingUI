#include <DearModdingUI/MCM/Keybinds.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <Windows.h>

namespace DearModdingUI::MCM
{
	namespace
	{
		using Json = nlohmann::json;
		Json ReadBindings(const std::filesystem::path& path)
		{
			std::ifstream file(path, std::ios::binary);
			auto json = Json::parse(file);
			if (!json.is_object() || json.value("version", 0) != 1 ||
				(json.contains("keybinds") && !json["keybinds"].is_array()))
				throw std::runtime_error("Invalid MCM keybind file");
			return json;
		}
	}

	bool CommitUserKeybind(const std::filesystem::path& path, std::string_view mod,
		std::string_view id, const UserKeybind& requested, const std::function<bool()>& commit)
	{
		const auto backup = std::filesystem::path(path).concat(L".dmui-backup");
		const auto pending = std::filesystem::path(path).concat(L".dmui-pending");
		std::error_code ec;
		bool backedUp = false;
		try {
			Json original;
			const bool exists = std::filesystem::exists(path);
			if (exists) {
				original = ReadBindings(path);
				// Preserve the original if the process exits during native serialisation.
				if (!std::filesystem::copy_file(path, backup)) return false;
				backedUp = true;
			}
			if (!commit()) {
				if (backedUp && std::filesystem::file_size(path) == std::filesystem::file_size(backup)) {
					// A rejected chord leaves the file as it was.
					if (ReadBindings(path) == original) std::filesystem::remove(backup, ec);
				}
				return false;
			}
			auto written = ReadBindings(path);
			const auto saved = LoadUserKeybinds(path);
			const auto* changed = saved.Find(mod, id);
			if (saved.state != KeybindFileState::kLoaded ||
				(requested.keycode ? !changed || changed->keycode != requested.keycode ||
					changed->modifiers != requested.modifiers : changed != nullptr))
				throw std::runtime_error("MCM did not save the requested key");
			bool merge = false;
			if (original.contains("keybinds")) {
				for (const auto& entry : original["keybinds"]) {
					const auto owner = entry.at("modName").get<std::string>();
					const auto action = entry.at("id").get<std::string>();
					if ((owner == mod && action == id) || saved.Find(owner, action)) continue;
					written["keybinds"].push_back(entry);
					merge = true;
				}
			}
			if (merge) {
				std::ofstream file(pending, std::ios::binary | std::ios::trunc);
				file.exceptions(std::ios::badbit | std::ios::failbit);
				file << written.dump() << '\n';
				file.close();
				if (!MoveFileExW(pending.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
					throw std::runtime_error("Could not preserve existing keybinds");
			}
			if (backedUp) std::filesystem::remove(backup, ec);
			return true;
		} catch (...) {
			if (backedUp)
				MoveFileExW(backup.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
			std::filesystem::remove(pending, ec);
			return false;
		}
	}
}
