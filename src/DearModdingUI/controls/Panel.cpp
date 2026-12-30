#include <DearModdingUI/controls/Panel.h>

#include <DearModdingUI/controls/Section.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cfloat>

namespace DearModdingUI
{
	bool BeginPanel(const PanelSpec& a_panel) noexcept
	{
		const auto fits = a_panel.height <= 0.0f;
		ImGuiChildFlags flags = ImGuiChildFlags_None;
		if (a_panel.background)
			flags |= ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding;
		if (fits)
		{
			// A clipped panel still measures, so the page's length holds still.
			flags |= ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize;
			if (a_panel.minimumHeight > 0.0f)
				ImGui::SetNextWindowSizeConstraints(
					{ 0.0f, a_panel.minimumHeight }, { FLT_MAX, FLT_MAX });
		}
		ImGui::PushStyleColor(
			ImGuiCol_ChildBg, a_panel.background ? Theme::PanelColor() : ImVec4{});
		ImGui::PushStyleColor(
			ImGuiCol_Border, { 1.0f, 1.0f, 1.0f, Theme::ActiveLook().surface.hairlineOpacity });
		ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, a_panel.background ? 1.0f : 0.0f);
		const auto visible = ImGui::BeginChild(
			a_panel.id,
			{ 0.0f, fits ? 0.0f : a_panel.height },
			flags,
			a_panel.scrollable ?
				ImGuiWindowFlags_None :
				ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(2);
		MarkSectionContentStart();
		return visible;
	}

	float EndPanel() noexcept
	{
		const auto* window = ImGui::GetCurrentWindow();
		const auto fits = (window->ChildFlags & ImGuiChildFlags_AutoResizeY) != 0;
		const auto content = window->DC.CursorMaxPos.y - window->DC.CursorStartPos.y +
			window->WindowPadding.y * 2.0f;
		const auto stretch = fits ? (std::max)(window->Size.y - content, 0.0f) : 0.0f;
		ImGui::EndChild();
		return stretch;
	}
}
