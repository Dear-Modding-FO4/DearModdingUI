#include "../support/DearModdingUITestSupport.h"

#include <DearModdingUI/presentation/FontCatalog.h>
#include <DearModdingUI/settings/HostSettingsPersistence.h>
#include <DearModdingUI/settings/Presets.h>
#include <Support/Utf8.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <system_error>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using namespace support::host;

	namespace
	{
		struct RemoveTree
		{
			std::filesystem::path path;
			~RemoveTree()
			{
				std::error_code error;
				std::filesystem::remove_all(path, error);
			}
		};
	}

	void run_host_settings_checks(Runner& runner)
	{
		runner.test("host settings and shortcut overrides round trip through TOML", [] {
			const RemoveTree fixture{ ".Build\\Tests\\settings-round-trip" };
			std::filesystem::remove_all(fixture.path);
			std::filesystem::create_directories(fixture.path);
			const auto path = fixture.path / "DearModdingUI.toml";
			std::ofstream(path) << "[Additional]\nsMenuToggleKey = \"F11\"\n";
			const auto legacy = LoadHostInterfaceSettings(path);
			require(legacy.disposition == HostSettingsLoadDisposition::kLoaded && !legacy.toggleHintShown,
				"a legacy file did not start with an unseen hint");

			const HostInterfaceSettings expected{
				.iconColorMode = Theme::IconColorMode::kMonochrome,
				.sidebarLayout = SidebarLayoutKind::TwoPane,
				.accentColor = { 0x00, 0x72, 0xB2 },
				.windowBackgroundOpacity = 0.80f,
				.backgroundBlur = false,
				.backgroundBlurStrength = 0.75f,
				.reduceAnimations = true,
				.uiScale = 1.75f,
				.bodyFontFamily = "Atkinson Hyperlegible",
				.menuToggleKey = "Ctrl+F5",
				.menuToggleGamepad = "none",
				.feedbackPlacement = FieldFeedbackPlacement::kUnderControl,
				.infoColor = { 0x12, 0x34, 0x56 },
				.warningColor = { 0x65, 0x43, 0x21 },
				.errorColor = { 0xAA, 0xBB, 0xCC },
				.fallSoulsMode = true,
				.logoColors = LogoColorMode::kAccent,
				.pauseMenuEntry = PauseMenuEntryMode::kReplace,
				.pauseMenuEntryPosition = 3,
				.mainMenuEntry = true,
				.mainMenuEntryPosition = kMaxMenuEntryPosition,
				.settingsMenuEntry = false,
				.mcmMenus = false
			};
			auto settings = EncodeHostInterfaceSettings(expected);
			settings.hotkeys = { { "example.action", "Ctrl+H" } };
			settings.gamepadHotkeys = { { "example.action", "PadA+PadLB" }, { "removed.action", "none" } };
			settings.pinnedPages = { "removed_mod/page", "example/general" };
			settings.toggleHintShown = true;
			const auto saved = PersistHostInterfaceSettings(path, settings);
			require(saved.saved && !saved.usedCrossVolumeFallback &&
					!std::filesystem::exists(fixture.path / "DearModdingUI.toml.tmp"),
				"normal replacement failed or left temporary data");
			const auto loaded = LoadHostInterfaceSettings(path);
			require(loaded.disposition == HostSettingsLoadDisposition::kLoaded &&
					loaded.settings == expected && loaded.toggleHintShown &&
					loaded.pinnedPages == settings.pinnedPages &&
					loaded.hotkeys == settings.hotkeys && loaded.gamepadHotkeys == settings.gamepadHotkeys,
				"the replacement lost a setting, hint state, or shortcut override");
		});

		runner.test("a preset fills in what the player has not changed", [] {
			const RemoveTree fixture{ ".Build\\Tests\\preset-fixture" };
			std::filesystem::remove_all(fixture.path);
			std::filesystem::create_directories(fixture.path / "Presets");
			std::ofstream(fixture.path / "Presets" / "Amber.toml")
				<< "[Settings]\nsMenuAccentColor = \"#FFB000\"\nfMenuUiScale = 1.25\nsMenuToggleKey = \"F11\"\n"
				<< "[Colors]\nText = { color = \"#000000\", accent = 1.0 }\nNoSuchColor = \"#FFFFFF\"\n";
			std::ofstream(fixture.path / "Presets" / "Broken.toml") << "[Settings";
			auto loaded = LoadPresets(fixture.path / "Presets");
			require(loaded.presets.size() == 2 && loaded.presets[1].name == "Amber" &&
					loaded.problems.size() == 2 &&
					loaded.presets[1].look.palette[ImGuiCol_Text].accent == 1.0f,
				"a broken preset or color was not reported, or took a good preset with it");
			auto& amber = loaded.presets[1];
			require(amber.settings.menuToggleKey == HostInterfaceSettings{}.menuToggleKey,
				"a preset changed a setting that is the player's alone");

			// A file from before presets lists every value, the default ones too.
			const auto path = fixture.path / "DearModdingUI.toml";
			std::ofstream(path) << "[Additional]\nsMenuAccentColor = \"#42FA60\"\nfMenuUiScale = 1.5\n";
			auto settings = LoadHostInterfaceSettings(path, loaded.presets).settings;
			SwitchPreset(settings, loaded.presets[0].settings, amber.settings);
			require(settings.preset == "Amber" && settings.accentColor == amber.settings.accentColor &&
					settings.uiScale == 1.5f,
				"switching kept a default or replaced the player's own value");

			require(PersistHostInterfaceSettings(path, EncodeHostInterfaceSettings(settings), {},
						EncodeHostInterfaceSettings(amber.settings)).saved,
				"the settings with a preset did not save");
			amber.settings.accentColor = { 0x00, 0xFF, 0x00 };
			const auto later = LoadHostInterfaceSettings(path, loaded.presets).settings;
			require(later.accentColor == amber.settings.accentColor && later.uiScale == 1.5f,
				"a preset that changed did not reach the player who uses it");
			require(LoadHostInterfaceSettings(path).settings.preset == kDefaultPresetName,
				"a preset that is gone did not fall back to Default");
		});

		runner.test("settings loader distinguishes malformed files and recovers invalid toggles", [] {
			const RemoveTree fixture{ ".Build\\Tests\\health-config-fixture" };
			std::filesystem::remove_all(fixture.path);
			std::filesystem::create_directories(fixture.path);
			const auto path = fixture.path / "DearModdingUI.toml";
			using Disposition = HostSettingsLoadDisposition;
			require(LoadHostInterfaceSettings(path).disposition == Disposition::kMissing,
				"a missing optional config was not distinguished from failed loading");

			std::ofstream(path) << "[Additional]\nsMenuToggleKey = \"F11\"\n";
			const auto legacy = LoadHostInterfaceSettings(path);
			require(legacy.disposition == Disposition::kLoaded && legacy.settings.menuToggleKey == "F11" &&
					!legacy.settings.fallSoulsMode && legacy.settings.menuToggleGamepad == "PadBack+PadLB+PadRB",
				"a legacy config lost its toggle or used incompatible defaults");

			std::ofstream(path, std::ios::trunc)
				<< "[Additional]\nsMenuToggleKey = \"ctrl+f5\"\nsMenuToggleGamepad = \"none\"\n";
			const auto valid = LoadHostInterfaceSettings(path);
			require(valid.disposition == Disposition::kLoaded && valid.settings.menuToggleKey == "Ctrl+F5" &&
					valid.settings.menuToggleGamepad == "none" &&
					ParseMenuToggleChord(valid.settings.menuToggleKey).chord == HotkeyChord{ 0x3F, kHotkeyModifierControl },
				"a valid config lost its keyboard modifier or explicit gamepad unbind");

			for (const auto invalid : { "Hyper", "none" })
			{
				std::ofstream(path, std::ios::trunc) << "[Additional]\nsMenuToggleKey = \"" << invalid << "\"\n";
				const auto corrected = LoadHostInterfaceSettings(path);
				require(corrected.disposition == Disposition::kCorrected && corrected.settings.menuToggleKey == "End",
					"an invalid keyboard toggle left no usable keyboard binding");
			}
			std::ofstream(path, std::ios::trunc) << "[Additional]\nsMenuToggleGamepad = \"Ctrl+PadA\"\n";
			const auto corrected = LoadHostInterfaceSettings(path);
			require(corrected.disposition == Disposition::kCorrected &&
					corrected.settings.menuToggleGamepad == "PadBack+PadLB+PadRB",
				"an invalid gamepad toggle did not fall back");

			std::ofstream(path, std::ios::trunc) << "[Additional\n";
			require(LoadHostInterfaceSettings(path).disposition == Disposition::kFailed &&
					LoadHostInterfaceSettings(fixture.path).disposition == Disposition::kFailed,
				"malformed TOML or an unreadable config path was treated as loaded");
		});

		runner.test("settings replacement retries error 17 with copy allowed", [] {
			const RemoveTree fixture{ ".Build\\Tests\\settings-replacement" };
			std::filesystem::remove_all(fixture.path);
			std::filesystem::create_directories(fixture.path);
			const auto path = fixture.path / "DearModdingUI.toml";
			std::ofstream(path) << "[Additional]\nsMenuToggleKey = \"Home\"\n";
			PersistedHostInterfaceSettings settings;
			settings.menuToggleKey = "Insert";
			settings.hotkeys = { { "example.action", "Ctrl+H" } };
			settings.gamepadHotkeys = { { "example.action", "PadA+PadLB" } };
			SettingsMoveProbe probe;
			probe.firstError = ERROR_NOT_SAME_DEVICE;
			probe.performSecondMove = true;
			const auto saved = PersistHostInterfaceSettings(path, settings, { &probe, &ProbeSettingsMove });
			require(saved.saved && saved.usedCrossVolumeFallback && probe.calls == 2 &&
					(probe.flags[0] & MOVEFILE_COPY_ALLOWED) == 0 &&
					(probe.flags[1] & MOVEFILE_COPY_ALLOWED) != 0 &&
					!std::filesystem::exists(fixture.path / "DearModdingUI.toml.tmp"),
				"error 17 did not trigger scoped copy fallback and cleanup");
			const auto loaded = LoadHostInterfaceSettings(path);
			require(loaded.disposition == HostSettingsLoadDisposition::kLoaded &&
					loaded.settings == DecodeHostInterfaceSettings(settings) &&
					loaded.hotkeys == settings.hotkeys && loaded.gamepadHotkeys == settings.gamepadHotkeys,
				"the fallback did not install the serialized settings");
		});

		runner.test("failed settings replacement and temporary open preserve original bytes", [] {
			const RemoveTree fixture{ ".Build\\Tests\\settings-save-failure" };
			std::filesystem::remove_all(fixture.path);
			std::filesystem::create_directories(fixture.path);
			const auto path = fixture.path / "DearModdingUI.toml";
			const auto temporary = fixture.path / "DearModdingUI.toml.tmp";
			const std::string original{ "[Additional]\nsMenuToggleKey = \"Home\"\nbMenuFallSoulsMode = true\n" };
			std::ofstream(path, std::ios::binary) << original;
			const auto unchanged = [&] {
				std::ifstream input{ path, std::ios::binary };
				return std::string{ std::istreambuf_iterator<char>{ input },
					std::istreambuf_iterator<char>{} } == original;
			};
			PersistedHostInterfaceSettings settings;
			settings.menuToggleKey = "Insert";
			for (const auto firstError : { ERROR_ACCESS_DENIED, ERROR_NOT_SAME_DEVICE })
			{
				SettingsMoveProbe probe;
				probe.firstError = firstError;
				const auto saved = PersistHostInterfaceSettings(path, settings, { &probe, &ProbeSettingsMove });
				const auto retried = firstError == ERROR_NOT_SAME_DEVICE;
				require(!saved.saved && saved.nativeError == ERROR_ACCESS_DENIED &&
						saved.usedCrossVolumeFallback == retried && probe.calls == (retried ? 2 : 1) &&
						(probe.flags[0] & MOVEFILE_COPY_ALLOWED) == 0 &&
						(!retried || (probe.flags[1] & MOVEFILE_COPY_ALLOWED) != 0) &&
						!std::filesystem::exists(temporary) && unchanged(),
					"failed replacement changed the original bytes or mishandled fallback or cleanup");
			}

			std::filesystem::create_directory(temporary);
			const auto saved = PersistHostInterfaceSettings(path, settings);
			require(!saved.saved && saved.nativeError != ERROR_SUCCESS &&
					!saved.usedCrossVolumeFallback && std::filesystem::is_directory(temporary) && unchanged(),
				"a blocked temporary open changed the original file or hid the native error");
		});

		runner.test("host settings bound unsafe render values and menu positions", [] {
			PersistedHostInterfaceSettings settings;
			settings.windowBackgroundOpacity = -5.0f;
			settings.backgroundBlurStrength = std::numeric_limits<float>::infinity();
			settings.uiScale = 99.0f;
			settings.pauseMenuEntryPosition = 99;
			settings.mainMenuEntryPosition = -4;
			const auto decoded = DecodeHostInterfaceSettings(settings);
			require(decoded.windowBackgroundOpacity == kMinWindowBackgroundOpacity &&
					decoded.backgroundBlurStrength == kDefaultBackgroundBlurStrength &&
					decoded.uiScale == Theme::kMaxUserScale,
				"unsafe rendering values escaped normalization");
			require(decoded.pauseMenuEntryPosition == kMaxMenuEntryPosition && decoded.mainMenuEntryPosition == 1,
				"a start-menu position escaped normalization");
		});

		runner.test("font families keep non-ANSI names as UTF-8", [] {
			const std::string family{
				"\xE6\x97\xA5\xE6\x9C\xAC-" "\xD0\xA8\xD1\x80\xD0\xB8\xD1\x84\xD1\x82"
			};
			const RemoveTree fixture{ ".Build\\Tests\\FontCatalogUtf8" };
			std::filesystem::remove_all(fixture.path);
			const auto folder = fixture.path / Support::PathFromUtf8(family);
			std::filesystem::create_directories(folder);
			std::ofstream(folder / Support::PathFromUtf8(family + "-Regular.ttf")).put('\0');

			const auto families = FontCatalog::Enumerate(fixture.path);
			require(families.size() == 1 && families.front().name == family &&
					families.front().regularFile == family + "/" + family + "-Regular.ttf",
				"non-ANSI font names were not enumerated as UTF-8");
			require(std::filesystem::exists(fixture.path / Support::PathFromUtf8(families.front().regularFile)),
				"UTF-8 font file path did not resolve back to the file");
		});
	}
}
