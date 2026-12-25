#include <DearModdingUI/host/UIAdapter.h>
#include <DearModdingUI/host/ImGuiRecovery.h>
#include "../Harness.h"
#include "../support/ImGuiTestContext.h"

#include <DearModdingUI/UI.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace vmm_tests
{
	namespace
	{
		[[nodiscard]] DMUI_Result AcceptClient(
			DMUI_ClientHandle) noexcept
		{
			return DMUI_RESULT_OK;
		}

		class ImGuiFrame
		{
		public:
			ImGuiFrame()
			{
				m_imgui.BeginWindow("##StableUIContractTest", { 20.0f, 20.0f }, { 640.0f, 480.0f });
			}

			~ImGuiFrame()
			{
				m_imgui.EndWindow();
			}

		private:
			support::ImGuiTestContext m_imgui;
		};
	}

	void run_ui_contract_checks(Runner& runner)
	{
		runner.test("host style variables share push pop ordering and callback recovery", [] {
			ImGuiFrame frame;
			const DearModdingUI::UI::Testing::ValidationOverride validation{ &AcceptClient };
			const auto& api = DearModdingUI::UI::API();
			DMUI_StyleMetrics before{}, scoped{}, after{};
			(void)api.getStyleMetrics(1u, &before);
			const auto nativeDepth = GImGui->StyleVarStack.Size;
			auto recovery = DearModdingUI::ImGuiRecoverySnapshot::Capture();
			require(api.pushStyleVarFloat(1u, DMUI_UI_STYLE_VAR_SECTION_GAP, 31.0f) == DMUI_RESULT_OK &&
					api.pushStyleVarFloat(1u, DMUI_UI_STYLE_VAR_ALPHA, 0.4f) == DMUI_RESULT_OK &&
					api.pushStyleVarVec2(1u, DMUI_UI_STYLE_VAR_PANEL_PADDING, { 18.0f, 14.0f }) == DMUI_RESULT_OK,
				"mixed host and native styles could not be pushed");
			(void)api.getStyleMetrics(1u, &scoped);
			require(scoped.sectionGap == 31.0f && scoped.alpha == 0.4f &&
					scoped.panelPadding.x == 18.0f && scoped.panelPadding.y == 14.0f,
				"scoped metrics did not expose the active overrides");
			require(api.popStyleVar(1u, 3) == DMUI_RESULT_OK, "mixed style pop failed");
			(void)api.getStyleMetrics(1u, &after);
			require(after.sectionGap == before.sectionGap && after.alpha == before.alpha &&
					after.panelPadding.x == before.panelPadding.x && after.panelPadding.y == before.panelPadding.y,
				"mixed style pop did not restore the theme");
			require(api.pushStyleVarVec2(1u, DMUI_UI_STYLE_VAR_ALPHA, { 0.5f, 0.5f }) ==
					DMUI_RESULT_INVALID_ARGUMENT &&
					api.pushStyleVarFloat(1u, DMUI_UI_STYLE_VAR_FRAME_PADDING, 2.0f) ==
					DMUI_RESULT_INVALID_ARGUMENT &&
					GImGui->StyleVarStack.Size == nativeDepth,
				"mismatched native style-var shape reached ImGui");
			(void)api.pushStyleVarFloat(1u, DMUI_UI_STYLE_VAR_SECTION_GAP, 41.0f);
			(void)api.pushStyleVarVec2(1u, DMUI_UI_STYLE_VAR_PANEL_PADDING, { 2, 3 });
			(void)api.pushStyleVarFloat(1u, DMUI_UI_STYLE_VAR_ALPHA, 0.2f);
			require(recovery->RecoverFailure().Repaired(), "abandoned styles were not reported");
			(void)api.getStyleMetrics(1u, &after);
			require(after.sectionGap == before.sectionGap && after.alpha == before.alpha &&
					after.panelPadding.x == before.panelPadding.x && after.panelPadding.y == before.panelPadding.y &&
					GImGui->StyleVarStack.Size == nativeDepth &&
					DearModdingUI::UI::GetLayoutDepths() == DearModdingUI::UI::LayoutDepths{},
				"failed callback leaked native or host style state");
		});

		runner.test("panels isolate draw lists and recover abandoned child brackets", [] {
			ImGuiFrame frame;
			const DearModdingUI::UI::Testing::ValidationOverride validation{ &AcceptClient };
			const auto& api = DearModdingUI::UI::API();
			auto* parent = ImGui::GetCurrentWindow();
			auto* parentDraw = ImGui::GetWindowDrawList();
			const auto nativeDepth = GImGui->StyleVarStack.Size;
			auto recovery = DearModdingUI::ImGuiRecoverySnapshot::Capture();
			uint32_t visible{};
			require(api.beginPanel(1u, "Outer", { 240, 180 }, 0, &visible) == DMUI_RESULT_OK && visible,
				"panel did not open");
			auto* child = ImGui::GetCurrentWindow();
			require(child != parent && child->DrawList != parentDraw,
				"panel did not establish its own draw window");
			const auto clip = child->DrawList->_ClipRectStack.back();
			{
				const DearModdingUI::UI::DrawListClipScope clips;
				require(api.drawListPushClipRect(1u, DMUI_DRAW_TARGET_WINDOW,
						{ clip.x, clip.y }, { clip.z, clip.w }, 1) == DMUI_RESULT_OK &&
						api.endPanel(1u) == DMUI_RESULT_INVALID_ARGUMENT,
					"panel end consumed an outstanding client clip");
			}
			(void)api.pushStyleVarFloat(1u, DMUI_UI_STYLE_VAR_SECTION_GAP, 2.0f);
			require(api.beginPanel(1u, "Nested", { 100, 70 }, DMUI_UI_PANEL_FLAGS_SCROLLABLE, &visible) ==
					DMUI_RESULT_OK && visible, "nested panel did not open");
			(void)api.pushStyleVarFloat(1u, DMUI_UI_STYLE_VAR_ALPHA, 0.5f);
			require(api.endPanel(2u) == DMUI_RESULT_INVALID_ARGUMENT, "another client ended a panel");
			const auto repaired = recovery->RecoverFailure();
			require(repaired.Repaired() && ImGui::GetCurrentWindow() == parent &&
					GImGui->StyleVarStack.Size == nativeDepth &&
					DearModdingUI::UI::GetLayoutDepths() == DearModdingUI::UI::LayoutDepths{},
				"failed callback left a child window or host bracket open");
			require(api.beginPanel(1u, "NextCallback", { 100, 60 }, 0, &visible) == DMUI_RESULT_OK &&
					visible && api.endPanel(1u) == DMUI_RESULT_OK,
				"panel recovery poisoned the next callback");
		});

		runner.test("stable list clippers release completed and abandoned scopes", [] {
			using namespace DearModdingUI;
			const UI::Testing::ValidationOverride validation{ &AcceptClient };
			support::ImGuiTestContext imgui{ { .disableErrorRecovery = true } };
			int errors{};
			imgui.Get()->ErrorCallback =
				[](ImGuiContext*, void* a_data, const char*) {
					++*static_cast<int*>(a_data);
				};
			imgui.Get()->ErrorCallbackUserData = &errors;
			imgui.BeginWindow(
				"##ListClipperTest", { 20.0f, 20.0f }, { 640.0f, 480.0f });
			const auto baseline = GImGui->ClipperTempDataStacked;
			const auto& api = UI::API();
			{
				const UI::ListClipperScope callbackScope;
				uint64_t token{};
				require(api.listClipperBegin(1u, 1000, -1.0f, &token) == DMUI_RESULT_OK,
					"stable API could not begin a measured-height clipper");
				bool stepped{};
				for (;;)
				{
					uint32_t stepping{};
					int32_t start{}, end{};
					require(api.listClipperStep(1u, token, &stepping, &start, &end) ==
							DMUI_RESULT_OK,
						"stable clipper failed to step");
					if (!stepping)
						break;
					stepped = true;
					require(start >= 0 && start < end && end <= 1000,
						"stable clipper returned an invalid half-open range");
					for (auto i = start; i < end; ++i)
						ImGui::Text("%d: row", i);
				}
				require(stepped && GImGui->ClipperTempDataStacked == baseline &&
						api.listClipperEnd(1u, token) == DMUI_RESULT_OK,
					"completed Step did not release the clipper");
			}

			ImGui::SetCursorPosY(30.0f);
			ImVec2 abandonedCursor{};
			const auto callback = [&] {
				const UI::ListClipperScope callbackScope;
				uint64_t outer{}, inner{};
				const auto height = ImGui::GetTextLineHeightWithSpacing();
				require(api.listClipperBegin(1u, 1000, height, &outer) == DMUI_RESULT_OK &&
						api.listClipperBegin(1u, 1000, height, &inner) == DMUI_RESULT_OK,
					"nested stable clippers could not begin");
				require(api.listClipperEnd(1u, outer) == DMUI_RESULT_UNBALANCED_BRACKET,
					"out-of-order End accepted an outer clipper");
				uint32_t stepping{};
				int32_t start{}, end{};
				require(api.listClipperStep(1u, inner, &stepping, &start, &end) ==
							DMUI_RESULT_OK && stepping,
					"out-of-order End corrupted the inner clipper");
				ImGui::BeginChild("##AbandonedClipperWindow", { 300.0f, 150.0f });
				abandonedCursor = ImGui::GetCursorScreenPos();
				require(api.listClipperEnd(1u, inner) == DMUI_RESULT_UNBALANCED_BRACKET,
					"End accepted a clipper in another window");
			};
			callback();
			const auto cursor = ImGui::GetCursorScreenPos();
			const bool cleaned = GImGui->ClipperTempDataStacked == baseline;
			ImGui::EndChild();
			imgui.EndWindow(true);
			require(cleaned, "callback scope retained abandoned ImGui clipper data");
			require(cursor.x == abandonedCursor.x && cursor.y == abandonedCursor.y,
				"callback cleanup sought the cursor in the client's remaining window");
			require(errors == 0, "clipper callback isolation left ImGui frame errors");
		});

		runner.test("unknown flags, input callbacks and unsafe scalar storage are rejected", [] {
			ImGuiFrame frame;
			const DearModdingUI::UI::Testing::ValidationOverride validation{
				&AcceptClient
			};
			const auto& api = DearModdingUI::UI::API();
			char text[8]{};
			uint32_t changed{};
			require(
				api.inputText(
					1u,
					"##text",
					text,
					sizeof(text),
					DMUI_UI_INPUT_TEXT_FLAGS_REJECTED_CALLBACK_MASK,
					&changed) == DMUI_RESULT_INVALID_ARGUMENT,
				"unsupported native input callback flags were accepted");
			require(api.isItemHovered(1u, UINT32_C(0x80000000), &changed) == DMUI_RESULT_INVALID_ARGUMENT,
				"an unknown flag bit reached native ImGui");
			int32_t value{};
			require(
				api.inputScalar(
					1u,
					"##scalar",
					DMUI_UI_DATA_TYPE_S32,
					&value,
					sizeof(value) - 1u,
					nullptr,
					0u,
					nullptr,
					0u,
					nullptr,
					DMUI_UI_INPUT_TEXT_FLAGS_NONE,
					&changed) == DMUI_RESULT_INVALID_ARGUMENT,
				"undersized scalar storage reached native ImGui");
			alignas(8) std::array<std::byte, 8> misaligned{};
			require(
				api.inputScalar(
					1u,
					"##misaligned",
					DMUI_UI_DATA_TYPE_S32,
					misaligned.data() + 1,
					sizeof(int32_t),
					nullptr,
					0u,
					nullptr,
					0u,
					nullptr,
					DMUI_UI_INPUT_TEXT_FLAGS_NONE,
					&changed) == DMUI_RESULT_INVALID_ARGUMENT,
				"misaligned scalar storage reached native ImGui");
		});

		runner.test("scope ends still dispatch after a sticky UI failure", [] {
			ImGuiFrame frame;
			const DearModdingUI::UI::Testing::ValidationOverride validation{
				&AcceptClient
			};
			const auto& api = DearModdingUI::UI::API();
			const auto baseline = ImGui::GetCurrentWindow()->IDStack.Size;
			dmui::ui::detail::ScopedContext context{ &api, 1u };
			dmui::ui::PushID("balanced");
			(void)dmui::ui::Button(nullptr);
			dmui::ui::PopID();
			require(
				context.Result() == DMUI_RESULT_INVALID_ARGUMENT &&
					ImGui::GetCurrentWindow()->IDStack.Size == baseline,
				"sticky UI failure prevented a required scope unwind");
		});

		runner.test("table sort specs mirror the native sort and enforce capacity", [] {
			ImGuiFrame frame;
			const DearModdingUI::UI::Testing::ValidationOverride validation{
				&AcceptClient
			};
			const auto& api = DearModdingUI::UI::API();
			dmui::ui::detail::ScopedContext context{ &api, 1u };
			DMUI_UITableSortSpec sentinel{ -7, 99u };

			using dmui::ui::TableColumnFlags;
			require(
				dmui::ui::BeginTable(
					"##sorted", 3,
					dmui::ui::TableFlags::kSortable | dmui::ui::TableFlags::kSortMulti),
				"sortable table did not open");
			dmui::ui::TableSetupColumn("Name", TableColumnFlags::kDefaultSort);
			dmui::ui::TableSetupColumn(
				"Avg", TableColumnFlags::kDefaultSort | TableColumnFlags::kPreferSortDescending);
			dmui::ui::TableSetupColumn("Note", TableColumnFlags::kNoSort);
			dmui::ui::TableHeadersRow();

			const auto* native = ImGui::TableGetSortSpecs();
			require(native && native->SpecsCount == 2, "native table holds no sort");
			const auto specs = dmui::ui::TableGetSortSpecs();
			require(
				specs.size() == 2 &&
					specs[0].column == native->Specs[0].ColumnIndex &&
					specs[0].direction == DMUI_UI_SORT_DIRECTION_ASCENDING &&
					specs[1].column == native->Specs[1].ColumnIndex &&
					specs[1].direction == DMUI_UI_SORT_DIRECTION_DESCENDING &&
					specs[0].column != specs[1].column,
				"stable sort specs differ from the native sort");

			uint32_t count{};
			require(
				api.tableGetSortSpecs(1u, &sentinel, 1u, &count) ==
						DMUI_RESULT_BUFFER_TOO_SMALL &&
					count == 2u && sentinel.column == -7 && sentinel.direction == 99u,
				"short capacity truncated instead of reporting the required count");
			require(
				api.tableGetSortSpecs(1u, nullptr, 0u, &count) ==
						DMUI_RESULT_BUFFER_TOO_SMALL && count == 2u,
				"count probe did not report the required count");
			dmui::ui::EndTable();
			require(context.Result() == DMUI_RESULT_OK, "sort readback left an error");
		});

		runner.test("table backgrounds ignore row columns and bound per-row cell entries", [] {
			ImGuiFrame frame;
			const DearModdingUI::UI::Testing::ValidationOverride validation{
				&AcceptClient
			};
			const auto& api = DearModdingUI::UI::API();
			dmui::ui::detail::ScopedContext context{ &api, 1u };
			require(dmui::ui::BeginTable("##bg", 2), "table did not open");
			dmui::ui::TableNextRow();
			const auto* table = GImGui->CurrentTable;
			require(
				api.tableSetBgColor(1u, DMUI_UI_TABLE_BG_TARGET_ROW_BG1, 0xFF0000FFu, 1) ==
					DMUI_RESULT_OK,
				"row background forwarded its column to ImGui");
			require(
				api.tableSetBgColor(1u, DMUI_UI_TABLE_BG_TARGET_CELL, 0u, 1) == DMUI_RESULT_OK &&
					api.tableSetBgColor(1u, DMUI_UI_TABLE_BG_TARGET_CELL, 0u, 0) == DMUI_RESULT_OK &&
					api.tableSetBgColor(1u, DMUI_UI_TABLE_BG_TARGET_CELL, 0u, 1) ==
						DMUI_RESULT_INVALID_ARGUMENT,
				"out-of-order cell colors overran the native row span");
			require(table->RowCellDataCurrent == table->ColumnsCount - 1,
				"cell background calls did not fill exactly one native row span");
			dmui::ui::EndTable();
		});
	}
}
