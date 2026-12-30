#include <DearModdingUI/controls/PaneFrame.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/presentation/Theme.h>

#include <cfloat>

namespace DearModdingUI
{
	ImVec2 DrawPaneFrame(float a_padding) noexcept
	{
		if (Theme::ActiveLook().shape.layout != Theme::MenuLayout::kBoxes)
			return { -FLT_MIN, -FLT_MIN };
		const auto origin = ImGui::GetCursorScreenPos();
		const auto size = ImGui::GetContentRegionAvail();
		const ImRect box{ origin, { origin.x + size.x, origin.y + size.y } };
		DrawBox(box);
		const auto thickness = SeparatorThickness(2.0f);
		const ImVec2 inset{ thickness * 2.0f + a_padding, thickness * 6.0f + a_padding };
		PlaceRowContent({ origin.x + inset.x, origin.y + inset.y });
		return { size.x - inset.x * 2.0f, size.y - inset.y * 2.0f };
	}

	void DrawBox(const ImRect& a_box) noexcept
	{
		const auto thickness = SeparatorThickness(2.0f);
		const auto tick = thickness * 4.0f;
		const auto color = ImGui::GetColorU32(Theme::colors::Accent());
		auto* list = ImGui::GetWindowDrawList();
		list->AddRectFilled(a_box.Min, a_box.Max, ImGui::GetColorU32(ImGuiCol_WindowBg));
		for (const auto top : { true, false })
		{
			const auto line = top ? a_box.Min.y : a_box.Max.y - thickness;
			const auto side = top ? a_box.Min.y : a_box.Max.y - tick;
			list->AddRectFilled({ a_box.Min.x, line }, { a_box.Max.x, line + thickness }, color);
			for (const auto x : { a_box.Min.x, a_box.Max.x - thickness })
				list->AddRectFilled({ x, side }, { x + thickness, side + tick }, color);
		}
	}
}
