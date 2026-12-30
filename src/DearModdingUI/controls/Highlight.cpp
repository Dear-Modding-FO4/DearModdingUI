#include <DearModdingUI/controls/Highlight.h>

#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/presentation/Theme.h>

#include <algorithm>

namespace DearModdingUI
{
	namespace
	{
		void Fill(
			const ImRect& a_rect,
			float a_visibility,
			bool a_selected,
			float a_press) noexcept
		{
			if (a_visibility <= 0.0f)
				return;
			const auto& look = Theme::ActiveLook().highlight;
			const auto shade = (a_selected ? look.selectedShade : 1.0f) *
				ImLerp(1.0f, look.pressedShade, a_press);
			const auto accent = Theme::colors::Accent();
			const auto opacity = look.fillOpacity * a_visibility *
				(a_selected ? 1.0f : look.hoverRatio) * ImLerp(1.0f, look.pressBoost, a_press);
			auto* list = ImGui::GetWindowDrawList();
			list->AddRectFilled(
				a_rect.Min,
				a_rect.Max,
				ImGui::GetColorU32(ImVec4{
					accent.x * shade, accent.y * shade, accent.z * shade, opacity }),
				ImGui::GetStyle().FrameRounding);
			if (!a_selected)
				return;
			const auto width = look.barWidth * Theme::Scale();
			const auto inset = a_rect.GetHeight() * look.barInset;
			list->AddRectFilled(
				{ a_rect.Min.x, a_rect.Min.y + inset },
				{ a_rect.Min.x + width, a_rect.Max.y - inset },
				ImGui::GetColorU32(Theme::WithOpacity(accent, a_visibility)),
				width * 0.5f);
		}
	}

	void DrawRowHover(
		ImGuiID a_row,
		const ImRect& a_rect,
		bool a_hovered,
		bool a_held) noexcept
	{
		const auto* window = ImGui::GetCurrentWindowRead();
		const auto shape = ImHashStr("RowHover", 0, window->ID);
		auto& storage = *ImGui::GetStateStorage();
		const auto row = static_cast<int>(a_row);
		if (a_hovered)
			storage.SetInt(shape, row);
		else if (storage.GetInt(shape) != row)
			return;
		const auto visibility = Motion::Ease(
			ImHashStr("Shown", 0, shape), a_hovered ? 1.0f : 0.0f, Motion::kHoverRate, 0.0f);
		if (visibility <= 0.0f)
		{
			storage.SetInt(shape, 0);
			return;
		}
		const auto press = Motion::Ease(
			ImHashStr("Press", 0, shape), a_held ? 1.0f : 0.0f, Motion::kHoverRate, 0.0f);
		Fill(Motion::Glide(ImHashStr("Rect", 0, shape), a_rect), visibility, false, press);
	}

	RowResult DrawRowItem(
		const char* a_id,
		bool a_selected,
		float a_height,
		ImGuiSelectableFlags a_flags) noexcept
	{
		auto* window = ImGui::GetCurrentWindow();
		const auto origin = ImGui::GetCursorScreenPos();
		const auto width = (std::max)(ImGui::GetContentRegionAvail().x, 0.0f);
		for (const auto color : { ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive })
			ImGui::PushStyleColor(color, ImVec4{});
		RowResult row;
		row.pressed = ImGui::Selectable(a_id, a_selected, a_flags, { width, a_height });
		ImGui::PopStyleColor(3);
		const auto hovered = ImGui::IsItemHovered();
		const auto disabled = (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0;
		if (disabled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetMouseCursor(ImGuiMouseCursor_NotAllowed);

		row.rect = { { origin.x, ImGui::GetItemRectMin().y },
			{ origin.x + width, ImGui::GetItemRectMax().y } };
		if (!ImGui::IsItemVisible())
			return row;
		auto fill = row.rect;
		// A side that ends with the list lights up to the list's edge.
		const auto inList = !ImGui::GetCurrentTable();
		if (inList && origin.x <= window->WorkRect.Min.x + 0.5f)
			fill.Min.x = window->InnerRect.Min.x;
		if (inList && origin.x + width >= window->WorkRect.Max.x - 0.5f)
			fill.Max.x = window->InnerRect.Max.x;
		ImGui::PushClipRect(
			{ (std::max)(window->InnerRect.Min.x, window->OuterRectClipped.Min.x),
				window->ClipRect.Min.y },
			{ (std::min)(window->InnerRect.Max.x, window->OuterRectClipped.Max.x),
				window->ClipRect.Max.y },
			false);
		const auto id = ImGui::GetItemID();
		row.glow = Motion::Hover(id, hovered);
		const auto selected = Motion::Ease(id, a_selected, Motion::kSelectRate);
		if (Theme::IsSolidFill(Theme::ActiveLook().highlight.fillOpacity))
			row.covered = selected;
		Fill(fill, selected, true, 0.0f);
		DrawRowHover(id, fill, hovered, hovered && ImGui::IsItemActive());
		ImGui::PopClipRect();
		return row;
	}

	ImVec4 TextOnRow(const RowResult& a_row, const ImVec4& a_text) noexcept
	{
		return Theme::TextOnAccent(a_text, a_row.covered);
	}

	ImU32 TextOnRow(const RowResult& a_row, ImU32 a_text) noexcept
	{
		return ImGui::ColorConvertFloat4ToU32(
			TextOnRow(a_row, ImGui::ColorConvertU32ToFloat4(a_text)));
	}

	void ShowPressCursor() noexcept
	{
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetMouseCursor((ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0 ?
				ImGuiMouseCursor_NotAllowed : ImGuiMouseCursor_Hand);
	}
}
