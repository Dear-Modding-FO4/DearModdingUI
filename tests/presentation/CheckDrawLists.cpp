#include "../Harness.h"
#include "../support/PresentationTestSupport.h"
#include <DearModdingUI/Draw.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <imgui/imgui.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using dmui::ui::Shapes;
	using support::presentation::ImGuiFrame;

	namespace
	{
		constexpr uint32_t kWhite{ ~0u };

		[[nodiscard]] DMUI_Result Draw(Shapes& a_shapes)
		{
			const std::span words{ dmui::ui::detail::ShapesAccess::Words(a_shapes) };
			return PresentationServices::DrawShapes(
				1, {}, DMUI_DRAW_TARGET_WINDOW, std::as_bytes(words), true);
		}

		// A kind no host knows, which no kit call can produce.
		void AppendUnknown(Shapes& a_shapes)
		{
			const DMUI_DrawCommand command{ 99u, sizeof(DMUI_DrawCommand) };
			static_assert(sizeof(command) == sizeof(uint64_t));
			uint64_t word{};
			std::memcpy(&word, &command, sizeof(command));
			dmui::ui::detail::ShapesAccess::Words(a_shapes).push_back(word);
		}
	}

	void run_draw_list_checks(Runner& runner)
	{
		runner.test("DrawShapes rejects bad commands and submits no vertices even when only the last is bad", [] {
			ImGuiFrame frame;
			const auto before = ImGui::GetWindowDrawList()->VtxBuffer.Size;
			const DMUI_Vec2 from{ 50, 50 };
			const DMUI_Vec2 to{ 80, 80 };
			const DMUI_Vec2 invalid{ std::numeric_limits<float>::quiet_NaN(), 1 };

			Shapes valid;
			valid.Line(from, to, kWhite);
			valid.Line(to, from, kWhite);
			require(Draw(valid) == DMUI_RESULT_OK &&
					ImGui::GetWindowDrawList()->VtxBuffer.Size > before,
				"valid commands did not draw");
			const auto drawn = ImGui::GetWindowDrawList()->VtxBuffer.Size;

			Shapes lastBad;
			lastBad.Line(from, to, kWhite);
			lastBad.Line(to, from, kWhite);
			lastBad.Line(from, invalid, kWhite);
			Shapes firstBad;
			firstBad.Line(invalid, to, kWhite);
			firstBad.Line(from, to, kWhite);
			Shapes unknownKind;
			unknownKind.Line(from, to, kWhite);
			AppendUnknown(unknownKind);
			require(Draw(lastBad) == DMUI_RESULT_INVALID_ARGUMENT &&
					Draw(firstBad) == DMUI_RESULT_INVALID_ARGUMENT,
				"a malformed command was accepted");
			require(Draw(unknownKind) == DMUI_RESULT_UNSUPPORTED_ABI,
				"a command kind this host does not know was accepted");
			require(ImGui::GetWindowDrawList()->VtxBuffer.Size == drawn,
				"rejected commands submitted partial geometry");
		});
	}
}
