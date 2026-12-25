#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/TaskScheduler.h>
#include <DearModdingUI/MCM/ValueSource.h>
#include <DearModdingUI/MCM/Win32FileListingAdapter.h>

#include "../Harness.h"

#include <Support/Utf8.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vmm_tests
{
	namespace
	{
		using namespace DearModdingUI::MCM;

		constexpr std::string_view kFileConfig = R"json({
			"modName":"FileChoices",
			"content":[
				{"id":"sPreset:Files","type":"dropdownFiles",
				 "text":"Preset","help":"Choose a preset.",
				 "valueOptions":{
					"sourceType":"ModSettingString",
					"path":"Data/Interface/Presets",
					"mask":"*.xml"
				 },
				 "action":{
					"type":"CallGlobalFunction",
					"script":"Fixture",
					"function":"Changed",
					"params":["{value}"]
				 }}
			]
		})json";

		[[nodiscard]] dmui::SettingDescriptor& Descriptor(MappedPage& a_page)
		{
			return a_page.settings.groups.front().settings.front();
		}

		[[nodiscard]] const dmui::ChoiceSettingControl& Choices(
			const MappedPage& a_page)
		{
			return std::get<dmui::ChoiceSettingControl>(
				a_page.settings.groups.front().settings.front().control);
		}

		class FakeFiles final : public FileListingAdapter
		{
		public:
			[[nodiscard]] FileListingResult List(
				std::string_view,
				std::string_view) override
			{
				++calls;
				if (onList)
					std::exchange(onList, {})();
				if (results.empty())
					return std::unexpected("unexpected listing request");
				auto result = std::move(results.front());
				results.pop_front();
				return result;
			}

			std::deque<FileListingResult> results;
			std::function<void()> onList;
			size_t calls{};
		};

		class QueuedScheduler final : public TaskScheduler
		{
		public:
			void Schedule(std::function<void()> a_work) override
			{
				a_work();
			}

			void ScheduleUi(std::function<void()> a_work) override
			{
				a_work();
			}

			void ScheduleBackground(std::function<void()> a_work) override
			{
				background.push_back(std::move(a_work));
			}

			void RunBackground()
			{
				while (!background.empty())
				{
					auto work = std::move(background.front());
					background.pop_front();
					work();
				}
			}

			std::deque<std::function<void()>> background;
		};

		class FakeDiagnostics final : public DiagnosticReporter
		{
		public:
			void Report(Diagnostic) noexcept override {}

			void ReportTransient(Diagnostic a_diagnostic) noexcept override
			{
				transient.push_back(std::move(a_diagnostic));
			}

			std::vector<Diagnostic> transient;
		};

		class StringSource final : public ValueSource
		{
		public:
			[[nodiscard]] bool Supports(
				SourceFamily a_family) const noexcept override
			{
				return a_family == SourceFamily::kModSetting;
			}

			[[nodiscard]] ValueSnapshot Read(
				const MappedBinding& a_binding) const override
			{
				const auto found = values.find(a_binding.descriptorId);
				return found == values.end() ?
					ValueSnapshot{ MissingValue{ generation } } :
					ValueSnapshot{ ReadyValue{ found->second, generation } };
			}

			[[nodiscard]] uint64_t Refresh(const MappedBinding&) override
			{
				return ++generation;
			}

			[[nodiscard]] ValueSnapshot Write(
				const MappedBinding& a_binding,
				const dmui::SettingValue& a_value) override
			{
				++writes;
				values.insert_or_assign(a_binding.descriptorId, a_value);
				++generation;
				return ReadyValue{ a_value, generation };
			}

			std::unordered_map<std::string, dmui::SettingValue> values;
			size_t writes{};
			uint64_t generation{};
		};

		class CaptureAction final : public ActionExecutor
		{
		public:
			[[nodiscard]] std::optional<std::string> UnsupportedReason(
				const Action&) const noexcept override
			{
				return std::nullopt;
			}

			void Execute(
				ActionInvocation a_invocation,
				ActionCompletion a_completion) override
			{
				values.push_back(std::move(a_invocation.value));
				a_completion({ ActionExecutionStatus::kSucceeded, {} });
			}

			std::vector<std::optional<dmui::SettingValue>> values;
		};

		struct TemporaryDirectory
		{
			std::filesystem::path oldPath{ std::filesystem::current_path() };
			std::filesystem::path root;

			TemporaryDirectory()
			{
				const auto nonce = std::chrono::steady_clock::now()
					.time_since_epoch()
					.count();
				root = std::filesystem::temp_directory_path() /
					("dmui-file-choices-" + std::to_string(nonce));
				std::filesystem::create_directories(root);
				std::filesystem::current_path(root);
			}

			~TemporaryDirectory()
			{
				std::error_code error;
				std::filesystem::current_path(oldPath, error);
				std::filesystem::remove_all(root, error);
			}
		};

		void CreateFile(const std::filesystem::path& a_path)
		{
			std::ofstream stream{ a_path, std::ios::binary };
			stream << "fixture";
		}
	}

	void run_mcm_file_choice_checks(Runner& runner)
	{
		runner.test(
			"MCM dropdownFiles scans off the draw path and recovers after a failed scan",
			[] {
				auto result = ParseConfig(kFileConfig, "file-config.json");
				auto page = std::move(result.pages.front());
				FakeFiles files;
				files.results.push_back(std::vector<std::string>{ "Alpha.xml" });
				files.results.push_back(std::unexpected("access denied"));
				files.results.push_back(std::vector<std::string>{ "Gamma.xml" });
				FakeDiagnostics diagnostics;
				QueuedScheduler scheduler;
				StringSource source;
				source.values.emplace(
					"sPreset:Files",
					std::string{ "Removed.xml" });
				auto controller = AttachFileChoices(
					page,
					files,
					scheduler,
					diagnostics,
					"file-config.json");
				BindPage(page, source);

				page.settings.prepareView(page.settings);
				page.settings.prepareView(page.settings);
				require(files.calls == 0,
					"prepareView performed filesystem IO");

				controller.Refresh();
				require(files.calls == 0 && scheduler.background.size() == 1,
					"lifecycle refresh listed files on the calling thread");
				scheduler.RunBackground();
				page.settings.prepareView(page.settings);
				auto& setting = Descriptor(page);
				require(files.calls == 1 && Choices(page).options.at(1).value == "Alpha.xml" &&
						setting.isEnabled && setting.isEnabled() &&
						std::get<std::string>(setting.binding.get()) ==
							"Removed.xml" &&
						!dmui::IsSettingDefault(
							setting,
							setting.binding.get()) &&
						source.writes == 0,
					"unknown storage was not retained as an ordinary dirty value");

				controller.Refresh();
				scheduler.RunBackground();
				page.settings.prepareView(page.settings);
				require(!setting.isEnabled() && diagnostics.transient.size() == 1,
					"listing failure did not disable and explain the row");
				controller.Refresh();
				scheduler.RunBackground();
				page.settings.prepareView(page.settings);
				require(setting.isEnabled() &&
						Choices(page).options.size() == 2 &&
						Choices(page).options[1].value == "Gamma.xml" &&
						std::get<std::string>(setting.binding.get()) == "Removed.xml" &&
						source.writes == 0,
					"a later lifecycle refresh did not recover the file row");
			});

		runner.test(
			"MCM dropdownFiles coalesces refreshes and rescans after a mid-scan request",
			[] {
				auto result = ParseConfig(kFileConfig, "file-config.json");
				auto page = std::move(result.pages.front());
				FakeFiles files;
				files.results.push_back(std::vector<std::string>{ "Old.xml" });
				files.results.push_back(std::vector<std::string>{ "New.xml" });
				FakeDiagnostics diagnostics;
				QueuedScheduler scheduler;
				StringSource source;
				source.values.emplace("sPreset:Files", std::string{});
				auto controller = AttachFileChoices(
					page,
					files,
					scheduler,
					diagnostics,
					"file-config.json");
				BindPage(page, source);

				controller.Refresh();
				controller.Refresh();
				require(scheduler.background.size() == 1,
					"queued refreshes were not coalesced");
				files.onList = [&controller] { controller.Refresh(); };
				scheduler.RunBackground();
				page.settings.prepareView(page.settings);
				require(files.calls == 2 &&
						scheduler.background.empty() &&
						Choices(page).options.size() == 2 &&
						Choices(page).options[1].value == "New.xml",
					"a refresh requested during a scan was lost or duplicated");

				controller.Refresh();
				require(scheduler.background.size() == 1,
					"a completed scan did not accept a new refresh");
			});

		runner.test(
			"MCM dropdownFiles distinguishes a real None filename from clearing",
			[] {
				auto result = ParseConfig(kFileConfig, "file-config.json");
				auto page = std::move(result.pages.front());
				FakeFiles files;
				files.results.push_back(std::vector<std::string>{ "None" });
				FakeDiagnostics diagnostics;
				QueuedScheduler scheduler;
				StringSource source;
				source.values.emplace(
					"sPreset:Files",
					std::string{ "Removed.xml" });
				CaptureAction actions;
				auto controller = AttachFileChoices(
					page,
					files,
					scheduler,
					diagnostics,
					"file-config.json");
				BindPage(page, source);
				BindActions(page, actions, source, diagnostics);
				controller.Refresh();
				scheduler.RunBackground();
				page.settings.prepareView(page.settings);
				auto& setting = Descriptor(page);
				const auto& options = Choices(page).options;
				require(options.size() == 2 && options[0].value.empty() &&
						options[1].value == "None",
					"the clear option and the real filename did not remain distinct");

				auto effective = setting.binding.set(
					dmui::SettingValue{ std::string{ "None" } });
				require(std::get<std::string>(effective) == "None" &&
						std::get<std::string>(
							source.values.at("sPreset:Files")) == "None" &&
						actions.values.size() == 1 &&
						std::get<std::string>(actions.values.back().value()) == "None",
					"a real filename named None was confused with the sentinel");

				effective = setting.binding.set(
					dmui::SettingValue{ std::string{} });
				require(std::get<std::string>(effective).empty() &&
						std::get<std::string>(
							source.values.at("sPreset:Files")).empty() &&
						actions.values.size() == 2 &&
						std::get<std::string>(actions.values.back().value()).empty() &&
						source.writes == 2,
					"None did not persist and dispatch an empty string");
			});

		runner.test("Win32 MCM file listing preserves Unicode names and rejects embedded NUL paths", [] {
			TemporaryDirectory temporary;
			const auto directory = std::filesystem::path{ "files with spaces" } / "nested";
			std::filesystem::create_directories(directory);
			const auto unicodeName =
				std::string{ "Preset \xE2\x98\x83.xml" };
			CreateFile(directory / DearModdingUI::Support::PathFromUtf8(unicodeName));
			CreateFile(directory / "ignored.txt");

			Win32FileListingAdapter files;
			const auto relative = files.List(
				"files with spaces/nested",
				"*.xml");
			require(relative &&
					std::ranges::contains(*relative, unicodeName) &&
					!std::ranges::contains(*relative, "ignored.txt"),
				"the adapter lost a Unicode filename or ignored the mask");

			auto nulPath = std::string{ "files with spaces/nested" };
			nulPath.push_back('\0');
			nulPath.append("ignored");
			require(!files.List(nulPath, "*.xml"),
				"embedded NUL input reached Win32 as a truncated listing");
		});
	}
}
