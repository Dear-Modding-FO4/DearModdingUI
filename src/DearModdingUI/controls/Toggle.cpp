#include <DearModdingUI/controls/Toggle.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>

namespace DearModdingUI
{
	namespace
	{
		// ImGui's box and click with a check mark that fades and grows in.
		[[nodiscard]] bool DrawBox(const char* a_id, bool& a_value) noexcept
		{
			const auto color = ImGui::GetStyleColorVec4(
				IsDisabledScope() ? ImGuiCol_Text : ImGuiCol_CheckMark);
			ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4{});
			const auto edited = ImGui::Checkbox(a_id, &a_value);
			ImGui::PopStyleColor();
			const auto mark = ImGui::IsItemVisible() ?
				Motion::Ease(ImGui::GetItemID(), a_value, Motion::kCheckRate) :
				0.0f;
			if (mark <= 0.0f)
				return edited;
			const auto square = ImGui::GetFrameHeight();
			const auto size = (square - (std::max)(std::floor(square / 6.0f), 1.0f) * 2.0f) *
				std::lerp(0.7f, 1.0f, mark);
			const auto min = ImGui::GetItemRectMin();
			const auto inset = (square - size) * 0.5f;
			if (Theme::ActiveLook().shape.squareChecks)
			{
				const auto edge = std::floor(square * 0.25f);
				ImGui::GetWindowDrawList()->AddRectFilled(
					{ min.x + edge, min.y + edge },
					{ min.x + square - edge, min.y + square - edge },
					ImGui::GetColorU32(Theme::WithOpacity(color, mark)));
				return edited;
			}
			ImGui::RenderCheckMark(
				ImGui::GetWindowDrawList(),
				{ min.x + inset, min.y + inset },
				ImGui::GetColorU32(Theme::WithOpacity(color, mark)),
				size);
			return edited;
		}
	}

	DMUI_ToggleResult DrawToggle(const DMUI_ToggleDescriptor& a_toggle)
	{
		auto result = Support::MakeSized<DMUI_ToggleResult>();
		result.value = a_toggle.value;

		auto value = a_toggle.value != 0;
		ImGui::PushID(a_toggle.id);
		auto edited = DrawBox("##Toggle", value);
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
