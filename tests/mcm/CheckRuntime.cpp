#include <DearModdingUI/MCM/ExternalEvents.h>
#include <DearModdingUI/MCM/ModSettingValueSource.h>
#include <DearModdingUI/MCM/ValueSource.h>

#include "../FakeDiagnosticReporter.h"
#include "../support/MCMTestSupport.h"

#include <algorithm>
#include <string>
#include <tuple>
#include <utility>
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
				const MappedBinding&,
				const Scalar&) override
			{
				++writes;
				return snapshot;
			}

			ValueSnapshot snapshot{ MissingValue{} };
			mutable size_t reads{};
			size_t refreshes{};
			size_t writes{};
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

		[[nodiscard]] MappedPage IdlessInteractiveConditionPage()
		{
			auto result = ParseConfig(R"json({
				"modName":"IdlessConditionRuntimeFixture","content":[
					{"type":"switcher","groupControl":9,
					 "valueOptions":{"sourceType":"ModSettingBool","default":true}},
					{"id":"dependent","type":"text","text":"Dependent",
					 "groupCondition":{"AND":[{"OR":[9]}]}}
				]
			})json", "idless-condition-runtime.json");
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
	}

	void run_mcm_runtime_checks(Runner& runner)
	{
		runner.test("MCM refreshes hidden dependencies once per save or menu revision", [] {
			SnapshotSource source;
			auto active = ConditionPage();
			BindPage(active, source);
			source.PreparePage(active, 1, 1, { true });
			source.PreparePage(active, 1, 1, { true });
			require(source.refreshes == 1, "a hidden controller was skipped or fetched every frame");
			source.PreparePage(active, 2, 1, { true });
			require(source.refreshes == 2, "an open page missed the next save's values");
			source.PreparePage(active, 2, 2, { true });
			source.PreparePage(active, 2, 2, { true });
			require(source.refreshes == 3, "MCM.RefreshMenu did not reread the open page once");
		});

		runner.test("MCM value cache rejects stale and unknown completions", [] {
			ValueCache cache;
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
			const auto reread = cache.BeginRefresh("setting");
			cache.Reset();
			require(std::holds_alternative<PendingValue>(cache.Read("setting")) &&
					!cache.Complete("setting", ReadyValue{ true, reread }) &&
					std::holds_alternative<PendingValue>(cache.Read("setting")),
				"a value from the previous save survived a load");
			require(!cache.Complete("missing", ReadyValue{ true, 0 }) &&
					std::holds_alternative<MissingValue>(cache.Read("missing")),
				"a rejected completion inserted a default ready value");
		});

		runner.test("MCM change events use configured IDs and omit rejected or ID-less writes", [] {
			auto result = ParseConfig(R"json({
				"modName":"Fixture","content":[
					{"id":"iSlot:Settings","type":"switcher","valueOptions":{
						"sourceType":"GlobalValue","sourceForm":"Fixture.esp|1"}},
					{"id":"iStyle","type":"switcher","valueOptions":{
						"sourceType":"PropertyValueBool","sourceForm":"Fixture.esp|1","propertyName":"Style"}},
					{"id":"bPreset:Main","type":"switcher","valueOptions":{"sourceType":"ModSettingBool"}},
					{"id":"bPreset:Main","type":"switcher","valueOptions":{"sourceType":"ModSettingBool"}},
					{"type":"switcher","valueOptions":{
						"sourceType":"GlobalValue","sourceForm":"Fixture.esp|2"}}]
			})json");
			auto& page = result.pages.at(0);
			FakeEvents events;
			SnapshotSource storage;
			storage.snapshot = ReadyValue{ true, 1 };
			CompositeValueSource source{ "Fixture", events };
			source.Add(storage);
			BindPage(page, source);
			for (const auto& row : page.rows)
				if (row.IsControl())
					(void)row.Write(Scalar{ true });
			const std::vector<std::string> expected{
				"Fixture/iSlot:Settings", "Fixture/iStyle",
				"Fixture/bPreset:Main", "Fixture/bPreset:Main" };
			require(events.changes == expected,
				"a listening script missed a change or received a renamed id");

			storage.snapshot = FailedValue{ 2 };
			(void)FirstControl(page).Write(
				Scalar{ true });
			require(events.changes == expected, "a rejected write was announced");
		});

		runner.test("MCM dropdown groups open only at their first option past zero", [] {
			auto result = ParseConfig(R"json({
				"modName":"DropdownGroup","content":[
					{"id":"iMode:Main","type":"dropdown","groupControl":1,"valueOptions":{
						"sourceType":"ModSettingInt","options":["None","Custom","Colored"]}},
					{"id":"dependent","type":"text","text":"Dependent","groupCondition":1}]
			})json");
			auto& page = result.pages.front();
			SnapshotSource source;
			BindPage(page, source);
			for (const auto& [value, visible] : {
					 std::pair{ "0", false }, std::pair{ "1", true }, std::pair{ "2", false } })
			{
				source.snapshot = ReadyValue{ std::string{ value }, 1 };
				require(ViewOf(Dependent(page)).visible == visible,
					std::string{ "wrong visibility for dropdown entry " } + value);
			}
		});

		runner.test("MCM local visibility controllers stay page-local and bypass storage", [] {
			auto page = IdlessInteractiveConditionPage();
			SnapshotSource source;
			source.snapshot = ReadyValue{ true, 3 };
			BindPage(page, source, [] { return McmState{}; });

			const auto& toggle = FirstControl(page);
			const auto& row = toggle;
			require(row.valueRoute == ValueRoute::kLocalUiState &&
					!row.binding &&
					!row.unmappedSource &&
					!std::get<bool>(toggle.Read()) &&
					!ViewOf(Dependent(page)).visible,
				"an idless local controller retained storage or its configured default");

			(void)toggle.Write(Scalar{ true });
			require(std::get<bool>(toggle.Read()) &&
					ViewOf(Dependent(page)).visible,
				"idless local state did not reveal its nested dependent");

			auto otherPage = IdlessInteractiveConditionPage();
			BindPage(otherPage, source);
			require(std::get<bool>(toggle.Read()) &&
					!std::get<bool>(FirstControl(otherPage).Read()) &&
					!ViewOf(Dependent(otherPage)).visible,
				"idless local state leaked across pages");

			(void)toggle.Write(Scalar{ false });
			source.RefreshPage(page);
			require(!ViewOf(Dependent(page)).visible &&
					source.reads == 0 &&
					source.writes == 0 &&
					source.refreshes == 0,
				"idless local state touched storage or failed to collapse");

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
			auto& undeclaredToggle = Controller(undeclared);
			require(ViewOf(undeclaredToggle).operable &&
					!ViewOf(Dependent(undeclared)).visible,
				"an undeclared visibility toggle was not an interactive local controller");
			(void)undeclaredToggle.Write(Scalar{ true });
			undeclaredSource.RefreshPage(undeclared);
			require(ViewOf(Dependent(undeclared)).visible &&
					undeclaredSource.reads == 0 &&
					undeclaredSource.writes == 0 &&
					undeclaredSource.refreshes == 0,
				"an undeclared visibility toggle reached persistent storage");

			auto result = ParseConfig(R"({
				"modName":"LocalOwnership","displayName":"Local ownership","content":[
					{"type":"switcher","groupControl":1,
					 "valueOptions":{"sourceType":"ModSettingBool"}},
					{"type":"spacer","groupCondition":1}
				]
			})");
			require(result.pages.size() == 1 && result.diagnostics.empty(),
				"a descriptorless reference prevented local ownership");
			auto& spacerPage = result.pages.front();
			const auto& spacerRow = FirstControl(spacerPage);
			require(ControlRowCount(spacerPage) == 1 &&
					spacerRow.valueRoute == ValueRoute::kLocalUiState && !spacerRow.binding,
				"the mapper did not assign bindingless local ownership");
			BindPage(spacerPage, source, [] { return McmState{}; });
			auto& spacerToggle = FirstControl(spacerPage);
			require(ViewOf(spacerToggle).operable &&
					!std::get<bool>(spacerToggle.Read()),
				"binding lost local ownership after presentation mapping");
			(void)spacerToggle.Write(Scalar{ true });
			source.RefreshPage(spacerPage);
			require(std::get<bool>(spacerToggle.Read()) &&
					source.reads == 0 && source.writes == 0 && source.refreshes == 0,
				"an explicitly local toggle did not stay independent of storage");
		});

		runner.test("MCM pending, unavailable, and ready conditions update the same page", [] {
			auto page = ConditionPage();
			SnapshotSource source;
			BindPage(page, source);
			const auto& dependent = Dependent(page);
			for (const auto& [snapshot, visible, note] : {
					 std::tuple{ ValueSnapshot{ PendingValue{ 1 } }, false, "dearmodding.mcm.condition.pending" },
					 std::tuple{ ValueSnapshot{ MissingValue{ 2 } }, true, "dearmodding.mcm.condition.unavailable" },
					 std::tuple{ ValueSnapshot{ ReadyValue{ false, 3 } }, false, "" },
					 std::tuple{ ValueSnapshot{ FailedValue{ 4 } }, true, "dearmodding.mcm.condition.unavailable" },
					 std::tuple{ ValueSnapshot{ ReadyValue{ true, 5 } }, true, "" } })
			{
				source.snapshot = snapshot;
				require(ViewOf(dependent).visible == visible,
					"controller state did not update its dependent");
				const auto notes = ResolveNotes(page);
				require(*note ? notes.size() == 1 && notes.front().id == note : notes.empty(),
					"condition transition did not replace or clear its diagnostic");
			}
		});

		runner.test("MCM refused mod setting writes settle failed and discard older refreshes", [] {
			QueuedScheduler scheduler;
			HeldDispatcher dispatcher;
			FakeDiagnosticReporter diagnostics;
			ModSettingValueSource source{
				"Fixture", scheduler, dispatcher, diagnostics
			};
			const auto settle = [&] {
				scheduler.Run();
				source.Pump();
			};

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
					std::holds_alternative<FailedValue>(source.Read(refused)),
				"an undispatchable write did not settle failed");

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
	}
}
