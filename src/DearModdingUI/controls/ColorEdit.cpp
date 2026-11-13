#include <DearModdingUI/controls/ColorEdit.h>

#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace DearModdingUI
{
	namespace
	{
		constexpr uint32_t kAlphaMask{ 0xFFu };

		// Without alpha the byte stays the one the color had.
		[[nodiscard]] uint32_t WithAlpha(uint32_t a_rgba, uint32_t a_from, bool a_alpha) noexcept
		{
			return a_alpha ? a_rgba : (a_rgba & ~kAlphaMask) | (a_from & kAlphaMask);
		}

		[[nodiscard]] std::string PresetTooltip(const DMUI_ColorPreset& a_preset)
		{
			std::string text{ a_preset.name ? a_preset.name : "" };
			if (a_preset.tooltip && a_preset.tooltip[0] != '\0')
			{
				if (!text.empty())
					text += '\n';
				text += a_preset.tooltip;
			}
			return text;
		}

		// The color of the swatch pressed, if one was.
		[[nodiscard]] std::optional<uint32_t> DrawPresets(
			const DMUI_ColorEditDescriptor& a_color,
			std::span<const DMUI_ColorPreset> a_presets,
			uint32_t a_current)
		{
			if (a_presets.empty())
				return std::nullopt;
			if (a_color.presetsLabel && a_color.presetsLabel[0] != '\0')
				ImGui::TextDisabled("%s", a_color.presetsLabel);

			const auto alpha = (a_color.flags & DMUI_COLOR_EDIT_ALPHA) != 0;
			const auto& style = ImGui::GetStyle();
			const auto size = ImGui::GetFrameHeight();
			const auto right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			const auto currentKey = WithAlpha(a_current, 0, alpha);
			std::optional<uint32_t> pressed;
			for (size_t index = 0; index < a_presets.size(); ++index)
			{
				const auto& preset = a_presets[index];
				if (index != 0 &&
					ImGui::GetItemRectMax().x + style.ItemSpacing.x + size <= right)
					ImGui::SameLine();
				ImGui::PushID(static_cast<int>(index));
				const auto picked = ImGui::ColorButton(
					"##Preset",
					Theme::UnpackRGBA(preset.rgba),
					ImGuiColorEditFlags_NoTooltip |
						(alpha ? ImGuiColorEditFlags_None : ImGuiColorEditFlags_NoAlpha),
					{ size, size });
				if (Tooltip::IsDueForLastItem())
					Tooltip::Item(PresetTooltip(preset));
				if (WithAlpha(preset.rgba, 0, alpha) == currentKey)
				{
					ImGui::GetWindowDrawList()->AddRect(
						ImGui::GetItemRectMin(),
						ImGui::GetItemRectMax(),
						ImGui::GetColorU32(ImGuiCol_CheckMark),
						style.FrameRounding,
						0,
						2.0f);
				}
				ImGui::PopID();
				if (picked)
				{
					pressed = WithAlpha(preset.rgba, a_current, alpha);
					break;
				}
			}
			return pressed;
		}
	}

	DMUI_Result ValidateColorEdit(const DMUI_ColorEditDescriptor& a_color) noexcept
	{
		return (a_color.flags & ~DMUI_COLOR_EDIT_ALPHA) != 0 ||
				a_color.presetCount > DMUI_COLOR_EDIT_MAX_PRESETS ?
			DMUI_RESULT_INVALID_ARGUMENT :
			DMUI_RESULT_OK;
	}

	DMUI_ColorEditResult DrawColorEdit(
		const DMUI_ColorEditDescriptor& a_color,
		std::span<const DMUI_ColorPreset> a_presets)
	{
		auto result = Support::MakeSized<DMUI_ColorEditResult>();
		result.rgba = a_color.rgba;
		const auto alpha = (a_color.flags & DMUI_COLOR_EDIT_ALPHA) != 0;

		// A change ends its edit on the first frame nothing is held, which it
		// may already be, as for a pasted value.
		static ImGuiID pendingEdit{};
		ImGui::PushID(a_color.id);
		const auto id = ImGui::GetID("Color");
		auto color = Theme::UnpackRGBA(a_color.rgba);
		constexpr auto flags =
			ImGuiColorEditFlags_DisplayRGB |
			ImGuiColorEditFlags_InputRGB |
			ImGuiColorEditFlags_PickerHueBar;
		ImGui::SetNextItemWidth(-FLT_MIN);
		const auto edited = alpha ?
			ImGui::ColorEdit4("##Color", &color.x, flags | ImGuiColorEditFlags_AlphaBar) :
			ImGui::ColorEdit3("##Color", &color.x, flags | ImGuiColorEditFlags_NoAlpha);
		auto completed = ImGui::IsItemDeactivatedAfterEdit();
		if (edited)
			result.rgba = WithAlpha(Theme::PackRGBA(color), a_color.rgba, alpha);
		if (const auto swatch = DrawPresets(a_color, a_presets, result.rgba))
		{
			result.rgba = *swatch;
			completed = true;
			pendingEdit = 0;
		}
		ImGui::PopID();

		if (result.rgba != a_color.rgba)
		{
			result.changed = 1u;
			if (!completed)
				pendingEdit = id;
		}
		if (pendingEdit == id && !ImGui::IsAnyItemActive())
		{
			completed = true;
			pendingEdit = 0;
		}
		result.completed = completed ? 1u : 0u;
		return result;
	}
}
