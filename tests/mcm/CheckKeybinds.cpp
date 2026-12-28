#include <DearModdingUI/MCM/Keybinds.h>
#include <Platform/files/FileMove.h>
#include <Platform/input/EngineKeys.h>

#include "../Harness.h"
#include "../support/MCMTestSupport.h"
#include "../FakeDiagnosticReporter.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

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
				"content":[
					{"id":"keyPlain","type":"hotkey","text":"Plain"}
				]
			})json", "keybind-test-config.json");
		}
	}

	void run_mcm_keybind_checks(Runner& runner)
	{
		runner.test("Clearing the last loaded MCM hotkey preserves disabled mods' bindings",
			[]
			{
				const auto path = support::mcm::TemporaryConfigPath("mcm-preserve-bindings");
				std::ofstream(path) << R"({"version":1,"keybinds":[
				{"modName":"AbsentMod","id":"other","keycode":117,"modifiers":3},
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
							saved.bindings.front().keycode == 117 &&
							saved.bindings.front().modifiers == 3,
					"MCM dropped an unrelated saved keybind");
			});

		runner.test("A failed native hotkey save restores the original and permits a retry",
			[]
			{
				const auto path = support::mcm::TemporaryConfigPath("recover-bindings");
				const auto backup = std::filesystem::path(path).concat(L".dmui-backup");
				const auto original =
					R"({"version":1,"keybinds":[{"modName":"Other","id":"A","keycode":21,"modifiers":0}]})";
				std::ofstream(path, std::ios::binary) << original;
				const auto restored = [&] {
					std::ifstream file(path, std::ios::binary);
					return std::string{ std::istreambuf_iterator<char>{ file }, {} } == original;
				};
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
					restored() && !std::filesystem::exists(backup),
					"failed save did not restore the original file");
				std::filesystem::rename(path, backup);
				std::ofstream(path) << "{";
				require(RecoverUserKeybinds(MoveWithWriteThrough, path) && restored(),
					"interrupted save did not restore the original file");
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

		runner.test("MCM distinguishes malformed definitions and bindings from an unbound key", [] {
			const auto malformed = ParseKeybindDefinitions("{not json");
			const auto bindings = ParseUserKeybinds(R"({"keybinds":[
				{"keycode":"A","modifiers":0,"modName":"MyMod","id":"keyPlain"}
			]})");
			const auto definitions = ParseKeybindDefinitions(
				R"({"modName":"MyMod","keybinds":[{"id":"keyPlain"}]})");
			const auto absent = LoadUserKeybinds(support::mcm::TemporaryConfigPath("no-user-keybinds"));
			require(malformed.state == KeybindFileState::kMalformed &&
					bindings.state == KeybindFileState::kMalformed,
				"malformed definition or user JSON was accepted");
			require(absent.state == KeybindFileState::kMissing,
				"an absent user keybind file was treated as malformed");
			const auto reason = [](const KeybindDefinitions& a_definitions, const UserKeybinds& a_bindings) {
				auto result = MakeHotkeyConfig();
				auto& page = result.pages.at(0);
				ApplyKeybinds(page, a_definitions, a_bindings, diagnostics, DearModdingUI::EngineKeys::Label);
				return support::mcm::RowNamed(page, "keyPlain").keybindInertState.value().governingReason;
			};
			require(reason(malformed, absent) == InertReason::kKeybindDefinitionsInvalid &&
					reason(definitions, bindings) == InertReason::kKeybindBindingsInvalid &&
					reason(definitions, absent) == InertReason::kKeybindUnbound,
				"malformed definitions, malformed bindings, and missing bindings looked alike");
		});
	}
}
