#include <DearModdingUI/controls/Choice.h>

#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/controls/Segments.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <cfloat>
#include <cstdint>
#include <optional>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		[[nodiscard]] const char* Text(const char* a_text) noexcept
		{
			return a_text ? a_text : "";
		}

		[[nodiscard]] bool DrawRow(
			const DMUI_ChoiceOption& a_option,
			bool a_selected) noexcept
		{
			ImGui::BeginDisabled(a_option.enabled == 0);
			const auto row = DrawRowItem("##Option", a_selected, ImGui::GetFrameHeight());
			if (a_selected)
				ImGui::SetItemDefaultFocus();

			// Drawn apart from the item so "##" in a label shows verbatim.
			const ImVec4 clip{ row.rect.Min.x, row.rect.Min.y, row.rect.Max.x, row.rect.Max.y };
			ImGui::GetWindowDrawList()->AddText(
				ImGui::GetFont(),
				ImGui::GetFontSize(),
				{ row.rect.Min.x + ImGui::GetStyle().FramePadding.x,
					row.rect.GetCenter().y - ImGui::GetFontSize() * 0.5f },
				TextOnRow(row, ImGui::GetColorU32(ImGuiCol_Text)),
				Text(a_option.label),
				nullptr,
				0.0f,
				&clip);
			ImGui::EndDisabled();
			if (a_option.tooltip && a_option.tooltip[0] != '\0')
				Tooltip::Item(a_option.tooltip);
			return row.pressed && a_option.enabled != 0;
		}

		[[nodiscard]] int DrawRows(
			const DMUI_ChoiceDescriptor& a_choice,
			std::span<const DMUI_ChoiceOption> a_options) noexcept
		{
			int picked{ -1 };
			for (size_t index = 0; index < a_options.size(); ++index)
			{
				ImGui::PushID(static_cast<int>(index));
				if (DrawRow(a_options[index], static_cast<int32_t>(index) == a_choice.selected))
					picked = static_cast<int>(index);
				ImGui::PopID();
			}
			return picked;
		}

		[[nodiscard]] int DrawDropdown(
			const DMUI_ChoiceDescriptor& a_choice,
			std::span<const DMUI_ChoiceOption> a_options,
			bool a_matched) noexcept
		{
			const auto* preview = a_matched ?
				Text(a_options[static_cast<size_t>(a_choice.selected)].label) :
				Text(a_choice.unmatchedLabel);
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (!ImGui::BeginCombo("##Choice", preview))
				return -1;
			int picked{};
			{
				const Motion::FadeScope fade{ ImGui::GetID("Fade"), Motion::kPopupSeconds };
				picked = DrawRows(a_choice, a_options);
			}
			ImGui::EndCombo();
			return picked;
		}

		[[nodiscard]] int DrawButtons(
			const DMUI_ChoiceDescriptor& a_choice,
			std::span<const DMUI_ChoiceOption> a_options)
		{
			std::vector<Segment> segments;
			segments.reserve(a_options.size());
			for (const auto& option : a_options)
				segments.push_back({ Text(option.label), option.tooltip, option.enabled != 0 });
			const auto pressed = DrawSegments("Segments", segments,
				a_choice.selected >= 0 ?
					std::optional{ static_cast<size_t>(a_choice.selected) } :
					std::nullopt);
			return pressed ? static_cast<int>(*pressed) : -1;
		}
	}

	DMUI_ChoiceResult DrawChoice(
		const DMUI_ChoiceDescriptor& a_choice,
		std::span<const DMUI_ChoiceOption> a_options)
	{
		auto result = Support::MakeSized<DMUI_ChoiceResult>();
		result.selected = a_choice.selected;

		const auto matched = a_choice.selected >= 0 &&
			static_cast<size_t>(a_choice.selected) < a_options.size();
		int picked{ -1 };
		ImGui::PushID(a_choice.id);
		ImGui::BeginDisabled(a_options.empty());
		switch (a_choice.presentation)
		{
		case DMUI_CHOICE_PRESENTATION_BUTTONS:
			picked = DrawButtons(a_choice, a_options);
			break;
		case DMUI_CHOICE_PRESENTATION_LIST:
			picked = DrawRows(a_choice, a_options);
			break;
		default:
			picked = DrawDropdown(a_choice, a_options, matched);
			break;
		}
		ImGui::EndDisabled();
		ImGui::PopID();

		if (picked >= 0 && picked != a_choice.selected)
		{
			result.selected = picked;
			result.changed = 1u;
			result.completed = 1u;
		}
		return result;
	}
}
