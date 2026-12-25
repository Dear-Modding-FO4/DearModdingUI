#include "../Harness.h"

#include <DearModdingUI/Client.h>
#include <DearModdingUI/controls/SettingsTable.h>

#include <limits>
#include <optional>
#include <string>

namespace vmm_tests
{
	using namespace DearModdingUI;

	void run_declarative_settings_checks(Runner& runner)
	{
		runner.test("settings brackets isolate owners and reset abandoned rows", [] {
			constexpr DMUI_ClientHandle owner{ 7 };
			constexpr DMUI_ClientHandle other{ 8 };
			SettingsTable::BracketState state;
			require(state.BeginTable(owner) == DMUI_RESULT_OK, "table did not begin");
			require(state.BeginTable(owner) == DMUI_RESULT_UNBALANCED_BRACKET,
				"settings table nested");
			require(state.BeginRow(owner) == DMUI_RESULT_OK, "row did not begin");
			require(state.EndRow(other) == DMUI_RESULT_UNBALANCED_BRACKET,
				"another owner ended a row");
			require(state.EndTable(owner) == DMUI_RESULT_UNBALANCED_BRACKET,
				"table ended with an open row");
			state.Reset();
			require(state.CurrentPhase() == SettingsTable::Phase::kIdle &&
					state.Owner() == DMUI_INVALID_CLIENT_HANDLE,
				"forced reset retained bracket state");
			require(state.BeginTable(other) == DMUI_RESULT_OK &&
					state.BeginRow(other) == DMUI_RESULT_OK,
				"an abandoned row blocked the next owner");
		});

		runner.test("field feedback rejects an oversized message", [] {
			const std::string oversized(FieldFeedback::kMaximumMessageBytes + 1, 'x');
			DMUI_FieldFeedback feedback{};
			feedback.severity = DMUI_FIELD_FEEDBACK_SEVERITY_INFO;
			feedback.message = oversized.c_str();
			require(SettingsTable::ValidateFieldFeedback(&feedback) ==
					DMUI_RESULT_INVALID_ARGUMENT,
				"oversized field feedback was accepted");
		});

		runner.test("numeric settings recover NaN, normalize inverted bounds and honor quantization origin", [] {
			const std::optional range{ dmui::NumericSettingRange<double>{ 0.0, 1.0 } };
			require(dmui::ClampSettingNumber(
						std::numeric_limits<double>::quiet_NaN(), 0.25, range) == 0.25,
				"NaN did not recover to the default");
			const std::optional inverted{
				dmui::NumericSettingRange<uint64_t>{ uint64_t{ 100 }, uint64_t{ 20 } }
			};
			require(dmui::ClampSettingNumber(uint64_t{ 500 }, uint64_t{ 5 }, inverted) == 100,
				"inverted bounds were not normalized");
			const std::optional quantization{
				dmui::NumericQuantization<int64_t>{ 3, -10 }
			};
			require(dmui::QuantizeSettingNumber(int64_t{ -5 }, quantization) == -4,
				"signed quantization ignored its explicit origin");
		});
	}
}
