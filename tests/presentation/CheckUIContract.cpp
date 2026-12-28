#include <DearModdingUI/controls/TextSpans.h>
#include <DearModdingUI/host/FieldRegistry.h>
#include <DearModdingUI/host/ImGuiRecovery.h>
#include <DearModdingUI/host/UIAdapter.h>
#include <DearModdingUI/host/ui/Scopes.h>
#include "../Harness.h"
#include "../support/ImGuiTestContext.h"
#include "../support/PresentationTestSupport.h"

#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace vmm_tests
{
	using namespace DearModdingUI;
	namespace Support = DearModdingUI::Support;

	namespace
	{
		class ImGuiTestFrame
		{
		public:
			ImGuiTestFrame()
			{
				m_imgui.BeginWindow("##RecoveryTest", { 60.0f, 60.0f }, { 640.0f, 480.0f });
				ImGui::ErrorRecoveryStoreState(&m_recovery);
				m_idDepth = ImGui::GetCurrentWindow()->IDStack.Size;
				m_colorDepth = m_imgui.Get()->ColorStack.Size;
				m_disabledDepth = m_imgui.Get()->DisabledStackSize;
				m_wrapDepth = ImGui::GetCurrentWindow()->DC.TextWrapPosStack.Size;
				m_beginPopupDepth = m_imgui.Get()->BeginPopupStack.Size;
			}

			~ImGuiTestFrame()
			{
				ImGui::ErrorRecoveryTryToRecoverState(&m_recovery);
				m_imgui.EndWindow();
			}

			[[nodiscard]] bool IsAtBaseline() const noexcept
			{
				const auto* context = ImGui::GetCurrentContext();
				return context &&
					context->CurrentTable == nullptr &&
					context->CurrentWindow->IDStack.Size == m_idDepth &&
					context->ColorStack.Size == m_colorDepth &&
					context->DisabledStackSize == m_disabledDepth &&
					context->CurrentWindow->DC.TextWrapPosStack.Size == m_wrapDepth &&
					context->BeginPopupStack.Size == m_beginPopupDepth;
			}

		private:
			support::ImGuiTestContext m_imgui{ { .disableErrorRecovery = true } };
			ImGuiErrorRecoveryState m_recovery;
			int m_idDepth{ 0 };
			int m_colorDepth{ 0 };
			int m_disabledDepth{ 0 };
			int m_wrapDepth{ 0 };
			int m_beginPopupDepth{ 0 };
		};
	}

	void run_ui_contract_checks(Runner& runner)
	{
		runner.test("ImGui recovery restores leaked callback stacks", [] {
			ImGuiTestFrame frame;
			auto recovery = ImGuiRecoverySnapshot::Capture();
			require(recovery.has_value(), "recovery snapshot was not captured");
			ImGui::PushID("leaked-id");
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{});
			ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.5f);
			ImGui::PushFont(ImGui::GetFont());
			require(ImGui::BeginTable("leaked-table", 1),
				"recovery table did not begin");

			const auto repaired = recovery->RecoverAfterCallback();
			require(repaired.Repaired() && frame.IsAtBaseline(),
				"callback recovery did not restore leaked ImGui stacks");
		});

		runner.test("scopes a page leaves open are closed and a wrong-kind end returns UNBALANCED_SCOPE", [] {
			support::presentation::ImGuiFrame frame;
			const auto& api = UI::API();
			auto* root = ImGui::GetCurrentWindow();
			auto below = Support::MakeSized<DMUI_PanelDescriptor>();
			below.id = "Below";
			uint32_t visible{};
			require(api.beginPanel(1u, &below, &visible) == DMUI_RESULT_OK && visible,
				"the panel below the page did not open");
			auto* parent = ImGui::GetCurrentWindow();
			const auto ids = parent->IDStack.Size;
			const auto disabled = GImGui->DisabledStackSize;
			{
				UI::PageScopes page{ {} };

				require(api.end(1u, DMUI_UI_SCOPE_KIND_PANEL) == DMUI_RESULT_UNBALANCED_SCOPE &&
						ImGui::GetCurrentWindow() == parent,
					"a page ended a scope opened outside its callback");
				auto panel = Support::MakeSized<DMUI_PanelDescriptor>();
				panel.id = "Outer";
				require(api.beginPanel(1u, &panel, &visible) == DMUI_RESULT_OK && visible &&
						ImGui::GetCurrentWindow() != parent,
					"panel did not open");
				require(api.end(1u, DMUI_UI_SCOPE_KIND_SECTION) == DMUI_RESULT_UNBALANCED_SCOPE &&
						ImGui::GetCurrentWindow() != parent,
					"an end of the wrong kind closed the panel");
				require(api.beginDisabled(1u, 1u) == DMUI_RESULT_OK &&
						api.pushID(1u, "left-open", 9) == DMUI_RESULT_OK,
					"nested scopes did not open");
				require(api.end(1u, DMUI_UI_SCOPE_KIND_PANEL) == DMUI_RESULT_UNBALANCED_SCOPE,
					"an end skipped the scopes opened inside it");

				const auto* innermost = page.CloseLeftOpen();
				require(innermost && std::string_view{ innermost } == UI::ScopeName(UI::Scope::kID),
					"the innermost left-open scope was not the one named");
				require(ImGui::GetCurrentWindow() == parent &&
						parent->IDStack.Size == ids &&
						GImGui->DisabledStackSize == disabled &&
						page.CloseLeftOpen() == nullptr,
					"left-open scopes were not closed back to the page's baseline");
				require(api.beginPanel(1u, &panel, &visible) == DMUI_RESULT_OK &&
						api.end(1u, DMUI_UI_SCOPE_KIND_PANEL) == DMUI_RESULT_OK,
					"the page could not draw after its scopes were closed");
			}
			require(ImGui::GetCurrentWindow() == parent &&
					api.end(1u, DMUI_UI_SCOPE_KIND_PANEL) == DMUI_RESULT_OK &&
					ImGui::GetCurrentWindow() == root,
				"a page callback closed a scope below its own floor");
		});

		runner.test("field rejects a value whose size does not match its declared type", [] {
			constexpr DMUI_ClientHandle client{ 1u };
			auto toggle = Support::MakeSized<DMUI_ToggleDescriptor>();
			auto numeric = Support::MakeSized<DMUI_NumericDescriptor>();
			numeric.type = DMUI_NUMERIC_TYPE_S32;
			numeric.presentation = DMUI_NUMERIC_PRESENTATION_INPUT;

			std::array<DMUI_FieldDeclaration, 2> fields{};
			for (auto& field : fields)
			{
				field = Support::MakeSized<DMUI_FieldDeclaration>();
				field.pageId = "page";
			}
			fields[0].kind = DMUI_FIELD_KIND_TOGGLE;
			fields[0].id = fields[0].label = "enabled";
			fields[0].descriptor = &toggle;
			fields[1].kind = DMUI_FIELD_KIND_NUMERIC;
			fields[1].id = fields[1].label = "count";
			fields[1].descriptor = &numeric;
			std::string rejected;
			require(FieldRegistry::Declare(client, fields.data(), 2, rejected) == DMUI_RESULT_OK,
				"the fields were not declared");

			{
				support::presentation::ImGuiFrame frame;
				const auto& api = UI::API();
				auto result = Support::MakeSized<DMUI_FieldResult>();
				uint8_t narrow{};
				uint32_t wide{};
				int64_t count64{};
				int32_t count{};
				require(api.field(client, "enabled", &narrow, sizeof(narrow), nullptr, &result) ==
							DMUI_RESULT_INVALID_ARGUMENT &&
						api.field(client, "count", &count64, sizeof(count64), nullptr, &result) ==
							DMUI_RESULT_INVALID_ARGUMENT,
					"a value of the wrong size reached the control");
				require(api.field(client, "enabled", &wide, sizeof(wide), nullptr, &result) ==
							DMUI_RESULT_OK &&
						api.field(client, "count", &count, sizeof(count), nullptr, &result) ==
							DMUI_RESULT_OK,
					"a value of the declared size was refused");
			}
			std::string none;
			(void)FieldRegistry::Declare(client, nullptr, 0, none);
		});

		runner.test("wrapped tooltip text keeps a readable width from its first frame", [] {
			support::ImGuiTestContext imgui;
			auto options = Support::MakeSized<DMUI_TextOptions>();
			options.flags = DMUI_TEXT_OPTION_WRAP;
			const std::string help(12, 'w');
			const auto text = help + " " + help + " " + help;
			for (int frame = 0; frame < 3; ++frame)
			{
				imgui.BeginWindow("##TooltipOwner");
				require(ImGui::BeginTooltip(), "the tooltip did not open");
				DrawTextSpans(text, {}, options);
				const auto width = ImGui::GetItemRectSize().x;
				ImGui::EndTooltip();
				imgui.EndWindow();
				require(width > ImGui::CalcTextSize(help.c_str()).x * 2.0f,
					"tooltip text broke after every word");
			}
		});
	}
}
