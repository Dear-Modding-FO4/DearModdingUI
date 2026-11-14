#include <DearModdingUI/controls/Choice.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>

namespace DearModdingUI
{
	namespace
	{
		[[nodiscard]] const char* Text(const char* a_text) noexcept
		{
			return a_text ? a_text : "";
		}

		void ShowTooltip(const DMUI_ChoiceOption& a_option) noexcept
		{
			if (a_option.tooltip && a_option.tooltip[0] != '\0')
				Tooltip::Item(a_option.tooltip);
		}

		// In a popup the frame reaches past the text; in a list it holds it.
		[[nodiscard]] bool DrawRow(
			const DMUI_ChoiceOption& a_option,
			bool a_selected,
			bool a_list) noexcept
		{
			const auto textX = ImGui::GetCursorScreenPos().x +
				(a_list ? ImGui::GetStyle().FramePadding.x : 0.0f);
			ImGui::BeginDisabled(a_option.enabled == 0);
			const auto pressed = ImGui::Selectable(
				"##Option",
				a_selected,
				a_list ? ImGuiSelectableFlags_NoPadWithHalfSpacing : ImGuiSelectableFlags_None,
				{ 0.0f, a_list ? ImGui::GetFrameHeight() : 0.0f });
			ImGui::EndDisabled();
			if (a_selected)
				ImGui::SetItemDefaultFocus();
			ShowTooltip(a_option);

			// Drawn apart from the item so "##" in a label shows verbatim.
			const auto min = ImGui::GetItemRectMin();
			const auto max = ImGui::GetItemRectMax();
			const ImVec4 clip{ min.x, min.y, max.x, max.y };
			const auto offset = (std::max)((max.y - min.y - ImGui::GetFontSize()) * 0.5f, 0.0f);
			auto color = ImGui::GetStyleColorVec4(ImGuiCol_Text);
			if (a_option.enabled == 0)
				color.w *= ImGui::GetStyle().DisabledAlpha;
			ImGui::GetWindowDrawList()->AddText(
				ImGui::GetFont(),
				ImGui::GetFontSize(),
				{ textX, min.y + offset },
				ImGui::GetColorU32(color),
				Text(a_option.label),
				nullptr,
				0.0f,
				&clip);
			return pressed && a_option.enabled != 0;
		}

		[[nodiscard]] int DrawDropdown(
			const DMUI_ChoiceDescriptor& a_choice,
			std::span<const DMUI_ChoiceOption> a_options,
			bool a_matched) noexcept
		{
			int picked{ -1 };
			const auto* preview = a_matched ?
				Text(a_options[static_cast<size_t>(a_choice.selected)].label) :
				Text(a_choice.unmatchedLabel);
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (!ImGui::BeginCombo("##Choice", preview))
				return picked;
			for (size_t index = 0; index < a_options.size(); ++index)
			{
				ImGui::PushID(static_cast<int>(index));
				if (DrawRow(a_options[index], static_cast<int32_t>(index) == a_choice.selected, false))
					picked = static_cast<int>(index);
				ImGui::PopID();
			}
			ImGui::EndCombo();
			return picked;
		}

		[[nodiscard]] int DrawList(
			const DMUI_ChoiceDescriptor& a_choice,
			std::span<const DMUI_ChoiceOption> a_options) noexcept
		{
			int picked{ -1 };
			for (size_t index = 0; index < a_options.size(); ++index)
			{
				ImGui::PushID(static_cast<int>(index));
				if (DrawRow(a_options[index], static_cast<int32_t>(index) == a_choice.selected, true))
					picked = static_cast<int>(index);
				ImGui::PopID();
			}
			return picked;
		}

		// Equal cells, so a run of options reads as one control.
		[[nodiscard]] int DrawButtons(
			const DMUI_ChoiceDescriptor& a_choice,
			std::span<const DMUI_ChoiceOption> a_options)
		{
			const auto& style = ImGui::GetStyle();
			const auto available = ImGui::GetContentRegionAvail().x;
			auto widest = 0.0f;
			for (const auto& option : a_options)
				widest = (std::max)(widest, ImGui::CalcTextSize(Text(option.label)).x);
			widest += style.FramePadding.x * 2.0f;
			const auto fit = std::floor((available + style.ItemSpacing.x) /
				(std::max)(widest + style.ItemSpacing.x, 1.0f));
			const auto columns = (std::clamp)(
				static_cast<size_t>((std::max)(fit, 1.0f)), size_t{ 1 }, a_options.size());
			const auto width = (available - style.ItemSpacing.x * static_cast<float>(columns - 1)) /
				static_cast<float>(columns);

			int picked{ -1 };
			for (size_t index = 0; index < a_options.size(); ++index)
			{
				if (index % columns != 0)
					ImGui::SameLine();
				ImGui::PushID(static_cast<int>(index));
				const auto& option = a_options[index];
				if (DrawButton({
						.label = Text(option.label),
						.tooltip = option.tooltip && option.tooltip[0] != '\0' ? option.tooltip : nullptr,
						.enabled = option.enabled != 0,
						.width = width,
						.style = static_cast<int32_t>(index) == a_choice.selected ?
							DMUI_BUTTON_STYLE_PRIMARY :
							DMUI_BUTTON_STYLE_DEFAULT
					}))
					picked = static_cast<int>(index);
				ImGui::PopID();
			}
			return picked;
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
			if (!a_options.empty())
				picked = DrawButtons(a_choice, a_options);
			break;
		case DMUI_CHOICE_PRESENTATION_LIST:
			picked = DrawList(a_choice, a_options);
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
