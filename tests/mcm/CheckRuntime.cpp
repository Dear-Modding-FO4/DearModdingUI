#include <DearModdingUI/MCM/SettingsIni.h>
#include <DearModdingUI/MCM/ExternalEvents.h>
#include <DearModdingUI/MCM/ModSettingValueSource.h>
#include <DearModdingUI/MCM/TaskScheduler.h>
#include <DearModdingUI/MCM/ValueSource.h>

#include "../FakeDiagnosticReporter.h"
#include "../support/MCMTestSupport.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace vmm_tests
{
	namespace
	{
		using namespace DearModdingUI::MCM;
		using namespace support::mcm;

		class FakeEvents final : public McmEventDispatcher
		{
		public:
			void SettingChanged(
				std::string_view a_modName,
				std::string_view a_controlId) noexcept override
			{
				changes.push_back(
					std::string{ a_modName } + "/" +
					std::string{ a_controlId });
			}

			std::vector<std::string> changes;
		};

		class QueuedScheduler final : public TaskScheduler
		{
		public:
			void Schedule(std::function<void()> a_work) override
			{
				queue.push_back(std::move(a_work));
			}

			void ScheduleUi(std::function<void()> a_work) override
			{
				queue.push_back(std::move(a_work));
			}

			void ScheduleBackground(std::function<void()> a_work) override
			{
				queue.push_back(std::move(a_work));
			}

			void Run()
			{
				while (!queue.empty())
				{
					auto work = std::move(queue.front());
					queue.erase(queue.begin());
					work();
				}
			}

			std::vector<std::function<void()>> queue;
		};

		// Holds each Papyrus completion until the test releases it.
		class HeldDispatcher final : public PapyrusDispatcher
		{
		public:
			[[nodiscard]] bool DispatchStatic(
				std::string_view,
				std::string_view a_function,
				std::span<const PapyrusArgument>,
				const std::optional<Scalar>&,
				PapyrusDispatchCompletion a_completion) override
			{
				functions.emplace_back(a_function);
				if (reject)
					return false;
				held.push_back(std::move(a_completion));
				return true;
			}

			bool reject{};
			std::vector<std::string> functions;
			std::vector<PapyrusDispatchCompletion> held;
		};

		[[nodiscard]] MappedBinding ModSettingFixture(std::string a_key)
		{
			MappedBinding binding;
			binding.rowId = "bOption:Main";
			binding.target = false;
			binding.valueKind = SourceValueKind::kBool;
			binding.rawSourceType = "ModSettingBool";
			binding.source =
				ModSettingBinding{ "Main", "bOption", DeclarationState::kDeclared };
			binding.cacheKey = std::move(a_key);
			return binding;
		}

		class SnapshotSource final : public ValueSource
		{
		public:
			[[nodiscard]] bool Supports(SourceFamily) const noexcept override
			{
				return true;
			}

			[[nodiscard]] ValueSnapshot Read(
				const MappedBinding&) const override
			{
				++reads;
				return snapshot;
			}

			[[nodiscard]] uint64_t Refresh(const MappedBinding&) override
			{
				++refreshes;
				return Generation(snapshot);
			}

			[[nodiscard]] ValueSnapshot Write(
				const MappedBinding& a_binding,
				const Scalar&) override
			{
				++writes;
				NotifyAcceptedModSettingWrite(events, "Fixture", a_binding);
				return snapshot;
			}

			ValueSnapshot snapshot{ MissingValue{} };
			mutable size_t reads{};
			size_t refreshes{};
			size_t writes{};
			FakeEvents events;
		};

		[[nodiscard]] MappedPage ConditionPage()
		{
			auto result = ParseConfig(R"json({
				"modName":"ConditionRuntimeFixture",
				"content":[
					{"id":"bController:Main","type":"hiddenSwitcher","groupControl":1,
					 "valueOptions":{"sourceType":"ModSettingBool","default":false}},
					{"id":"dependent","type":"text","text":"Dependent","groupCondition":1}
				]
			})json", "condition-runtime.json");
			return std::move(result.pages.front());
		}

		[[nodiscard]] MappedPage InteractiveConditionPage()
		{
			auto result = ParseConfig(R"json({
				"modName":"InteractiveConditionRuntimeFixture",
				"content":[
					{"id":"bController:Main","type":"switcher","groupControl":1,
					 "valueOptions":{"sourceType":"ModSettingBool","default":false}},
					{"id":"dependent","type":"text","text":"Dependent","groupCondition":1}
				]
			})json", "interactive-condition-runtime.json");
			return std::move(result.pages.front());
		}

		[[nodiscard]] MappedPage IdlessInteractiveConditionPage(
			std::string_view a_modName = "IdlessConditionRuntimeFixture")
		{
			auto result = ParseConfig(
				std::string{ R"json({"modName":")json" } +
					std::string{ a_modName } +
					R"json(","displayName":"Idless condition","content":[
						{"type":"switcher","groupControl":9,
						 "valueOptions":{"sourceType":"ModSettingBool","default":true}},
						{"id":"dependent","type":"text","text":"Dependent",
						 "groupCondition":{"AND":[{"OR":[9]}]}}
					]})json",
				"idless-condition-runtime.json");
			return std::move(result.pages.front());
		}

		[[nodiscard]] const MappedRow& Controller(const MappedPage& a_page)
		{
			return RowNamed(a_page, "bController:Main");
		}

		[[nodiscard]] const MappedRow& Dependent(const MappedPage& a_page)
		{
			return RowNamed(a_page, "dependent");
		}

		[[nodiscard]] bool HasConditionNote(const MappedPage& a_page)
		{
			return std::ranges::any_of(
				ResolveNotes(a_page),
				[](const PageNote& a_note) {
					return a_note.text.find("condition") != std::string::npos;
				});
		}
	}

	void run_mcm_runtime_checks(Runner& runner)
	{
		runner.test("MCM value cache rejects stale and unknown completions", [] {
			ValueCache cache;
			require(std::holds_alternative<MissingValue>(cache.Read("setting")),
				"a new cache entry was not missing");
			const auto generation = cache.BeginRefresh("setting");
			require(generation == 1 &&
					std::holds_alternative<PendingValue>(cache.Read("setting")),
				"a refresh did not publish its pending generation");
			require(cache.Complete(
						"setting",
						ReadyValue{ true, generation }) &&
					std::get<bool>(
						std::get<ReadyValue>(cache.Read("setting")).value),
				"a matching completion did not become ready");
			const auto refresh = cache.BeginRefresh("setting");
			const auto written = cache.Store("setting", Scalar{ true });
			require(Generation(written.snapshot) > refresh,
				"write did not advance beyond the pending refresh");
			require(!cache.Complete(
						"setting",
						ReadyValue{ false, refresh }),
				"a stale completion was accepted");
			const auto current = std::get<ReadyValue>(cache.Read("setting"));
			require(std::get<bool>(current.value) &&
					current.generation == Generation(written.snapshot),
				"a stale completion replaced the newer write");
			require(!cache.Complete("missing", ReadyValue{ true, 0 }) &&
					std::holds_alternative<MissingValue>(cache.Read("missing")),
				"a rejected completion inserted a default ready value");
		});

		runner.test("MCM failed mod setting writes raise no event and discard older refreshes", [] {
			FakeEvents events;
			QueuedScheduler scheduler;
			HeldDispatcher dispatcher;
			FakeDiagnosticReporter diagnostics;
			ModSettingValueSource source{
				"Fixture", events, scheduler, dispatcher, diagnostics
			};
			const auto settle = [&] {
				scheduler.Run();
				source.Pump();
			};

			// Papyrus refuses the dispatch outright.
			const auto refused = ModSettingFixture("refused");
			dispatcher.reject = true;
			std::optional<ValueWriteResult> refusedResult;
			(void)source.Write(
				refused,
				Scalar{ true },
				[&](ValueWriteResult a_result) {
					refusedResult = std::move(a_result);
				});
			settle();
			require(refusedResult && !*refusedResult &&
					std::holds_alternative<FailedValue>(source.Read(refused)) &&
					events.changes.empty(),
				"an undispatchable write did not settle failed without an event");

			// A refresh that predates the write must not overwrite it.
			dispatcher.reject = false;
			const auto written = ModSettingFixture("written");
			(void)source.Refresh(written);
			scheduler.Run();
			require(dispatcher.held.size() == 1,
				"the refresh was not dispatched");
			std::optional<ValueWriteResult> canceledResult;
			(void)source.Write(
				written,
				Scalar{ true },
				[&](ValueWriteResult a_result) {
					canceledResult = std::move(a_result);
				});
			scheduler.Run();
			require(dispatcher.held.size() == 2,
				"the write was not dispatched");

			dispatcher.held[0](true, Scalar{ false });
			source.Pump();
			const auto snapshot = source.Read(written);
			const auto* current = std::get_if<ReadyValue>(&snapshot);
			require(current && std::get<bool>(current->value),
				"a refresh started before the write replaced the written value");

			// Papyrus accepted the write and then canceled it.
			dispatcher.held[1](false, std::nullopt);
			settle();
			require(canceledResult && !*canceledResult &&
					std::holds_alternative<FailedValue>(source.Read(written)),
				"a canceled write did not settle failed");
		});

		runner.test("MCM idless visibility toggles are bindingless local state", [] {
			auto page = IdlessInteractiveConditionPage();
			SnapshotSource source;
			source.snapshot = ReadyValue{ true, 3 };
			BindPage(page, source, [] { return McmState{}; });

			const auto& toggle = FirstControl(page);
			const auto summary = SummarizeCompatibility(page);
			require(toggle.valueRoute == ValueRoute::kLocalUiState &&
					!toggle.binding &&
					!toggle.unmappedSource &&
					toggle.read &&
					!std::get<bool>(toggle.Read()) &&
					Dependent(page).resolveInertState &&
					!ViewOf(Dependent(page)).visible &&
					summary.localUiStateRows == 1 &&
					summary.bindings == 0 &&
					summary.unknownBindings == 0,
				"an idless local controller retained storage or its configured default");

			(void)toggle.Write(Scalar{ true });
			require(std::get<bool>(toggle.Read()) &&
					ViewOf(Dependent(page)).visible,
				"idless local state did not reveal its nested dependent");

			auto otherPage = IdlessInteractiveConditionPage();
			auto otherMod =
				IdlessInteractiveConditionPage("OtherIdlessFixture");
			BindPage(otherPage, source);
			BindPage(otherMod, source);
			require(std::get<bool>(toggle.Read()) &&
					!std::get<bool>(
						FirstControl(otherPage).Read()) &&
					!ViewOf(Dependent(otherPage)).visible &&
					!std::get<bool>(
						FirstControl(otherMod).Read()) &&
					!ViewOf(Dependent(otherMod)).visible,
				"idless local state leaked across pages or mods");

			(void)toggle.Write(Scalar{ false });
			require(!ViewOf(Dependent(page)).visible &&
					source.reads == 0 &&
					source.writes == 0 &&
					source.refreshes == 0 &&
					source.events.changes.empty(),
				"idless local state touched storage, emitted an event, or failed to collapse");

			auto undeclared = InteractiveConditionPage();
			std::get<ModSettingBinding>(
				std::ranges::find_if(
					undeclared.rows,
					[](const MappedRow& a_row) {
						return a_row.groupControl.has_value();
					})->binding->source).declaration =
						DeclarationState::kUndeclared;
			SnapshotSource undeclaredSource;
			undeclaredSource.snapshot = ReadyValue{ false, 3 };
			BindPage(undeclared, undeclaredSource);
			const auto& undeclaredToggle = Controller(undeclared);
			require(undeclaredToggle.resolveInertState &&
					ViewOf(undeclaredToggle).operable &&
					!ViewOf(Dependent(undeclared)).visible,
				"an undeclared visibility toggle was not an interactive local controller");
			(void)undeclaredToggle.Write(Scalar{ true });
			undeclaredSource.RefreshPage(undeclared, { true, true });
			require(ViewOf(Dependent(undeclared)).visible &&
					undeclaredSource.reads == 0 &&
					undeclaredSource.writes == 0 &&
					undeclaredSource.refreshes == 0 &&
					undeclaredSource.events.changes.empty(),
				"an undeclared visibility toggle reached persistent storage");

			for (const auto* type : { "section", "spacer" })
			{
				auto result = ParseConfig(
					std::string{ R"({
						"modName":"LocalOwnership",
						"displayName":"Local ownership",
						"content":[
							{"type":"switcher","groupControl":1,
							 "valueOptions":{"sourceType":"ModSettingBool"}},
							{"type":")" } + type + R"(","text":"Dependent",
							 "groupCondition":1}
						]
					})");
				require(result.pages.size() == 1 && result.diagnostics.empty(),
					"a descriptorless reference prevented local ownership");
				auto& page = result.pages.front();
				require(ControlRowCount(page) == 1 &&
						FirstControl(page).valueRoute ==
							ValueRoute::kLocalUiState &&
						SummarizeCompatibility(page).localUiStateRows == 1,
					"the mapper did not assign bindingless local ownership");

				SnapshotSource source;
				BindPage(page, source, [] { return McmState{}; });
				const auto& toggle = FirstControl(page);
				require(toggle.read && toggle.writeValue &&
						ViewOf(toggle).operable &&
						!std::get<bool>(toggle.Read()) &&
						SummarizeCompatibility(page).localUiStateRows == 1,
					"binding lost explicit local ownership after presentation mapping");
				(void)toggle.Write(Scalar{ true });
				source.RefreshPage(page, {});
				require(std::get<bool>(toggle.Read()) &&
						source.reads == 0 && source.writes == 0 &&
						source.refreshes == 0 && source.events.changes.empty(),
					"an explicitly local toggle was unbound or reached persistent storage");
			}
		});

		runner.test("MCM missing and failed conditions fail open with diagnostics", [] {
			for (const auto snapshot : std::array<ValueSnapshot, 2>{
					 ValueSnapshot{ MissingValue{ 3 } },
					 ValueSnapshot{ FailedValue{ 4 } } })
			{
				auto page = ConditionPage();
				SnapshotSource source;
				source.snapshot = snapshot;
				BindPage(page, source);

				require(Dependent(page).resolveInertState &&
						ViewOf(Dependent(page)).visible,
					"an unavailable dependency hid its dependent");
				require(HasConditionNote(page),
					"an unavailable dependency produced no page diagnostic");
				require(SummarizeActionableCompatibility(page).empty(),
					"an unavailable snapshot created a permanent startup warning");
			}

			auto pending = ConditionPage();
			SnapshotSource pendingSource;
			pendingSource.snapshot = PendingValue{ 3 };
			BindPage(pending, pendingSource);
			require(Dependent(pending).resolveInertState &&
					!ViewOf(Dependent(pending)).visible &&
					!ResolveNotes(pending).empty() &&
					SummarizeActionableCompatibility(pending).empty(),
				"a pending condition did not hide with a loading indication");

			auto operable = InteractiveConditionPage();
			SnapshotSource operableSource;
			operableSource.snapshot = ReadyValue{ false, 3 };
			BindPage(operable, operableSource);
			require(!ViewOf(Dependent(operable)).visible &&
					!HasConditionNote(operable),
				"an operable false controller failed open");
			operableSource.snapshot = ReadyValue{ true, 4 };
			require(ViewOf(Dependent(operable)).visible,
				"an operable controller stopped reading its real value source");
		});


	}
}
