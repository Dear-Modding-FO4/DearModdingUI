#include <DearModdingUI/MCM/Keybinds.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <mutex>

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

		std::mutex transactionMutex;
		constexpr std::string_view absentMarker = "DMUI: no previous keybind file";

		bool RestoreBackup(MoveBindingFile& moveFile, const std::filesystem::path& path,
			const std::filesystem::path& backup)
		{
			if (!std::filesystem::exists(backup))
				return true;
			if (std::filesystem::file_size(backup) == absentMarker.size())
			{
				std::ifstream marker(backup, std::ios::binary);
				std::string contents{std::istreambuf_iterator<char>{marker}, {}};
				marker.close();
				if (contents == absentMarker)
				{
					std::filesystem::remove(path);
					return std::filesystem::remove(backup);
				}
			}

			if (LoadUserKeybinds(backup).state != KeybindFileState::kLoaded)
				return false;
			return moveFile(backup, path, true);
		}
	}

	bool RecoverUserKeybinds(MoveBindingFile& moveFile, const std::filesystem::path& path) noexcept
	{
		try
		{
			const std::scoped_lock lock(transactionMutex);
			return RestoreBackup(moveFile, path, std::filesystem::path(path).concat(".dmui-backup"));
		}
		catch (...)
		{
			return false;
		}
	}

	bool WriteUserKeybind(const std::filesystem::path& path, const UserKeybind& requested)
	{
		auto keybinds = Json::array();
		if (requested.keycode)
			keybinds.push_back({ { "keycode", requested.keycode }, { "modifiers", requested.modifiers },
				{ "modName", requested.modName }, { "id", requested.id } });
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file << Json{ { "version", 1 }, { "keybinds", keybinds } }.dump() << '\n';
		file.close();
		return file.good();
	}

	bool CommitUserKeybind(MoveBindingFile& moveFile, const std::filesystem::path& path, std::string_view mod,
		std::string_view id, const UserKeybind& requested, const std::function<bool()>& commit)
	{
		const auto backup = std::filesystem::path(path).concat(".dmui-backup");
		const auto pending = std::filesystem::path(path).concat(".dmui-pending");
		std::error_code ec;
		const std::scoped_lock lock(transactionMutex);
		bool backedUp = false;
		try
		{
			if (!RestoreBackup(moveFile, path, backup))
				return false;
			Json original;
			const bool exists = std::filesystem::exists(path);
			if (exists)
			{
				if (LoadUserKeybinds(path).state != KeybindFileState::kLoaded)
					return false;
				original = ReadBindings(path);
				// An interrupted copy must never pass for a complete backup.
				std::filesystem::copy_file(
					path, pending, std::filesystem::copy_options::overwrite_existing);
			}
			else
			{
				if (path.has_parent_path())
					std::filesystem::create_directories(path.parent_path());
				std::ofstream marker(pending, std::ios::binary | std::ios::trunc);
				marker.exceptions(std::ios::failbit | std::ios::badbit);
				marker << absentMarker;
				marker.close();
			}

			if (!moveFile(pending, backup, false))
				throw std::runtime_error("Could not back up MCM hotkeys");
			backedUp = true;
			if (!commit())
				throw std::runtime_error("Native hotkey save failed");
			auto written = ReadBindings(path);
			const auto saved = LoadUserKeybinds(path);
			const auto* changed = saved.Find(mod, id);
			const bool matches = requested.keycode ?
				changed && changed->keycode == requested.keycode && changed->modifiers == requested.modifiers :
				changed == nullptr;
			if (saved.state != KeybindFileState::kLoaded || !matches)
				throw std::runtime_error("MCM did not save the requested key");
			bool merge = false;
			if (original.contains("keybinds"))
			{
				for (const auto& entry : original["keybinds"])
				{
					const auto owner = entry.at("modName").get<std::string>();
					const auto action = entry.at("id").get<std::string>();
					if (requested.Is(owner, action) || saved.Find(owner, action))
						continue;
					written["keybinds"].push_back(entry);
					merge = true;
				}
			}

			if (merge)
			{
				std::ofstream file(pending, std::ios::binary | std::ios::trunc);
				file.exceptions(std::ios::badbit | std::ios::failbit);
				file << written.dump() << '\n';
				file.close();
				if (!moveFile(pending, path, true))
					throw std::runtime_error("Could not preserve existing keybinds");
			}

			if (!std::filesystem::remove(backup))
				throw std::runtime_error("Could not finish the hotkey save");
			return true;
		}
		catch (...)
		{
			if (backedUp)
			{
				// Leave the backup for a later retry if the live file is locked.
				try
				{
					RestoreBackup(moveFile, path, backup);
				}
				catch (...)
				{
				}
			}

			std::filesystem::remove(pending, ec);
			return false;
		}
	}
}
