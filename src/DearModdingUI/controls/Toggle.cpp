#include <DearModdingUI/controls/Toggle.h>

#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

namespace DearModdingUI
{
	DMUI_ToggleResult DrawToggle(const DMUI_ToggleDescriptor& a_toggle)
	{
		auto result = Support::MakeSized<DMUI_ToggleResult>();
		result.value = a_toggle.value;

		auto value = a_toggle.value != 0;
		ImGui::PushID(a_toggle.id);
		auto edited = ImGui::Checkbox("##Toggle", &value);
		if (a_toggle.label && a_toggle.label[0] != '\0')
		{
			const auto& style = ImGui::GetStyle();
			ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
			const auto text = ImGui::CalcTextSize(a_toggle.label);
			const auto origin = ImGui::GetCursorScreenPos();
			// Drawn apart from the item so "##" in a label shows verbatim.
			if (ImGui::InvisibleButton("##Label", { text.x, ImGui::GetFrameHeight() }))
			{
				value = !value;
				edited = true;
			}
			ImGui::GetWindowDrawList()->AddText(
				{ origin.x, origin.y + style.FramePadding.y },
				ImGui::GetColorU32(ImGuiCol_Text),
				a_toggle.label);
		}
		ImGui::PopID();

		if (edited)
		{
			result.value = value ? 1u : 0u;
			result.changed = 1u;
			result.completed = 1u;
		}
		return result;
	}
}
