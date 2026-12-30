#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/settings/Presets.h>
#include <Platform/settings/GameColors.h>

#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/settings/HostSettingsHealthState.h>
#include <DearModdingUI/settings/HostSettingsPersistence.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/localization/Localization.h>
#include <Support/HealthLog.h>
#include <Support/Revision.h>
#include <Support/Runtime.h>

#include <REX/REX.h>

#include <array>
#include <atomic>
#include <exception>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace DearModdingUI::HostSettings
{
	using namespace std::literals;

	namespace
	{
		constexpr Support::Phrase kSettingsSavedText{ "$DMUI_Settings_SettingsSaved", "Settings saved." };
		constexpr Support::Phrase kEstablishFailed{
			"$DMUI_Config_EstablishFailed",
			"Could not establish host settings: {}. Using defaults; restart after correcting the configuration."
		};
		constexpr Support::Phrase kEstablishFailedUnknown{
			"$DMUI_Config_EstablishFailedUnknown",
			"Could not establish host settings. Using defaults; restart after correcting the configuration."
		};

		std::atomic<bool> s_pageActive{ false };
		std::atomic<uint64_t> s_pageRevision{ 0 };
		std::mutex s_previewMutex;
		std::optional<HostInterfacePreviewSettings> s_preview;
		std::optional<HostInterfaceSettings> s_heldEdit;
		constexpr Support::Phrase kPresetProblems{
			"$DMUI_Preset_Problems",
			"Some preset files have mistakes: {}"
		};
		SubsystemHealth s_presetHealth{
			"dmui.presets",
			{ "$DMUI_Health_SubsystemPresets", "Presets" },
			HostHealthLog(),
			HostSubsystemHealthRegistry()
		};
		std::vector<Preset> s_presets;
		std::once_flag s_loadOnce;
		std::mutex s_settingsMutex;
		HostInterfaceSettings s_settings;
		using OverridesBySlot = std::array<std::map<std::string, std::string>, 2>;
		// What the player set outside the Settings page, saved in the same file.
		struct PlayerState
		{
			OverridesBySlot hotkeyOverrides;
			bool toggleHintShown{ false };
			std::vector<std::string> pinnedPages;
		};
		PlayerState s_player;
		bool s_loaded{ false };
		std::mutex s_configurationHealthMutex;
		HostSettingsHealthState s_configurationHealthState;
		// Covers both Current() and EffectivePreview().
		Support::Revision s_revision;
		std::array<std::atomic<uint32_t>, 2> s_rowAboveSettings{};

		SubsystemHealth s_configurationHealth{
			"dmui.configuration",
			{ "$DMUI_Health_SubsystemConfiguration", "Configuration" },
			HostHealthLog(),
			HostSubsystemHealthRegistry()
		};

		[[nodiscard]] std::filesystem::path ConfigPath()
		{
			return std::filesystem::path{ Support::GetRuntimeDirectory() } /
				L"Data/F4SE/Plugins/DearModdingUI.toml";
		}

		void PublishConfigurationHealth() noexcept
		{
			try
			{
				HealthObservation observation;
				{
					const std::scoped_lock lock{ s_configurationHealthMutex };
					observation = s_configurationHealthState.Observation();
				}
				(void)s_configurationHealth.Observe(
					observation.state,
					observation.reason);
			}
			catch (const std::exception& error)
			{
				REX::WARN(
					"DearModdingUI: configuration health could not be published: {}"sv,
					error.what());
			}
			catch (...)
			{
				REX::WARN(
					"DearModdingUI: configuration health could not be published"sv);
			}
		}

		void RecordSaveFailure(const Support::Message& a_error) noexcept
		{
			try
			{
				{
					const std::scoped_lock lock{ s_configurationHealthMutex };
					s_configurationHealthState.RecordSaveFailure(a_error);
				}
				PublishConfigurationHealth();
			}
			catch (...)
			{
				REX::WARN("DearModdingUI: save failure health could not be retained"sv);
			}
		}

		void RecordSaveSuccess() noexcept
		{
			try
			{
				{
					const std::scoped_lock lock{ s_configurationHealthMutex };
					s_configurationHealthState.RecordSaveSuccess(
						ConfigPath().filename().string());
				}
				PublishConfigurationHealth();
			}
			catch (...)
			{
				REX::WARN("DearModdingUI: save recovery health could not be retained"sv);
			}
		}

		void UpdateMenuToggleChord() noexcept
		{
			const auto chord = ParseMenuToggleChord(s_settings.menuToggleKey).chord;
			Actions::SetReservedChord(chord);
			Actions::SetReservedChord(
				ParseMenuToggleChord(s_settings.menuToggleGamepad, HotkeySlot::kGamepad).chord,
				HotkeySlot::kGamepad);
		}

		void LoadPresetFiles()
		{
			auto loaded = LoadPresets(std::filesystem::path{ Support::GetRuntimeDirectory() } /
				L"Data/F4SE/Plugins/DearModdingUI/Presets");
			s_presets = std::move(loaded.presets);
			if (!loaded.problems.empty())
				(void)s_presetHealth.Observe(HealthState::kDegraded, Support::Message{
					kPresetProblems,
					Support::Message::Join(std::move(loaded.problems), "; ") });
		}

		void EnsureLoaded() noexcept
		{
			std::call_once(s_loadOnce, []() noexcept {
				try
				{
					LoadPresetFiles();
					auto loaded = LoadHostInterfaceSettings(ConfigPath(), s_presets);
					const std::scoped_lock lock{ s_settingsMutex };
					s_settings = std::move(loaded.settings);
					s_player = { { std::move(loaded.hotkeys), std::move(loaded.gamepadHotkeys) },
						loaded.toggleHintShown, std::move(loaded.pinnedPages) };
					s_loaded = loaded.disposition != HostSettingsLoadDisposition::kFailed;
					for (const auto slot : kHotkeySlots)
						Actions::InitializeOverrides(
							s_player.hotkeyOverrides[static_cast<size_t>(slot)], slot);
					UpdateMenuToggleChord();
					s_revision.Advance();
					{
						const std::scoped_lock healthLock{
							s_configurationHealthMutex
						};
						s_configurationHealthState.RecordLoad(
							loaded);
					}
					PublishConfigurationHealth();
					REX::INFO("DearModdingUI: menu toggle key {}"sv,
						s_settings.menuToggleKey);
				}
				catch (const std::exception& error)
				{
					REX::WARN("DearModdingUI: host settings could not be loaded: {}"sv,
						error.what());
					try
					{
						HostSettingsLoadResult failed;
						failed.disposition =
							HostSettingsLoadDisposition::kFailed;
						failed.path = ConfigPath().filename().string();
						failed.detail = Support::Message{ kEstablishFailed, error.what() };
						{
							const std::scoped_lock lock{
								s_configurationHealthMutex
							};
							s_configurationHealthState.RecordLoad(
								failed);
						}
						PublishConfigurationHealth();
					}
					catch (...)
					{}
				}
				catch (...)
				{
					REX::WARN("DearModdingUI: host settings could not be loaded"sv);
					try
					{
						HostSettingsLoadResult failed;
						failed.disposition =
							HostSettingsLoadDisposition::kFailed;
						failed.path = ConfigPath().filename().string();
						failed.detail = Support::Message{ kEstablishFailedUnknown };
						{
							const std::scoped_lock lock{
								s_configurationHealthMutex
							};
							s_configurationHealthState.RecordLoad(
								failed);
						}
						PublishConfigurationHealth();
					}
					catch (...)
					{}
				}
			});
		}

		[[nodiscard]] bool SaveSettings(
			const HostInterfaceSettings& a_settings,
			const PlayerState& a_player,
			Support::Message& a_error) noexcept
		{
			try
			{
				// Saving over a file that failed to load would discard it.
				if (!s_loaded)
				{
					a_error = Support::Message{ kLoadFailedUnknown, "DearModdingUI.toml" };
					return false;
				}
				auto persisted =
					EncodeNormalizedHostInterfaceSettings(a_settings);
				persisted.hotkeys = a_player.hotkeyOverrides[0];
				persisted.gamepadHotkeys = a_player.hotkeyOverrides[1];
				persisted.toggleHintShown = a_player.toggleHintShown;
				persisted.pinnedPages = a_player.pinnedPages;
				const auto result = PersistHostInterfaceSettings(
					ConfigPath(),
					persisted,
					{},
					EncodeNormalizedHostInterfaceSettings(
						FindPreset(s_presets, a_settings.preset).settings));
				if (!result.saved)
				{
					a_error = result.detail;
					RecordSaveFailure(a_error);
					return false;
				}
				if (result.usedCrossVolumeFallback)
				{
					REX::WARN(
						"DearModdingUI: {} The fallback is copy-and-delete, not an atomic rename."sv,
						result.detail.English());
				}
				else if (result.temporaryCleanupFailed)
				{
					REX::WARN("DearModdingUI: {}"sv, result.detail.English());
				}
				RecordSaveSuccess();
				return true;
			}
			catch (const std::exception& error)
			{
				a_error = Support::Message::Text(error.what());
				RecordSaveFailure(a_error);
				return false;
			}
			catch (...)
			{
				a_error = Support::Message{ kPersistFailedUnknown, "DearModdingUI.toml" };
				RecordSaveFailure(a_error);
				return false;
			}
		}

		[[nodiscard]] bool PersistHotkeyChange(
			HotkeySlot a_slot, std::map<std::string, std::string> a_previous) noexcept
		{
			Support::Message error;
			{
				const std::scoped_lock lock{ s_settingsMutex };
				auto updated = s_player;
				updated.hotkeyOverrides[static_cast<size_t>(a_slot)] = Actions::Overrides(a_slot);
				if (SaveSettings(s_settings, updated, error))
				{
					s_player = std::move(updated);
					return true;
				}
			}
			Actions::InitializeOverrides(std::move(a_previous), a_slot);
			(void)SetHostStatus(DMUI_SEVERITY_ERROR, Localization::Render(error));
			return false;
		}
	}

	void Initialize() noexcept
	{
		EnsureLoaded();
	}

	uint64_t Revision() noexcept
	{
		EnsureLoaded();
		return s_revision.Current();
	}

	const HostInterfaceSettings& Current() noexcept
	{
		thread_local Support::Derived<uint64_t, HostInterfaceSettings> cache;
		return cache.Get(Revision(), []() {
			const std::scoped_lock lock{ s_settingsMutex };
			return s_settings;
		});
	}

	HostInterfacePreviewSettings EffectivePreview() noexcept
	{
		thread_local Support::Derived<uint64_t, HostInterfacePreviewSettings> cache;
		return cache.Get(Revision(), []() noexcept {
			{
				const std::scoped_lock lock{ s_previewMutex };
				if (s_preview)
					return *s_preview;
			}
			const std::scoped_lock lock{ s_settingsMutex };
			return PreviewHostInterfaceSettings(
				s_settings, FindPreset(s_presets, s_settings.preset).look);
		});
	}

	bool Apply(HostInterfaceSettings a_settings) noexcept
	{
		EnsureLoaded();
		a_settings = NormalizeHostInterfaceSettings(std::move(a_settings));
		Support::Message error;
		{
			const std::scoped_lock lock{ s_settingsMutex };
			if (a_settings == s_settings)
			{
				(void)SetHostStatus(
					DMUI_SEVERITY_SUCCESS,
					Localization::Text(kSettingsSavedText));
				return true;
			}
			if (!SaveSettings(a_settings, s_player, error))
			{
				REX::WARN(
					"DearModdingUI: interface settings could not be persisted: {}"sv,
					error.English());
				(void)SetHostStatus(DMUI_SEVERITY_ERROR, Localization::Render(error));
				return false;
			}
			s_settings = std::move(a_settings);
			UpdateMenuToggleChord();
			s_revision.Advance();
		}
		(void)SetHostStatus(
			DMUI_SEVERITY_SUCCESS,
			Localization::Text(kSettingsSavedText));
		return true;
	}

	const std::vector<Preset>& Presets() noexcept
	{
		EnsureLoaded();
		return s_presets;
	}

	HostInterfaceSettings PresetSettings(std::string_view a_preset)
	{
		EnsureLoaded();
		const std::scoped_lock lock{ s_settingsMutex };
		return FindPreset(s_presets, a_preset).settings;
	}

	const Theme::Look& PresetLook(std::string_view a_preset) noexcept
	{
		return FindPreset(Presets(), a_preset).look;
	}

	void RefreshGameColors() noexcept
	{
		EnsureLoaded();
		const std::scoped_lock lock{ s_settingsMutex };
		for (auto& preset : s_presets)
		{
			const auto color = preset.gameAccent ?
				ReadGameColor(*preset.gameAccent) : std::nullopt;
			auto& accent = preset.settings.accentColor;
			if (!color || accent == *color)
				continue;
			if (s_settings.preset == preset.name && s_settings.accentColor == accent)
				s_settings.accentColor = *color;
			accent = *color;
			s_revision.Advance();
		}
	}

	void SetPreview(
		HostInterfacePreviewSettings a_settings,
		uint64_t a_pageRevision) noexcept
	{
		const std::scoped_lock lock{ s_previewMutex };
		if (!s_pageActive.load(std::memory_order_acquire) ||
			s_pageRevision.load(std::memory_order_acquire) !=
				a_pageRevision)
			return;
		if (s_preview == a_settings)
			return;
		s_preview = a_settings;
		s_revision.Advance();
	}

	void HoldEdit(
		std::optional<HostInterfaceSettings> a_settings,
		uint64_t a_pageRevision) noexcept
	{
		const std::scoped_lock lock{ s_previewMutex };
		if (s_pageActive.load(std::memory_order_acquire) &&
			s_pageRevision.load(std::memory_order_acquire) == a_pageRevision)
			s_heldEdit = std::move(a_settings);
	}

	void SetPageActive(bool a_active) noexcept
	{
		if (s_pageActive.load(std::memory_order_acquire) == a_active)
			return;
		std::optional<HostInterfaceSettings> held;
		{
			const std::scoped_lock lock{ s_previewMutex };
			if (!a_active)
			{
				(void)Actions::CancelCapture();
				s_preview.reset();
				held = std::exchange(s_heldEdit, std::nullopt);
				s_pageRevision.fetch_add(1, std::memory_order_release);
				s_revision.Advance();
			}
			s_pageActive.store(a_active, std::memory_order_release);
		}
		if (held)
			(void)Apply(std::move(*held));
	}

	void ReportRowAboveSettings(StartMenu a_menu, uint32_t a_row) noexcept
	{
		s_rowAboveSettings[static_cast<uint32_t>(a_menu)].store(a_row, std::memory_order_release);
	}

	std::optional<uint32_t> RowAboveSettings(StartMenu a_menu) noexcept
	{
		const auto row = s_rowAboveSettings[static_cast<uint32_t>(a_menu)].load(std::memory_order_acquire);
		return row ? std::optional{ row } : std::nullopt;
	}

	uint64_t PageRevision() noexcept
	{
		return s_pageRevision.load(std::memory_order_acquire);
	}

	bool ClaimToggleHint() noexcept
	{
		EnsureLoaded();
		Support::Message error;
		{
			const std::scoped_lock lock{ s_settingsMutex };
			if (s_player.toggleHintShown || !s_loaded)
				return false;
			s_player.toggleHintShown = true;
			if (SaveSettings(s_settings, s_player, error))
				return true;
		}
		REX::WARN("DearModdingUI: toggle hint state could not be persisted: {}"sv, error.English());
		return true;
	}

	const std::vector<std::string>& PinnedPages() noexcept
	{
		thread_local Support::Derived<uint64_t, std::vector<std::string>> cache;
		return cache.Get(Revision(), []() {
			const std::scoped_lock lock{ s_settingsMutex };
			return s_player.pinnedPages;
		});
	}

	void SetPagePinned(std::string_view a_key, bool a_pinned) noexcept
	{
		EnsureLoaded();
		Support::Message error;
		{
			const std::scoped_lock lock{ s_settingsMutex };
			auto updated = s_player;
			std::erase(updated.pinnedPages, a_key);
			if (a_pinned)
				updated.pinnedPages.emplace_back(a_key);
			if (SaveSettings(s_settings, updated, error))
			{
				s_player = std::move(updated);
				s_revision.Advance();
				return;
			}
		}
		(void)SetHostStatus(DMUI_SEVERITY_ERROR, Localization::Render(error));
	}

	bool SetHotkeyOverride(
		std::string_view a_id,
		std::string_view a_chord, HotkeySlot a_slot) noexcept
	{
		EnsureLoaded();
		auto previous = Actions::Overrides(a_slot);
		const auto result = Actions::SetOverride(a_id, a_chord, a_slot);
		if (result != DMUI_RESULT_OK)
			return false;
		return PersistHotkeyChange(a_slot, std::move(previous));
	}

	bool RemoveHotkeyOverride(std::string_view a_id, HotkeySlot a_slot) noexcept
	{
		EnsureLoaded();
		auto previous = Actions::Overrides(a_slot);
		if (!Actions::RemoveOverride(a_id, a_slot))
			return false;
		return PersistHotkeyChange(a_slot, std::move(previous));
	}
}
