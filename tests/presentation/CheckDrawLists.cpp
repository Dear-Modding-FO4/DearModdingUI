#include "../Harness.h"
#include "../support/PresentationTestSupport.h"
#include <DearModdingUI/presentation/PresentationServices.h>
#include <imgui/imgui.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using support::presentation::ImGuiFrame;

	namespace
	{
		// Commands lie end to end on an 8-byte boundary, as draw() takes them.
		class Commands
		{
		public:
			void Line(DMUI_Vec2 a_from, DMUI_Vec2 a_to)
			{
				DMUI_DrawLine line{};
				line.command = { DMUI_DRAW_LINE, sizeof(line) };
				line.p1 = a_from;
				line.p2 = a_to;
				line.color = ~0u;
				line.thickness = 1.0f;
				Append(&line, sizeof(line));
			}

			void Unknown()
			{
				const DMUI_DrawCommand command{ 99u, sizeof(DMUI_DrawCommand) };
				Append(&command, sizeof(command));
			}

			[[nodiscard]] std::span<const std::byte> Bytes() const noexcept
			{
				return { reinterpret_cast<const std::byte*>(m_words.data()), m_words.size() * 8u };
			}

		private:
			void Append(const void* a_command, size_t a_size)
			{
				const auto first = m_words.size();
				m_words.resize(first + a_size / 8u);
				std::memcpy(&m_words[first], a_command, a_size);
			}

			std::vector<uint64_t> m_words;
		};
	}

	void run_draw_list_checks(Runner& runner)
	{
		runner.test("DrawShapes rejects bad commands and submits no vertices even when only the last is bad", [] {
			ImGuiFrame frame;
			const auto before = ImGui::GetWindowDrawList()->VtxBuffer.Size;
			const DMUI_Vec2 from{ 50, 50 };
			const DMUI_Vec2 to{ 80, 80 };
			const DMUI_Vec2 invalid{ std::numeric_limits<float>::quiet_NaN(), 1 };
			const auto draw = [](const Commands& a_commands) {
				return PresentationServices::DrawShapes(
					1, DMUI_DRAW_TARGET_WINDOW, a_commands.Bytes(), true);
			};

			Commands valid;
			valid.Line(from, to);
			valid.Line(to, from);
			require(draw(valid) == DMUI_RESULT_OK &&
					ImGui::GetWindowDrawList()->VtxBuffer.Size > before,
				"valid commands did not draw");
			const auto drawn = ImGui::GetWindowDrawList()->VtxBuffer.Size;

			Commands lastBad;
			lastBad.Line(from, to);
			lastBad.Line(to, from);
			lastBad.Line(from, invalid);
			Commands firstBad;
			firstBad.Line(invalid, to);
			firstBad.Line(from, to);
			Commands unknownKind;
			unknownKind.Line(from, to);
			unknownKind.Unknown();
			require(draw(lastBad) == DMUI_RESULT_INVALID_ARGUMENT &&
					draw(firstBad) == DMUI_RESULT_INVALID_ARGUMENT,
				"a malformed command was accepted");
			require(draw(unknownKind) == DMUI_RESULT_UNSUPPORTED_ABI,
				"a command kind this host does not know was accepted");
			require(ImGui::GetWindowDrawList()->VtxBuffer.Size == drawn,
				"rejected commands submitted partial geometry");
		});
	}
}
