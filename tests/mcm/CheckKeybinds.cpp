#include <DearModdingUI/MCM/Keybinds.h>
#include <Platform/files/FileMove.h>
#include <Platform/input/EngineKeys.h>

#include "../Harness.h"
#include "../support/MCMTestSupport.h"
#include "../FakeDiagnosticReporter.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace vmm_tests
{
	using DearModdingUI::Files::MoveWithWriteThrough;

	namespace
	{
		FakeDiagnosticReporter diagnostics;

		using namespace DearModdingUI::MCM;

		[[nodiscard]] LoadResult MakeHotkeyConfig()
		{
			return ParseConfig(R"json({
				"modName":"MyMod",
				"displayName":"My Mod",
				"content":[
					{"id":"keyPlain","type":"hotkey","text":"Plain","help":"Plain help"},
					{"id":"keyModified","type":"hotkey","text":"Modified","help":"Modified help"},
					{"id":"keyMissing","type":"hotkey","text":"Missing","help":"Missing help"}
				]
			})json", "keybind-test-config.json");
		}

		[[nodiscard]] dmui::SettingDescriptor& SettingNamed(
			MappedPage& a_page,
			std::string_view a_id)
		{
			for (auto& group : a_page.settings.groups)
				for (auto& setting : group.settings)
					if (setting.id == a_id)
						return setting;
			throw Failure("setting not found");
		}

		[[nodiscard]] MappedRow& RowNamed(
			MappedPage& a_page,
			std::string_view a_id)
		{
			for (auto& row : a_page.rows)
				if (row.id == a_id)
					return row;
			throw Failure("mapped row not found");
		}

		[[nodiscard]] std::string DisplayedValue(
			MappedPage& a_page,
			std::string_view a_id)
		{
			return std::get<std::string>(
				SettingNamed(a_page, a_id).defaultValue);
		}
	}

	void run_mcm_keybind_checks(Runner& runner)
	{
		runner.test("MCM keybind loaders ingest definitions and user bindings", [] {
			const auto root =
				std::filesystem::temp_directory_path() / "dmui-mcm-keybind-loader";
			const auto definitionsPath = root / "Config" / "keybinds.json";
			const auto bindingsPath = root / "Settings" / "Keybinds.json";
			std::filesystem::create_directories(definitionsPath.parent_path());
			std::filesystem::create_directories(bindingsPath.parent_path());
			{
				std::ofstream definitions{ definitionsPath, std::ios::binary };
				definitions << R"({"modName":"PathMod","keybinds":[
					{"id":"keyPlain","desc":"Plain","action":{"type":"SendEvent","event":"Plain"}},
					{"id":"keyModified","desc":"Modified","action":{"type":"RunConsoleCommand","command":"help"}}
				]})";
				std::ofstream bindings{ bindingsPath, std::ios::binary };
				bindings << R"({"version":1,"keybinds":[
					{"keycode":30,"modifiers":0,"modName":"PathMod","id":"keyPlain"},
					{"keycode":37,"modifiers":3,"modName":"PathMod","id":"keyModified"}
				]})";
			}
			const auto definitions = LoadKeybindDefinitions(definitionsPath);
			const auto bindings = LoadUserKeybinds(bindingsPath);
			const auto* modified = bindings.Find("PathMod", "keyModified");
			std::error_code error;
			std::filesystem::remove_all(root, error);
			require(definitions.state == KeybindFileState::kLoaded &&
					definitions.modName == "PathMod" &&
					definitions.Contains("keyPlain") &&
					definitions.Contains("keyModified") &&
					bindings.state == KeybindFileState::kLoaded &&
					modified && modified->keycode == 37 &&
					modified->modifiers == 3,
				"loader paths or parsed keybind content changed");
		});

		runner.test("Clearing the last loaded MCM hotkey preserves disabled mods' bindings",
			[]
			{
				const auto path = support::mcm::TemporaryConfigPath("mcm-preserve-bindings");
				std::ofstream(path) << R"({"version":1,"keybinds":[
				{"modName":"AbsentMod","id":"other","keycode":117,"modifiers":0},
				{"modName":"PhotoMode","id":"startPhotoMode","keycode":87,"modifiers":3}]})";
				const bool ok = CommitUserKeybind(MoveWithWriteThrough, path,
					"PhotoMode",
					"startPhotoMode",
					{0, 0, "PhotoMode", "startPhotoMode"},
					[&]
					{
						std::ofstream(path) << R"({"version":1})";
						return true;
					});
				const auto saved = LoadUserKeybinds(path);
				std::filesystem::remove(path);
				require(ok && saved.bindings.size() == 1 && saved.Find("AbsentMod", "other") &&
							saved.bindings.front().keycode == 117,
					"MCM dropped an unrelated saved keybind");
			});

		runner.test("A failed native hotkey save restores the original and permits a retry",
			[]
			{
				const auto path = support::mcm::TemporaryConfigPath("recover-bindings");
				const auto backup = std::filesystem::path(path).concat(L".dmui-backup");
				const auto original =
					R"({"version":1,"keybinds":[{"modName":"Other","id":"A","keycode":21,"modifiers":0}]})";
				std::ofstream(path) << original;
				const UserKeybind requested{22, 0, "Test", "B"};
				require(!CommitUserKeybind(MoveWithWriteThrough, path,
							"Test",
							"B",
							requested,
							[&]
							{
								std::ofstream(path) << R"({"version":1})";
								return false;
							}),
					"failed native save reported success");
				require(
					LoadUserKeybinds(path).Find("Other", "A") && !std::filesystem::exists(backup),
					"failed save lost the old binding");
				std::filesystem::rename(path, backup);
				std::ofstream(path) << "{";
				require(RecoverUserKeybinds(MoveWithWriteThrough, path) && LoadUserKeybinds(path).Find("Other", "A"),
					"interrupted save did not recover");
				require(
					CommitUserKeybind(MoveWithWriteThrough, path,
						"Test",
						"B",
						requested,
						[&]
						{
							std::ofstream(path)
								<< R"({"version":1,"keybinds":[{"modName":"Test","id":"B","keycode":22,"modifiers":0}]})";
							return true;
						}),
					"retry failed");
				require(LoadUserKeybinds(path).Find("Other", "A"),
					"retry discarded another mod's binding");
				std::filesystem::remove(path);
			});

		runner.test("Malformed saved bindings prevent a native write",
			[]
			{
				const support::mcm::TemporaryFileCleanup file{
					support::mcm::TemporaryConfigPath("invalid-binding")};
				std::ofstream(file.path) << R"({"version":1,"keybinds":[{"id":"missing-fields"}]})";
				bool called = false;
				const bool saved = CommitUserKeybind(MoveWithWriteThrough, file.path,
					"Test",
					"B",
					{22, 0, "Test", "B"},
					[&]
					{
						called = true;
						return true;
					});
				require(!saved && !called &&
							LoadUserKeybinds(file.path).state == KeybindFileState::kMalformed,
					"attempted to overwrite malformed bindings");
			});

		runner.test("The first MCM hotkey save can recover after interruption",
			[]
			{
				const auto path = support::mcm::TemporaryConfigPath("first-binding");
				const auto backup = std::filesystem::path(path).concat(L".dmui-backup");
				const auto snapshot = std::filesystem::path(path).concat(L".test-snapshot");
				const UserKeybind requested{22, 0, "Test", "B"};
				require(!CommitUserKeybind(MoveWithWriteThrough, path,
							"Test",
							"B",
							requested,
							[&]
							{
								std::filesystem::copy_file(backup, snapshot);
								std::ofstream(path) << "{";
								return false;
							}) &&
							!std::filesystem::exists(path),
					"failed first save left a partial file");
				std::filesystem::rename(snapshot, backup);
				std::ofstream(path) << "{";
				require(RecoverUserKeybinds(MoveWithWriteThrough, path) && !std::filesystem::exists(path) &&
							!std::filesystem::exists(backup),
					"first-save interruption prevented recovery");
			});

		runner.test("MCM malformed keybind JSON remains explicit", [] {
			const auto definitions = ParseKeybindDefinitions("{not json");
			const auto bindings = ParseUserKeybinds(R"({"keybinds":[
				{"keycode":"A","modifiers":0,"modName":"MyMod","id":"keyPlain"}
			]})");
			require(definitions.state == KeybindFileState::kMalformed &&
					bindings.state == KeybindFileState::kMalformed,
				"malformed definition or user JSON was accepted");

			auto invalidDefinitions = MakeHotkeyConfig();
			ApplyKeybinds(
				invalidDefinitions.pages.front(),
				definitions,
				{},
				diagnostics,
				DearModdingUI::EngineKeys::Label);
			require(DisplayedValue(
						invalidDefinitions.pages.front(),
						"keyPlain") == "Can't be bound" &&
					RowNamed(invalidDefinitions.pages.front(), "keyPlain")
							.keybindInertState->governingReason ==
						InertReason::kKeybindDefinitionsInvalid,
				"malformed definitions did not remain explicit");

			auto invalidBindings = MakeHotkeyConfig();
			ApplyKeybinds(
				invalidBindings.pages.front(),
				ParseKeybindDefinitions(R"({
					"modName":"MyMod",
					"keybinds":[{"id":"keyPlain"},{"id":"keyModified"},{"id":"keyMissing"}]
				})"),
				bindings,
				diagnostics,
				DearModdingUI::EngineKeys::Label);
			require(DisplayedValue(
						invalidBindings.pages.front(),
						"keyPlain") == "Binding unavailable" &&
					RowNamed(invalidBindings.pages.front(), "keyPlain")
							.keybindInertState->governingReason ==
						InertReason::kKeybindBindingsInvalid,
				"malformed user bindings looked merely unbound");

			const auto missingPath =
				std::filesystem::temp_directory_path() /
				"dmui-mcm-no-user-keybinds.json";
			std::error_code error;
			std::filesystem::remove(missingPath, error);
			const auto absent = LoadUserKeybinds(missingPath);
			require(absent.state == KeybindFileState::kMissing,
				"an absent user keybind file was treated as malformed");
			auto unbound = MakeHotkeyConfig();
			ApplyKeybinds(
				unbound.pages.front(),
				ParseKeybindDefinitions(R"({
					"modName":"MyMod",
					"keybinds":[{"id":"keyPlain"},{"id":"keyModified"},{"id":"keyMissing"}]
				})"),
				absent,
				diagnostics,
				DearModdingUI::EngineKeys::Label);
			require(RowNamed(unbound.pages.front(), "keyPlain")
							.keybindInertState->governingReason ==
						InertReason::kKeybindUnbound,
				"an absent user file stopped meaning unbound");
		});
	}
}
