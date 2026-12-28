#include <DearModdingUI/MCM/ValueSource.h>

#include "../support/MCMTestSupport.h"

#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

namespace vmm_tests
{
	namespace
	{
		using namespace DearModdingUI::MCM;

		class FakeValueSource final : public ValueSource
		{
		public:
			[[nodiscard]] bool Supports(SourceFamily) const noexcept override
			{
				return true;
			}

			[[nodiscard]] ValueSnapshot Read(const MappedBinding& a_binding) const override
			{
				const auto entry = values.find(a_binding.descriptorId);
				return entry == values.end() ?
					ValueSnapshot{ MissingValue{ generation } } :
					ValueSnapshot{ ReadyValue{ entry->second, generation } };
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
				return ReadyValue{ a_value, ++generation };
			}

			std::unordered_map<std::string, dmui::SettingValue> values;
			size_t writes{};
			uint64_t generation{};
		};
	}

	void run_mcm_binding_checks(Runner& runner)
	{
		using namespace DearModdingUI::MCM;
		using support::mcm::SettingNamed;

		runner.test("MCM mistyped source values disable the row without breaking its getter", [] {
			auto result = ParseConfig(R"({"modName":"BindingExample","content":[
				{"id":"switch","type":"switcher","valueOptions":{"sourceType":"GlobalValue",
				 "sourceForm":"ExampleCore.esp|800","default":false}}]})");
			auto& page = result.pages.at(0);
			FakeValueSource source;
			source.values.emplace("switch", std::string{ "not a bool" });
			BindPage(page, source);

			const auto& setting = SettingNamed(page, "switch");
			require(!std::get<bool>(setting.binding.get()) &&
					setting.isEnabled && !setting.isEnabled(),
				"a mistyped source value left the row operable or broke its getter");
		});

		runner.test("MCM sliders clamp before zero-anchored Math.round snapping", [] {
			auto result = ParseConfig(R"json({
				"modName":"SliderNormalization",
				"content":[
					{"id":"positive","type":"slider","valueOptions":{
						"sourceType":"GlobalValueFloat","sourceForm":"Fixture.esp|1",
						"min":0.1,"max":0.9,"step":0.2}},
					{"id":"upperBoundary","type":"slider","valueOptions":{
						"sourceType":"GlobalValueInt","sourceForm":"Fixture.esp|3",
						"min":-9223372036854775808,"max":9223372036854774784,"step":2048}},
					{"id":"lowerBoundary","type":"slider","valueOptions":{
						"sourceType":"GlobalValueInt","sourceForm":"Fixture.esp|4",
						"min":-9223372036854775808,"max":0,"step":3}},
					{"id":"halfStep","type":"slider","valueOptions":{
						"sourceType":"GlobalValueInt","sourceForm":"Fixture.esp|5",
						"min":-10,"max":10,"step":2}}
				]
			})json", "slider-normalization.json");
			auto& page = result.pages.at(0);
			FakeValueSource source;
			source.values = {
				{ "positive", 0.5 },
				{ "upperBoundary", int64_t{ 0 } },
				{ "lowerBoundary", int64_t{ 0 } },
				{ "halfStep", int64_t{ 0 } }
			};
			BindPage(page, source);
			const auto write = [&](std::string_view a_id, dmui::SettingValue a_value) {
				return SettingNamed(page, a_id).binding.set(std::move(a_value));
			};

			require(std::abs(std::get<double>(write("positive", -1.0)) - 0.2) < 1e-9,
				"slider snapped before clamping to its non-grid minimum");
			require(std::abs(std::get<double>(write("positive", 0.5)) - 0.6) < 1e-9,
				"slider quantization was not anchored at zero");
			require(std::get<int64_t>(write("halfStep", int64_t{ -5 })) == -4,
				"negative integer half-step stopped rounding toward positive infinity");

			const auto maximum = (std::numeric_limits<int64_t>::max)();
			const auto minimum = (std::numeric_limits<int64_t>::min)();
			require(std::get<int64_t>(write("upperBoundary", maximum)) ==
					int64_t{ 9223372036854773760 },
				"positive half-step overflow did not choose the nearest grid point");
			require(std::get<int64_t>(write("lowerBoundary", minimum)) == minimum + 2,
				"negative snap overflow did not choose the nearest grid point");
		});

		runner.test("MCM resets an off-grid slider default only once", [] {
			auto result = ParseConfig(R"({"modName":"SliderDefaults","displayName":"Slider defaults","content":[
				{"id":"slider","type":"slider","valueOptions":{
				 "sourceType":"GlobalValueFloat","sourceForm":"Fixture.esp|1",
				 "min":0.1,"max":0.9,"step":0.2,"default":0.5}}]})");
			require(result.diagnostics.empty(), "valid slider defaults were rejected");
			auto& page = result.pages.at(0);
			FakeValueSource source;
			source.values.emplace("slider", 0.8);
			BindPage(page, source);

			auto& setting = page.settings.groups.front().settings.front();
			const auto reset = dmui::ResetSettingToDefault(setting);
			require(reset && *reset == setting.defaultValue &&
					std::abs(std::get<double>(*reset) - 0.6) < 1e-9 &&
					dmui::IsSettingDefault(setting, setting.binding.get()) &&
					source.writes == 1,
				"slider reset did not reach the effective default");
			(void)dmui::ResetSettingToDefault(setting);
			require(source.writes == 1, "already-default slider reset repeated its write");
		});

		runner.test("MCM hides rows behind a group no row controls", [] {
			auto result = ParseConfig(R"({"modName":"HiddenRows","content":[
				{"id":"hidden","type":"slider","groupCondition":99,"valueOptions":{
				 "sourceType":"GlobalValueFloat","sourceForm":"Fixture.esp|1","min":0,"max":1,"step":0.1}},
				{"id":"broken","type":"switcher","groupControl":1,
				 "valueOptions":{"sourceType":"GlobalValue"}},
				{"id":"dependent","type":"slider","groupCondition":1,"valueOptions":{
				 "sourceType":"GlobalValueFloat","sourceForm":"Fixture.esp|2","min":0,"max":1,"step":0.1}}]})");
			auto& page = result.pages.at(0);
			FakeValueSource source;
			BindPage(page, source);
			const auto& hidden = SettingNamed(page, "hidden");
			const auto& dependent = SettingNamed(page, "dependent");
			require(hidden.isVisible && !hidden.isVisible(),
				"a row the author hid was shown");
			require(!dependent.isVisible || dependent.isVisible(),
				"a row behind an unreadable control was hidden");
		});

		runner.test("MCM undeclared non-controller toggles cannot write", [] {
			auto result = ParseConfig(R"({"modName":"BindingExample","content":[
				{"id":"bStoredSwitch:Main","type":"switcher",
				 "valueOptions":{"sourceType":"ModSettingBool","default":false}}]})");
			auto& page = result.pages.at(0);
			auto& binding = page.rows.at(0).binding.value();
			std::get<ModSettingBinding>(binding.source).declaration =
				DeclarationState::kUndeclared;
			FakeValueSource source;
			source.values.emplace(binding.descriptorId, false);
			BindPage(page, source);

			const auto& setting = SettingNamed(page, binding.descriptorId);
			require(setting.isEnabled && !setting.isEnabled(),
				"an undeclared setting stayed enabled");
			(void)setting.binding.set(dmui::SettingValue{ true });
			require(source.writes == 0 && !std::get<bool>(setting.binding.get()),
				"an undeclared toggle reached storage or became local");
		});
	}
}
