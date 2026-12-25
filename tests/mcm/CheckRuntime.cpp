#include <DearModdingUI/MCM/ExternalEvents.h>
#include <DearModdingUI/MCM/ValueSource.h>

#include "../Harness.h"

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
				const dmui::SettingValue&) override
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

		[[nodiscard]] dmui::SettingDescriptor& Controller(MappedPage& a_page)
		{
			for (auto& group : a_page.settings.groups)
			{
				for (auto& setting : group.settings)
					if (setting.id == "bController:Main")
						return setting;
			}
			throw Failure("missing condition controller row");
		}

		[[nodiscard]] dmui::SettingDescriptor& Dependent(MappedPage& a_page)
		{
			for (auto& group : a_page.settings.groups)
			{
				for (auto& setting : group.settings)
				{
					if (setting.id == "dependent")
						return setting;
				}
			}
			throw Failure("missing dependent condition row");
		}

		[[nodiscard]] dmui::SettingDescriptor& IdlessController(
			MappedPage& a_page)
		{
			return a_page.settings.groups.front().settings.front();
		}
	}

	void run_mcm_runtime_checks(Runner& runner)
	{
		runner.test("MCM refreshes hidden dependencies once per save or menu revision", [] {
			SnapshotSource source;
			auto active = ConditionPage();
			BindPage(active, source);
			source.PreparePage(active, 1, 1, { true, true });
			source.PreparePage(active, 1, 1, { true, true });
			require(source.refreshes == 1, "a hidden controller was skipped or fetched every frame");
			source.PreparePage(active, 2, 1, { true, true });
			require(source.refreshes == 2, "an open page missed the next save's values");
			source.PreparePage(active, 2, 2, { true, true });
			source.PreparePage(active, 2, 2, { true, true });
			require(source.refreshes == 3, "MCM.RefreshMenu did not reread the open page once");
		});

		runner.test("MCM value cache rejects stale and unknown completions", [] {
			ValueCache cache;
			const auto refresh = cache.BeginRefresh("setting");
			const auto written = cache.Store("setting", dmui::SettingValue{ true });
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
			for (auto& setting : page.settings.groups.front().settings)
				(void)setting.binding.set(dmui::SettingValue{ true });
			const std::vector<std::string> expected{
				"Fixture/iSlot:Settings", "Fixture/iStyle",
				"Fixture/bPreset:Main", "Fixture/bPreset:Main" };
			require(events.changes == expected,
				"a listening script missed a change or received a renamed id");

			storage.snapshot = FailedValue{ 2 };
			(void)page.settings.groups.front().settings.front().binding.set(
				dmui::SettingValue{ true });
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
				require(Dependent(page).isVisible() == visible,
					std::string{ "wrong visibility for dropdown entry " } + value);
			}
		});

		runner.test("MCM local visibility controllers stay page-local and bypass storage", [] {
			auto page = IdlessInteractiveConditionPage();
			SnapshotSource source;
			source.snapshot = ReadyValue{ true, 3 };
			BindPage(page, source, [] { return McmState{}; });
			page.settings.prepareView(page.settings);

			auto& toggle = IdlessController(page);
			const auto& row = page.rows.front();
			require(row.valueRoute == ValueRoute::kLocalUiState &&
					!row.binding &&
					!row.unmappedSource &&
					toggle.binding.get &&
					!std::get<bool>(toggle.binding.get()) &&
					!toggle.showReset &&
					Dependent(page).isVisible &&
					!Dependent(page).isVisible(),
				"an idless local controller retained storage or its configured default");

			(void)toggle.binding.set(dmui::SettingValue{ true });
			require(std::get<bool>(toggle.binding.get()) &&
					Dependent(page).isVisible(),
				"idless local state did not reveal its nested dependent");

			auto otherPage = IdlessInteractiveConditionPage();
			BindPage(otherPage, source);
			otherPage.settings.prepareView(otherPage.settings);
			page.settings.prepareView(page.settings);
			require(std::get<bool>(toggle.binding.get()) &&
					!std::get<bool>(IdlessController(otherPage).binding.get()) &&
					!Dependent(otherPage).isVisible(),
				"idless local state leaked across pages");

			(void)toggle.binding.set(dmui::SettingValue{ false });
			source.RefreshPage(page, { true, true });
			require(!Dependent(page).isVisible() &&
					source.reads == 0 &&
					source.writes == 0 &&
					source.refreshes == 0 &&
					!row.writeValue,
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
			undeclared.settings.prepareView(undeclared.settings);
			auto& undeclaredToggle = Controller(undeclared);
			require(undeclaredToggle.isEnabled && undeclaredToggle.isEnabled() &&
					!Dependent(undeclared).isVisible(),
				"an undeclared visibility toggle was not an interactive local controller");
			(void)undeclaredToggle.binding.set(dmui::SettingValue{ true });
			undeclaredSource.RefreshPage(undeclared, { true, true });
			require(Dependent(undeclared).isVisible() &&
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
			const auto& spacerRow = spacerPage.rows.at(0);
			require(spacerPage.rows.size() == 1 &&
					spacerRow.valueRoute == ValueRoute::kLocalUiState && !spacerRow.binding,
				"the mapper did not assign bindingless local ownership");
			BindPage(spacerPage, source, [] { return McmState{}; });
			auto& spacerToggle = IdlessController(spacerPage);
			require(spacerToggle.isEnabled && spacerToggle.isEnabled() &&
					!std::get<bool>(spacerToggle.binding.get()),
				"binding lost local ownership after presentation mapping");
			(void)spacerToggle.binding.set(dmui::SettingValue{ true });
			source.RefreshPage(spacerPage, { true, true });
			require(std::get<bool>(spacerToggle.binding.get()) &&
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
				page.settings.prepareView(page.settings);
				require(dependent.isVisible && dependent.isVisible() == visible,
					"controller state did not update its dependent");
				const auto& notes = page.settings.notes;
				require(*note ? notes.size() == 1 && notes.front().noteId == note : notes.empty(),
					"condition transition did not replace or clear its diagnostic");
			}
		});
	}
}
