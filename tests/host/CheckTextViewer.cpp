#include "../Harness.h"
#include "../support/ImGuiTestContext.h"

#include <DearModdingUI/controls/TextViewer.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	namespace Support = DearModdingUI::Support;

	namespace
	{
		constexpr float kHeight{ 140.0f };

		[[nodiscard]] std::vector<size_t> LineOffsets(
			const std::string& a_text)
		{
			std::vector<size_t> result{ 0 };
			for (size_t offset = 0; offset < a_text.size(); ++offset)
			{
				if (a_text[offset] == '\n')
					result.push_back(offset + 1);
			}
			return result;
		}

		[[nodiscard]] DMUI_TextViewDescriptor Descriptor(
			const char* a_id,
			const std::string& a_text,
			const std::vector<size_t>& a_lines,
			const std::vector<size_t>& a_matches = {},
			size_t a_matchLength = 0,
			uint64_t a_contentRevision = 1,
			uint64_t a_matchRevision = 1)
		{
			auto descriptor = Support::MakeSized<DMUI_TextViewDescriptor>();
			descriptor.id = a_id;
			descriptor.text = a_text.data();
			descriptor.textLength = a_text.size();
			descriptor.lineOffsets = a_lines.data();
			descriptor.lineCount = static_cast<uint32_t>(a_lines.size());
			descriptor.matchByteOffsets = a_matches.data();
			descriptor.matchCount = static_cast<uint32_t>(a_matches.size());
			descriptor.matchByteLength = a_matchLength;
			descriptor.contentRevision = a_contentRevision;
			descriptor.matchRevision = a_matchRevision;
			return descriptor;
		}

		[[nodiscard]] DMUI_TextViewState State(
			uint64_t a_contentRevision = 1,
			uint64_t a_matchRevision = 1)
		{
			auto state = Support::MakeSized<DMUI_TextViewState>();
			state.contentRevision = a_contentRevision;
			state.matchRevision = a_matchRevision;
			state.activeMatch = DMUI_TEXT_VIEW_NO_OFFSET;
			state.revealByteOffset = DMUI_TEXT_VIEW_NO_OFFSET;
			state.spanIndex = DMUI_TEXT_VIEW_NO_OFFSET;
			return state;
		}
	}

	void run_text_viewer_checks(Runner& runner)
	{
		runner.test("a new match revision revalidates matches and an unrepresentable length is refused", [] {
			const std::string text{
				"head\r\n\r\n100% ## literal\r\ncaf\xC3\xA9 ababa\n"
			};
			const auto lines = LineOffsets(text);
			auto descriptor = Descriptor("CachedValidation", text, lines, {}, 7, 8, 9);
			auto state = State(8, 9);
			support::ImGuiTestContext imgui{
				{ .disableErrorRecovery = true }
			};
			const auto draw = [&] {
				imgui.BeginWindow("##CachedValidation");
				const auto result = DrawTextView(7, descriptor, state, kHeight);
				imgui.EndWindow(true);
				return result;
			};
			require(draw() == DMUI_RESULT_OK,
				"valid CRLF and UTF-8 text with no matches failed to draw");

			const auto accented = text.find("\xC3\xA9");
			const std::vector<size_t> invalidMatch{ accented + 1 };
			descriptor.matchByteOffsets = invalidMatch.data();
			descriptor.matchCount = static_cast<uint32_t>(invalidMatch.size());
			descriptor.matchByteLength = 1;
			descriptor.matchRevision = 10;
			state.matchRevision = 10;
			require(draw() == DMUI_RESULT_INVALID_ARGUMENT,
				"a new match revision skipped cached match validation");

			descriptor.matchByteOffsets = nullptr;
			descriptor.matchCount = 0;
			descriptor.matchRevision = 9;
			state.matchRevision = 9;
			descriptor.textLength =
				static_cast<size_t>((std::numeric_limits<std::ptrdiff_t>::max)()) + 1;
			require(draw() == DMUI_RESULT_INVALID_ARGUMENT,
				"cached descriptor accepted an unrepresentable text length");
		});

		runner.test("text viewer rejects invalid byte indexes and stale state", [] {
			const std::string text{ "caf\xC3\xA9\nnext" };
			auto lines = LineOffsets(text);
			auto descriptor = Descriptor("InvalidOffsets", text, lines);
			auto state = State();
			support::ImGuiTestContext imgui{
				{ .disableErrorRecovery = true }
			};

			lines[1] = 2;
			descriptor.lineOffsets = lines.data();
			imgui.BeginWindow("##InvalidLineOffsets");
			require(
				DrawTextView(7, descriptor, state, kHeight) == DMUI_RESULT_INVALID_ARGUMENT,
				"invalid line start was accepted");
			imgui.EndWindow();

			lines = LineOffsets(text);
			const auto accented = text.find("\xC3\xA9");
			descriptor = Descriptor("InvalidReveal", text, lines, {}, 0, 2, 2);
			state = State(2, 2);
			state.revealByteOffset = accented + 1;
			imgui.BeginWindow("##InvalidReveal");
			require(
				DrawTextView(7, descriptor, state, kHeight) == DMUI_RESULT_INVALID_ARGUMENT,
				"a reveal inside a UTF-8 sequence was accepted");
			imgui.EndWindow();

			const std::vector<size_t> invalidMatch{ accented + 1 };
			descriptor = Descriptor(
				"InvalidMatchOffsets",
				text,
				lines,
				invalidMatch,
				1,
				2,
				2);
			state = State(2, 2);
			imgui.BeginWindow("##InvalidMatchOffsets");
			require(
				DrawTextView(7, descriptor, state, kHeight) == DMUI_RESULT_INVALID_ARGUMENT,
				"match starting inside a UTF-8 sequence was accepted");
			imgui.EndWindow();

			descriptor = Descriptor(
				"RevisionReset",
				text,
				lines,
				{},
				0,
				3,
				4);
			state = State(1, 1);
			state.activeMatch = 0;
			state.revealByteOffset = 0;
			imgui.BeginWindow("##RevisionReset");
			require(
				DrawTextView(7, descriptor, state, kHeight) == DMUI_RESULT_OK &&
					state.contentRevision == 3 &&
					state.matchRevision == 4 &&
					state.activeMatch == DMUI_TEXT_VIEW_NO_OFFSET &&
					state.revealByteOffset == DMUI_TEXT_VIEW_NO_OFFSET,
				"revision change retained stale match or reveal state");
			imgui.EndWindow();
		});
	}
}
