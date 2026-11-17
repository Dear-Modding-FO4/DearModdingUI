#include "../support/DearModdingUITestSupport.h"
#include "../support/PresentationTestSupport.h"
#include <DearModdingUI/controls/Numeric.h>
#include <DearModdingUI/host/FieldRegistry.h>
#include <DearModdingUI/host/ui/Scopes.h>
#include <Support/SizedStruct.h>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	namespace Support = DearModdingUI::Support;

	namespace
	{
		std::vector<uint64_t> s_closed;

		void RecordClose(uint64_t a_data) noexcept
		{
			s_closed.push_back(a_data);
		}

		[[nodiscard]] DMUI_NumericDescriptor Numeric(
			const char* a_id,
			DMUI_NumericType a_type,
			DMUI_NumericFlags a_flags)
		{
			auto numeric = Support::MakeSized<DMUI_NumericDescriptor>();
			numeric.type = a_type;
			numeric.presentation = DMUI_NUMERIC_PRESENTATION_INPUT;
			numeric.flags = a_flags;
			numeric.id = a_id;
			return numeric;
		}

		// Typed text applies when the input loses focus, so a click ends it.
		[[nodiscard]] DMUI_NumericResult TypeInto(
			const DMUI_NumericDescriptor& a_numeric,
			const char* a_text)
		{
			support::presentation::InteractiveImGui frame;
			DMUI_NumericResult result{};
			const auto draw = [&](ImVec2 a_mouse, bool a_down, const char* a_input) {
				frame.Begin(a_mouse, a_down, a_input);
				result = DrawNumeric(a_numeric);
				frame.End();
			};
			constexpr ImVec2 inside{ 60.0f, 30.0f };
			draw(inside, false, nullptr);
			draw(inside, true, nullptr);
			draw(inside, false, nullptr);
			draw(inside, false, a_text);
			draw({ 600.0f, 400.0f }, true, nullptr);
			return result;
		}

		[[nodiscard]] DMUI_FieldDeclaration ToggleField(
			const char* a_id,
			const DMUI_ToggleDescriptor& a_toggle)
		{
			auto field = Support::MakeSized<DMUI_FieldDeclaration>();
			field.kind = DMUI_FIELD_KIND_TOGGLE;
			field.id = a_id;
			field.label = a_id;
			field.pageId = "page";
			field.descriptor = &a_toggle;
			return field;
		}
	}

	void run_declarative_settings_checks(Runner& runner)
	{
		runner.test("scope ends of the wrong kind return UNBALANCED_SCOPE and left-open scopes are closed", [] {
			s_closed.clear();
			require(UI::OpenScope(UI::Scope::kSection, &RecordClose, 1) == DMUI_RESULT_OK,
				"outer scope did not open");
			{
				UI::PageScopes page{ {} };
				require(UI::CloseInnermostScope(UI::Scope::kSection) == DMUI_RESULT_UNBALANCED_SCOPE,
					"a page ended a scope opened outside its callback");
				require(UI::OpenScope(UI::Scope::kPanel, &RecordClose, 2) == DMUI_RESULT_OK &&
						UI::OpenScope(UI::Scope::kLayout, &RecordClose, 3) == DMUI_RESULT_OK,
					"page scopes did not open");
				require(UI::CloseInnermostScope(UI::Scope::kPanel) == DMUI_RESULT_UNBALANCED_SCOPE &&
						s_closed.empty(),
					"an end of the wrong kind closed something");
				require(UI::CloseInnermostScope(UI::Scope::kLayout) == DMUI_RESULT_OK &&
						s_closed == std::vector<uint64_t>{ 3 },
					"the matching end did not close the innermost scope");
				require(UI::OpenScope(UI::Scope::kTable, &RecordClose, 4) == DMUI_RESULT_OK,
					"table scope did not open");
				const auto innermost = page.CloseLeftOpen();
				require(innermost && std::string_view{ innermost } == UI::ScopeName(UI::Scope::kTable) &&
						s_closed == std::vector<uint64_t>{ 3, 4, 2 },
					"left-open scopes were not closed innermost first and named once");
			}
			require(s_closed == std::vector<uint64_t>{ 3, 4, 2 } &&
					UI::CloseInnermostScope(UI::Scope::kSection) == DMUI_RESULT_OK &&
					s_closed.back() == 1,
				"a page callback closed scopes below its own floor");
		});

		runner.test("numeric edits clamp, swap bounds, snap without overflow, and refuse unsafe formats", [] {
			constexpr DMUI_NumericFlags kBounded{
				DMUI_NUMERIC_HAS_MINIMUM | DMUI_NUMERIC_HAS_MAXIMUM
			};
			auto clamped = Numeric("clamped", DMUI_NUMERIC_TYPE_S32, kBounded | DMUI_NUMERIC_CLAMP);
			clamped.minimum.i = 0;
			clamped.maximum.i = 10;
			clamped.value.i = 5;
			auto result = TypeInto(clamped, "250");
			require(result.changed && result.value.i == 10, "a clamped edit left the bounds");

			auto reversed = clamped;
			reversed.id = "reversed";
			reversed.minimum.i = 10;
			reversed.maximum.i = 0;
			result = TypeInto(reversed, "-4");
			require(result.value.i == 0, "reversed bounds were not swapped");

			auto typed = Numeric("typed", DMUI_NUMERIC_TYPE_S32, kBounded);
			typed.minimum.i = 0;
			typed.maximum.i = 10;
			typed.value.i = 5;
			result = TypeInto(typed, "250");
			require(result.value.i == 250, "an unclamped typed value was held inside the bounds");

			auto stepped = Numeric("stepped", DMUI_NUMERIC_TYPE_S32, DMUI_NUMERIC_HAS_STEP);
			stepped.step.i = 5;
			stepped.value.i = 5;
			require(TypeInto(stepped, "7").value.i == 5, "an edit did not snap to the nearest step");
			stepped.id = "stepped-bounded";
			stepped.flags |= kBounded | DMUI_NUMERIC_CLAMP;
			stepped.minimum.i = 0;
			stepped.maximum.i = 12;
			require(TypeInto(stepped, "14").value.i == 10,
				"a snapped edit left the maximum instead of falling to the last step inside it");

			auto unsignedEdge = Numeric(
				"unsigned-edge", DMUI_NUMERIC_TYPE_U64,
				DMUI_NUMERIC_HAS_STEP | DMUI_NUMERIC_HAS_MAXIMUM | DMUI_NUMERIC_CLAMP);
			unsignedEdge.step.u = 10;
			unsignedEdge.maximum.u = UINT64_MAX - 3;
			result = TypeInto(unsignedEdge, "18446744073709551615");
			require(result.value.u == UINT64_MAX - 5, "an unsigned snap wrapped at the type's end");
			auto signedEdge = Numeric("signed-edge", DMUI_NUMERIC_TYPE_S64, DMUI_NUMERIC_HAS_STEP);
			signedEdge.step.i = 10;
			result = TypeInto(signedEdge, "9223372036854775807");
			require(result.value.i == INT64_MAX, "a signed snap wrapped at the type's end");

			auto numeric = Numeric("formats", DMUI_NUMERIC_TYPE_S32, 0);
			for (const auto* format : { "%s", "%n", "%d%d", "%*d", "%1000d", "%", "no conversion", "%f" })
				require(ValidateNumeric(numeric, format, "") == DMUI_RESULT_INVALID_DESCRIPTOR,
					std::string{ "an unsafe format was accepted: " } + format);
			require(ValidateNumeric(numeric, "%03d%%", "%") == DMUI_RESULT_OK,
				"a plain integer format and a percent unit were refused");
			numeric.type = DMUI_NUMERIC_TYPE_FLOAT;
			require(ValidateNumeric(numeric, "%d", "") == DMUI_RESULT_INVALID_DESCRIPTOR &&
					ValidateNumeric(numeric, "%.2f", "") == DMUI_RESULT_OK,
				"a float accepted an integer conversion or refused its own");
		});

		runner.test("declaring fields keeps the valid ones and names the first refused", [] {
			constexpr DMUI_ClientHandle client{ 9101 };
			auto toggle = Support::MakeSized<DMUI_ToggleDescriptor>();
			auto slider = Numeric("slider", DMUI_NUMERIC_TYPE_S32, 0);
			slider.presentation = DMUI_NUMERIC_PRESENTATION_SLIDER;
			auto badFormat = Numeric("badFormat", DMUI_NUMERIC_TYPE_S32, 0);
			badFormat.format = "%s";

			auto fields = std::array{
				ToggleField("first", toggle),
				ToggleField("slider", toggle),
				ToggleField("first", toggle),
				ToggleField("badFormat", toggle),
				ToggleField("last", toggle)
			};
			fields[1].kind = DMUI_FIELD_KIND_NUMERIC;
			fields[1].descriptor = &slider;
			fields[3].kind = DMUI_FIELD_KIND_NUMERIC;
			fields[3].descriptor = &badFormat;

			std::string rejected;
			const auto result = FieldRegistry::Declare(
				client, fields.data(), static_cast<uint32_t>(fields.size()), rejected);
			const auto declared = FieldRegistry::Fields(client);
			std::string kept;
			if (declared)
			{
				for (const auto& field : declared->fields)
					kept += field.id + ";";
			}
			std::string none;
			(void)FieldRegistry::Declare(client, nullptr, 0, none);
			require(result == DMUI_RESULT_INVALID_ARGUMENT && rejected == "slider",
				"the first refused field was not the one named");
			require(kept == "first;last;" && !FieldRegistry::Fields(client),
				"one bad field cost its valid neighbors, or an empty list kept the client");
		});
	}
}
