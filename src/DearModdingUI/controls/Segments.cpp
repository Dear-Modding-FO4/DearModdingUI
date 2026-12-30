#include <DearModdingUI/controls/Segments.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/presentation/Layout.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>

namespace DearModdingUI
{
	namespace
	{
		[[nodiscard]] InlineIconLayout ContentLayout(const Segment& a_segment) noexcept
		{
			const auto text = ImGui::CalcTextSize(a_segment.label);
			return DecideInlineIconLayout(
				HasIconGlyph(a_segment.glyph), text.x, text.y,
				ImGui::GetFontSize(), ImGui::GetStyle().ItemInnerSpacing.x);
		}

		[[nodiscard]] size_t ColumnCount(
			std::span<const Segment> a_segments,
			float a_width,
			float a_gap) noexcept
		{
			auto widest = 0.0f;
			for (const auto& segment : a_segments)
				widest = (std::max)(widest, ContentLayout(segment).contentWidth);
			widest += ImGui::GetStyle().FramePadding.x * 2.0f;
			// Only full rows, so three that do not fit side by side stack.
			auto columns = a_segments.size();
			while (columns > 1 &&
				(a_segments.size() % columns != 0 ||
					(widest + a_gap) * static_cast<float>(columns) > a_width + a_gap))
				--columns;
			return columns;
		}

		void DrawSelection(const ImRect& a_pill, float a_rounding) noexcept
		{
			const auto accent = Theme::colors::Accent();
			auto* list = ImGui::GetWindowDrawList();
			list->AddRectFilled(a_pill.Min, a_pill.Max,
				ImGui::GetColorU32(Theme::WithOpacity(accent, Theme::ActiveLook().segment.fillOpacity)),
				a_rounding);
			list->AddRect(a_pill.Min, a_pill.Max,
				ImGui::GetColorU32(Theme::WithOpacity(accent, Theme::ActiveLook().segment.outlineOpacity)),
				a_rounding);
		}
	}

	std::optional<size_t> DrawSegments(
		const char* a_id,
		std::span<const Segment> a_segments,
		std::optional<size_t> a_selected) noexcept
	{
		if (a_segments.empty() || ImGui::GetCurrentWindow()->SkipItems)
			return std::nullopt;
		const auto& style = ImGui::GetStyle();
		const auto inset = Theme::ActiveLook().segment.inset * Theme::Scale();
		const auto gap = inset * 2.0f;
		const auto start = ImGui::GetCursorScreenPos();
		const auto width = ImGui::GetContentRegionAvail().x;
		const auto columns = ColumnCount(a_segments, width - gap, gap);
		const auto rows = (a_segments.size() + columns - 1) / columns;
		const auto rowHeight = ImGui::GetFrameHeight();
		const ImVec2 size{ width, rowHeight * static_cast<float>(rows) };
		const ImVec2 cell{
			(std::max)((width - gap * static_cast<float>(columns)) / static_cast<float>(columns), 1.0f),
			rowHeight - gap
		};
		const auto cellRect = [&](float a_column, float a_row) -> ImRect {
			const ImVec2 min{
				start.x + inset + (cell.x + gap) * a_column,
				start.y + inset + rowHeight * a_row
			};
			return { min, { min.x + cell.x, min.y + cell.y } };
		};
		const auto rounding = (std::max)(style.FrameRounding - inset, 0.0f);

		ImGui::PushID(a_id);
		ImGui::BeginGroup();
		auto* list = ImGui::GetWindowDrawList();
		list->AddRectFilled(start, { start.x + size.x, start.y + size.y },
			ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
		if (style.FrameBorderSize > 0.0f)
			list->AddRect(start, { start.x + size.x, start.y + size.y },
				ImGui::GetColorU32(ImGuiCol_Border), style.FrameRounding, 0, style.FrameBorderSize);
		if (a_selected && *a_selected < a_segments.size())
			// It moves in cells, so a resized or shifted track carries it along.
			DrawSelection(
				cellRect(
					Motion::Ease(ImGui::GetID("Column"),
						static_cast<float>(*a_selected % columns), Motion::kGlideRate),
					Motion::Ease(ImGui::GetID("Row"),
						static_cast<float>(*a_selected / columns), Motion::kGlideRate)),
				rounding);

		std::optional<size_t> pressed;
		for (size_t index = 0; index < a_segments.size(); ++index)
		{
			const auto& segment = a_segments[index];
			const auto rect = cellRect(
				static_cast<float>(index % columns), static_cast<float>(index / columns));
			ImGui::PushID(static_cast<int>(index));
			ImGui::BeginDisabled(!segment.enabled);
			ImGui::SetCursorScreenPos(rect.Min);
			if (ImGui::InvisibleButton("##Segment", cell, ImGuiButtonFlags_EnableNav))
				pressed = index;
			ControllerNavigation::FocusSelectedItem(a_selected == index);
			ShowPressCursor();
			const auto id = ImGui::GetItemID();
			const auto hover = Motion::Hover(id, ImGui::IsItemHovered());
			const auto chosen = Motion::Ease(
				ImHashStr("Chosen", 0, id), a_selected == index, Motion::kSelectRate);
			ImGui::PushStyleColor(ImGuiCol_Text, ImLerp(
				ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
				ImGui::GetStyleColorVec4(ImGuiCol_Text),
				(std::max)(chosen, hover * 0.7f)));
			const auto covered = Theme::IsSolidFill(Theme::ActiveLook().segment.fillOpacity) ?
				chosen : 0.0f;
			const auto* label = segment.label;
			const auto text = ImGui::CalcTextSize(label);
			const auto padding = (std::min)(style.FramePadding.x, cell.x * 0.25f);
			const auto content = ContentLayout(segment);
			const auto x = (std::max)(
				rect.GetCenter().x - content.contentWidth * 0.5f, rect.Min.x + padding);
			DrawCenteredIcon(
				list,
				segment.glyph,
				{ { x, rect.Min.y }, { x + ImGui::GetFontSize(), rect.Max.y } },
				ImGui::GetFontSize(),
				ImGui::ColorConvertFloat4ToU32(Theme::TextOnAccent(
					ImGui::ColorConvertU32ToFloat4(IconColor(
						ImGui::GetColorU32(ImGuiCol_Text),
						ImLerp(0.5f, 1.0f, (std::max)(chosen, hover * 0.7f)))),
					covered)));
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextOnAccent(
				ImGui::GetStyleColorVec4(ImGuiCol_Text), covered));
			ImGui::RenderTextEllipsis(
				list,
				{ x + content.textOffset, rect.GetCenter().y - text.y * 0.5f },
				{ rect.Max.x - padding * 0.5f, rect.Max.y },
				rect.Max.x - padding * 0.5f,
				label,
				label + ImStrlen(label),
				&text);
			ImGui::PopStyleColor(2);
			ImGui::EndDisabled();
			if (segment.tooltip && segment.tooltip[0] != '\0')
				Tooltip::Item(segment.tooltip);
			ImGui::PopID();
		}
		ImGui::SetCursorScreenPos(start);
		ImGui::Dummy(size);
		ImGui::EndGroup();
		ImGui::PopID();
		return pressed;
	}
}
