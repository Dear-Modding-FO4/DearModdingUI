#include <DearModdingUI/controls/PaneFrame.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/presentation/Theme.h>

namespace DearModdingUI
{
	PaneFrame DrawPaneFrame(float a_padding) noexcept
	{
		if (!Theme::ActiveLook().shape.framedPanes)
			return {};
		const auto origin = ImGui::GetCursorScreenPos();
		const auto size = ImGui::GetContentRegionAvail();
		const ImRect box{ origin, { origin.x + size.x, origin.y + size.y } };
		const auto thickness = SeparatorThickness(2.0f);
		const auto tick = thickness * 4.0f;
		const auto color = ImGui::GetColorU32(Theme::colors::Accent());
		auto* list = ImGui::GetWindowDrawList();
		list->AddRectFilled(box.Min, box.Max, ImGui::GetColorU32(ImGuiCol_WindowBg));
		for (const auto top : { true, false })
		{
			const auto line = top ? box.Min.y : box.Max.y - thickness;
			const auto side = top ? box.Min.y : box.Max.y - tick;
			list->AddRectFilled({ box.Min.x, line }, { box.Max.x, line + thickness }, color);
			for (const auto x : { box.Min.x, box.Max.x - thickness })
				list->AddRectFilled({ x, side }, { x + thickness, side + tick }, color);
		}
		const ImVec2 inset{ thickness * 2.0f + a_padding, tick * 1.5f + a_padding };
		PlaceRowContent({ origin.x + inset.x, origin.y + inset.y });
		return { box, { size.x - inset.x * 2.0f, size.y - inset.y * 2.0f } };
	}
}
