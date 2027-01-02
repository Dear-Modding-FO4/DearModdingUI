#pragma once

#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/settings/Presets.h>
#include <Support/Message.h>

#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace DearModdingUI
{
	enum class HostSettingsLoadDisposition
	{
		kMissing,
		kLoaded,
		kCorrected,
		kFailed
	};

	struct HostSettingsLoadResult
	{
		HostInterfaceSettings settings;
		std::map<std::string, std::string> hotkeys;
		std::map<std::string, std::string> gamepadHotkeys;
		std::vector<std::string> pinnedPages;
		bool toggleHintShown{ false };
		HostSettingsLoadDisposition disposition{
			HostSettingsLoadDisposition::kMissing
		};
		std::string path;
		Support::Message detail;
		std::vector<Support::Message> corrections;
	};

	[[nodiscard]] HostSettingsLoadResult LoadHostInterfaceSettings(
		const std::filesystem::path& a_path,
		std::span<const Preset> a_presets = {});

	using HostSettingsMoveFile = bool (*)(
		void* a_context,
		const std::filesystem::path& a_source,
		const std::filesystem::path& a_destination,
		uint32_t a_flags,
		uint32_t& a_nativeError) noexcept;

	struct HostSettingsPersistenceOperations
	{
		void* context{ nullptr };
		HostSettingsMoveFile moveFile{ nullptr };
	};

	struct HostSettingsSaveResult
	{
		bool saved{ false };
		bool usedCrossVolumeFallback{ false };
		bool temporaryCleanupFailed{ false };
		uint32_t nativeError{ 0 };
		Support::Message detail;
	};

	inline constexpr Support::Phrase kLoadFailedUnknown{
		"$DMUI_Config_LoadFailedUnknown",
		"Could not load {}. Using defaults; correct or remove the file and restart."
	};
	// Also used when a save throws before the persister can describe it.
	inline constexpr Support::Phrase kPersistFailedUnknown{
		"$DMUI_Config_PersistFailedUnknown",
		"Persisting {} failed for an unknown reason."
	};

	[[nodiscard]] std::string DescribeWindowsError(uint32_t a_error);

	[[nodiscard]] HostSettingsSaveResult PersistHostInterfaceSettings(
		const std::filesystem::path& a_path,
		const PersistedHostInterfaceSettings& a_settings,
		HostSettingsPersistenceOperations a_operations = {},
		const PersistedHostInterfaceSettings& a_preset = {});

}
