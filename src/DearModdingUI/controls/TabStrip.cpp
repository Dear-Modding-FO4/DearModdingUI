#include <DearModdingUI/controls/TabStrip.h>

#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/host/ControllerNavigation.h>

#include <algorithm>
#include <vector>

namespace DearModdingUI
{
	TabStripResult DrawTabStrip(
		const char* a_id,
		std::span<const Segment> a_tabs,
		size_t a_open,
		const TabStripOptions& a_options) noexcept
	{
		TabStripResult result;
		if (a_open >= a_tabs.size())
			return result;
		std::vector<float> widths;
		widths.reserve(a_tabs.size());
		for (const auto& tab : a_tabs)
			widths.push_back(ImGui::CalcTextSize(tab.label).x);

		auto first = a_open;
		auto last = a_open;
		auto total = widths[a_open];
		for (auto grew = true; grew;)
		{
			grew = false;
			if (last + 1 < widths.size() &&
				total + a_options.gap + widths[last + 1] <= a_options.width)
			{
				total += a_options.gap + widths[++last];
				grew = true;
			}
			if (first > 0 && total + a_options.gap + widths[first - 1] <= a_options.width)
			{
				total += a_options.gap + widths[--first];
				grew = true;
			}
		}

		auto x = a_options.origin.x + (a_options.width - total) * 0.5f;
		if (a_options.anchorX)
		{
			x = *a_options.anchorX - widths[a_open] * 0.5f;
			for (auto index = first; index < a_open; ++index)
				x -= widths[index] + a_options.gap;
		}
		x = ImFloor(std::clamp(x, a_options.origin.x,
			(std::max)(a_options.origin.x, a_options.origin.x + a_options.width - total)));

		const auto height = ImGui::GetFontSize();
		auto* list = ImGui::GetWindowDrawList();
		ImGui::PushID(a_id);
		for (auto index = first; index <= last; ++index)
		{
			const auto open = index == a_open;
			ImGui::PushID(static_cast<int>(index));
			ImGui::SetCursorScreenPos({ x, a_options.origin.y });
			if (ImGui::InvisibleButton(
					"##Tab", { (std::max)(widths[index], 1.0f), height }, ImGuiButtonFlags_EnableNav))
				result.pressed = index;
			ControllerNavigation::FocusSelectedItem(open);
			ShowPressCursor();
			const auto lit = open ? 1.0f :
				Motion::Hover(ImGui::GetItemID(), ImGui::IsItemHovered());
			list->AddText({ x, a_options.origin.y },
				ImGui::GetColorU32(ImLerp(
					ImGui::GetStyleColorVec4(a_options.restColor),
					ImGui::GetStyleColorVec4(ImGuiCol_Text), lit)),
				a_tabs[index].label);
			if (open)
				result.open = { ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
			ImGui::PopID();
			x += widths[index] + a_options.gap;
		}
		ImGui::PopID();
		return result;
	}
}
