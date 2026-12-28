#include "../Harness.h"
#include "../support/ImGuiTestContext.h"

#include <DearModdingUI/controls/TextViewer.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	namespace Support = DearModdingUI::Support;

	namespace
	{
		[[nodiscard]] DMUI_TextViewDescriptor View(
			const char* a_id,
			std::string_view a_text,
			std::span<const size_t> a_lines,
			std::span<const size_t> a_matches = {},
			size_t a_matchLength = 0)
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
			descriptor.contentRevision = 1;
			descriptor.matchRevision = 1;
			return descriptor;
		}

		[[nodiscard]] DMUI_TextViewState State()
		{
			auto state = Support::MakeSized<DMUI_TextViewState>();
			state.contentRevision = 1;
			state.matchRevision = 1;
			state.activeMatch = DMUI_TEXT_VIEW_NO_OFFSET;
			state.revealByteOffset = DMUI_TEXT_VIEW_NO_OFFSET;
			state.spanIndex = DMUI_TEXT_VIEW_NO_OFFSET;
			return state;
		}

		[[nodiscard]] const ImGuiWindow* FindChild(ImGuiID a_id)
		{
			const auto& windows = ImGui::GetCurrentContext()->Windows;
			const auto found = std::ranges::find_if(windows, [a_id](const ImGuiWindow* a_window) {
				return (a_window->Flags & ImGuiWindowFlags_ChildWindow) != 0 &&
					a_window->ChildId == a_id;
			});
			return found != windows.end() ? *found : nullptr;
		}
	}

	void run_text_viewer_checks(Runner& runner)
	{
		runner.test("text viewer rejects bad line and revised match indexes and clears stale state", [] {
			const std::string text{ "caf\xC3\xA9\nnext" };
			size_t lines[]{ 0, 2 };
			size_t matches[]{ 3 };
			auto descriptor = View("Offsets", text, lines, matches, 2);
			auto state = State();
			support::ImGuiTestContext imgui{ { .disableErrorRecovery = true } };
			imgui.BeginWindow("##TextOffsets");
			require(DrawTextView(7, descriptor, state, 140.0f) == DMUI_RESULT_INVALID_ARGUMENT,
				"invalid line start was accepted");
			imgui.EndWindow();

			lines[1] = 6;
			imgui.BeginWindow("##TextOffsets");
			require(DrawTextView(7, descriptor, state, 140.0f) == DMUI_RESULT_OK,
				"valid indexes could not warm the cache");
			imgui.EndWindow(true);

			matches[0] = 4;
			++descriptor.matchRevision;
			imgui.BeginWindow("##TextOffsets");
			require(DrawTextView(7, descriptor, state, 140.0f) == DMUI_RESULT_INVALID_ARGUMENT,
				"a new match revision bypassed UTF-8 boundary validation on a warm cache");
			imgui.EndWindow();

			matches[0] = 3;
			++descriptor.contentRevision;
			++descriptor.matchRevision;
			state.activeMatch = 0;
			state.revealByteOffset = 0;
			imgui.BeginWindow("##TextOffsets");
			require(DrawTextView(7, descriptor, state, 140.0f) == DMUI_RESULT_OK &&
					state.contentRevision == descriptor.contentRevision &&
					state.matchRevision == descriptor.matchRevision &&
					state.activeMatch == DMUI_TEXT_VIEW_NO_OFFSET &&
					state.revealByteOffset == DMUI_TEXT_VIEW_NO_OFFSET,
				"a revision change retained a stale match or reveal request");
			imgui.EndWindow();
		});

		runner.test("text viewer bounds vertex allocation for a densely matched long line", [] {
			const std::string text(250000, 'W');
			const size_t line{ 0 };
			std::vector<size_t> matches;
			matches.reserve(text.size() / 2);
			for (size_t offset = 0; offset + 4 <= text.size(); offset += 2)
				matches.push_back(offset);
			const auto descriptor = View("LongClippedLine", text, { &line, 1 }, matches, 4);
			auto state = State();
			support::ImGuiTestContext imgui{ { .disableErrorRecovery = true } };
			imgui.BeginWindow("##LongClippedParent", { 0.0f, 0.0f }, { 400.0f, 180.0f });
			require(DrawTextView(7, descriptor, state, 140.0f) == DMUI_RESULT_OK,
				"long matched line failed to draw");
			const auto* child = FindChild(ImGui::GetItemID());
			require(child && child->DrawList->VtxBuffer.Size > 40 &&
					child->DrawList->VtxBuffer.Capacity < 2000,
				"the long line did not emit visible text with bounded vertex allocation");
			imgui.EndWindow();
		});

		runner.test("text viewer caches geometry separately by ImGui scope and client", [] {
			const auto narrowText = std::string(100, 'i') + "\n" + std::string(99, 'i');
			const auto wideText = std::string(199, 'W') + "\n";
			const size_t narrowLines[]{ 0, 101 };
			const size_t wideLines[]{ 0, 200 };
			const auto narrow = View("ScopedText", narrowText, narrowLines);
			auto wide = narrow;
			wide.text = wideText.data();
			wide.lineOffsets = wideLines;
			auto narrowState = State();
			auto wideState = narrowState;
			auto otherClientState = narrowState;
			support::ImGuiTestContext imgui{ { .disableErrorRecovery = true } };
			ImGuiID narrowId{}, wideId{}, otherClientId{};
			const auto draw = [](const char* a_scope, DMUI_ClientHandle a_client,
								 const DMUI_TextViewDescriptor& a_view, DMUI_TextViewState& a_state) {
				ImGui::PushID(a_scope);
				require(DrawTextView(a_client, a_view, a_state, 55.0f) == DMUI_RESULT_OK,
					"scoped text view failed to draw");
				const auto id = ImGui::GetItemID();
				ImGui::PopID();
				return id;
			};
			for (int frame = 0; frame < 2; ++frame)
			{
				imgui.BeginWindow("##ScopedTextParent", { 0.0f, 0.0f }, { 420.0f, 260.0f });
				narrowId = draw("NarrowScope", 11, narrow, narrowState);
				wideId = draw("WideScope", 11, wide, wideState);
				otherClientId = draw("NarrowScope", 12, wide, otherClientState);
				imgui.EndWindow(true);
			}
			const auto* narrowChild = FindChild(narrowId);
			const auto* wideChild = FindChild(wideId);
			const auto* otherClientChild = FindChild(otherClientId);
			require(narrowChild && wideChild && otherClientChild && wideChild != otherClientChild &&
					wideChild->ScrollMax.x > narrowChild->ScrollMax.x + 100.0f &&
					wideChild->ScrollMax.x == otherClientChild->ScrollMax.x,
				"same-label views shared cached geometry across a scope or client boundary");
		});
	}
}
