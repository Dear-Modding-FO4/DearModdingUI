#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/TaskScheduler.h>
#include <DearModdingUI/MCM/ValueSource.h>
#include <DearModdingUI/MCM/Win32FileListingAdapter.h>

#include "../support/MCMTestSupport.h"

#include <Support/Utf8.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vmm_tests
{
	namespace
	{
		using namespace DearModdingUI::MCM;
		using namespace support::mcm;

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

		[[nodiscard]] const MappedRow& FileRow(const MappedPage& a_page)
		{
			return RowNamed(a_page, "sPreset:Files");
		}

		[[nodiscard]] RowView ViewOf(const MappedRow& a_row)
		{
			return ResolveRow(a_row, DearModdingUI::Support::EnglishCatalog());
		}

		// What the row offers right now.
		[[nodiscard]] std::vector<ChoiceOption> Options(const MappedRow& a_row)
		{
			std::vector<ChoiceOption> options;
			auto generation = (std::numeric_limits<uint64_t>::max)();
			a_row.fileChoiceState->Apply(options, generation);
			return options;
		}

		class FakeFiles final : public FileListingAdapter
		{
		public:
			[[nodiscard]] FileListingResult List(
				std::string_view a_path,
				std::string_view a_mask) override
			{
				++calls;
				lastPath = a_path;
				lastMask = a_mask;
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
			std::string lastPath;
			std::string lastMask;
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
			void Report(Diagnostic a_diagnostic) noexcept override
			{
				persistent.push_back(std::move(a_diagnostic));
			}

			void ReportTransient(Diagnostic a_diagnostic) noexcept override
			{
				transient.push_back(std::move(a_diagnostic));
			}

			std::vector<Diagnostic> persistent;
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
				if (forced)
					return *forced;
				const auto found = values.find(a_binding.rowId);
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
				const Scalar& a_value) override
			{
				++writes;
				values.insert_or_assign(a_binding.rowId, a_value);
				++generation;
				return ReadyValue{ a_value, generation };
			}

			std::unordered_map<std::string, Scalar> values;
			std::optional<ValueSnapshot> forced;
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

			std::vector<std::optional<Scalar>> values;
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
		runner.test("MCM dropdownFiles validates path and string source", [] {
			const auto result = ParseConfig(R"json({
				"modName":"InvalidFiles",
				"content":[
					{"id":"bad","type":"dropdownFiles",
					 "valueOptions":{"sourceType":"ModSettingInt"}}
				]
			})json", "invalid-files.json");
			require(std::ranges::any_of(
						result.diagnostics,
						[](const Diagnostic& a_diagnostic) {
							return a_diagnostic.message.find("non-empty path") !=
								std::string::npos;
						}) &&
					std::ranges::any_of(
						result.diagnostics,
						[](const Diagnostic& a_diagnostic) {
							return a_diagnostic.message.find("string value source") !=
								std::string::npos;
						}) &&
					!RowNamed(result.pages.front(), "bad").binding,
				"invalid dropdownFiles metadata stayed writable");
		});

		runner.test(
			"MCM dropdownFiles refreshes on lifecycle calls without draw-time IO",
			[] {
				auto result = ParseConfig(kFileConfig, "file-config.json");
				auto page = std::move(result.pages.front());
				FakeFiles files;
				files.results.push_back(std::vector<std::string>{
					"Alpha.xml",
					"None",
					"Beta.xml"
				});
				files.results.push_back(std::unexpected("access denied"));
				files.results.push_back(std::unexpected("access denied"));
				files.results.push_back(std::vector<std::string>{
					"Gamma.xml"
				});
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

				for (size_t index = 0; index < 8; ++index)
				{
					(void)ResolveNotes(page);
					(void)ViewOf(FileRow(page));
					(void)Options(FileRow(page));
				}
				require(files.calls == 0,
					"drawing a page performed filesystem IO");

				controller.Refresh();
				require(files.calls == 0 && scheduler.background.size() == 1,
					"lifecycle refresh listed files on the calling thread");
				scheduler.RunBackground();
				const auto options = Options(FileRow(page));
				require(files.calls == 1 &&
						files.lastPath == "Data/Interface/Presets" &&
						files.lastMask == "*.xml" &&
						options.size() == 4 &&
						options[0].value.empty() &&
						options[1].value == "Alpha.xml" &&
						options[2].value == "None" &&
						options[3].value == "Beta.xml",
					"file listing order, names, or None sentinel changed");
				const auto& setting = FileRow(page);
				require(setting.resolveInertState &&
						ViewOf(setting).operable &&
						std::get<std::string>(setting.Read()) ==
							"Removed.xml" &&
						setting.Read() != setting.defaultValue &&
						source.writes == 0,
					"unknown storage was not retained as an ordinary dirty value");

				controller.Refresh();
				scheduler.RunBackground();
				require(!ViewOf(setting).operable &&
						ViewOf(setting).explanation.find(
							"Data/Interface/Presets") != std::string::npos &&
						ViewOf(setting).explanation.find(
							"access denied") != std::string::npos &&
						diagnostics.transient.size() == 1,
					"listing failure did not disable and explain the row");
				controller.Refresh();
				scheduler.RunBackground();
				require(diagnostics.transient.size() == 1,
					"identical listing failures spammed diagnostics");
				controller.Refresh();
				scheduler.RunBackground();
				require(ViewOf(setting).operable &&
						Options(setting).size() == 2 &&
						Options(setting)[1].value == "Gamma.xml",
					"a later lifecycle refresh did not recover the file row");

				files.onList = [] { throw std::runtime_error("adapter failure"); };
				controller.Refresh();
				scheduler.RunBackground();
				require(!ViewOf(setting).operable &&
						diagnostics.transient.back().message.find(
							"adapter failure") != std::string::npos &&
						ViewOf(setting).explanation.find(
							"adapter failure") != std::string::npos,
					"adapter exception did not use the normal listing failure path");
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
				require(files.calls == 2 &&
						scheduler.background.empty() &&
						Options(FileRow(page)).size() == 2 &&
						Options(FileRow(page))[1].value == "New.xml",
					"a refresh requested during a scan was lost or duplicated");

				controller.Refresh();
				require(scheduler.background.size() == 1,
					"a completed scan did not accept a new refresh");
			});

		runner.test(
			"MCM dropdownFiles writes filenames and clears None to empty",
			[] {
				auto result = ParseConfig(kFileConfig, "file-config.json");
				auto page = std::move(result.pages.front());
				FakeFiles files;
				files.results.push_back(std::vector<std::string>{
					"Alpha.xml",
					"None"
				});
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
				const auto& setting = FileRow(page);

				auto effective = setting.Write(
					Scalar{ std::string{ "None" } });
				require(std::get<std::string>(effective) == "None" &&
						std::get<std::string>(
							source.values.at("sPreset:Files")) == "None" &&
						actions.values.size() == 1 &&
						std::get<std::string>(*actions.values.back()) == "None",
					"a real filename named None was confused with the sentinel");

				effective = setting.Write(
					Scalar{ std::string{} });
				require(std::get<std::string>(effective).empty() &&
						std::get<std::string>(
							source.values.at("sPreset:Files")).empty() &&
						actions.values.size() == 2 &&
						std::get<std::string>(*actions.values.back()).empty(),
					"None did not persist and dispatch an empty string");

				source.values.insert_or_assign(
					"sPreset:Files",
					std::string{ "Removed.xml" });
				const auto reset = setting.Write(setting.defaultValue);
				require(std::get<std::string>(reset).empty() &&
						std::get<std::string>(
							source.values.at("sPreset:Files")).empty() &&
						source.writes == 3 &&
						actions.values.size() == 3 &&
						setting.Read() == setting.defaultValue &&
						std::get<std::string>(*actions.values.back()).empty(),
					"reset did not clear unknown storage to an empty string");
			});

		runner.test("Win32 MCM file listing preserves native names and masks", [] {
			TemporaryDirectory temporary;
			const auto directory =
				DearModdingUI::Support::PathFromUtf8("files with spaces") / DearModdingUI::Support::PathFromUtf8("nested");
			std::filesystem::create_directories(directory);
			const auto unicodeName =
				std::string{ "Preset \xE2\x98\x83.xml" };
			CreateFile(directory / DearModdingUI::Support::PathFromUtf8(unicodeName));
			CreateFile(directory / "ExactCase.XML");
			CreateFile(directory / "ignored.txt");
			std::filesystem::create_directories(directory / "Folder.xml");

			Win32FileListingAdapter files;
			auto relative = files.List(
				"files with spaces/nested",
				"*.xml");
			require(relative &&
					std::ranges::contains(*relative, unicodeName) &&
					std::ranges::contains(*relative, "ExactCase.XML") &&
					std::ranges::contains(*relative, "Folder.xml") &&
					!std::ranges::contains(*relative, "ignored.txt"),
				"relative slash paths, Unicode, case, masks, or directories changed");

			auto absoluteText = DearModdingUI::Support::PathToUtf8(directory).value_or(std::string{});
			std::ranges::replace(absoluteText, '/', '\\');
			auto absolute = files.List(absoluteText, "*.XML");
			require(absolute &&
					std::ranges::contains(*absolute, unicodeName) &&
					std::ranges::contains(*absolute, "ExactCase.XML"),
				"absolute backslash paths did not use Win32 mask semantics");

			const auto missing = files.List("missing directory", "*");
			require(missing && missing->empty(),
				"a missing directory was reported as a successful-looking failure");

			const auto emptyPath = files.List("", "*");
			const auto emptyMask = files.List("files with spaces", "");
			require(!emptyPath && !emptyMask,
				"empty path or mask was accepted as a root listing");

			auto nulPath = std::string{ "files with spaces" };
			nulPath.push_back('\0');
			nulPath.append("ignored");
			auto nulMask = std::string{ "*.xml" };
			nulMask.push_back('\0');
			nulMask.append("ignored");
			require(!files.List(nulPath, "*") &&
					!files.List("files with spaces", nulMask),
				"embedded NUL input reached Win32 as a truncated listing");

			const auto malformed = files.List(
				std::string_view{ "\xC3\x28", 2 },
				"*");
			require(!malformed,
				"malformed UTF-8 path was accepted");

			if constexpr (sizeof(size_t) > sizeof(int))
			{
				const char marker = 'x';
				const auto oversized = std::string_view{
					&marker,
					static_cast<size_t>(
						(std::numeric_limits<int>::max)()) +
						1
				};
				require(!files.List(oversized, "*") &&
						!files.List("files with spaces", oversized),
					"oversized path or mask was narrowed to a Win32 int");
			}
		});
	}
}
