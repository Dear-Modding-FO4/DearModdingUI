#include <DearModdingUI/controls/Button.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/presentation/VisualDecisions.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>

namespace DearModdingUI
{
	namespace
	{
		// Dark text on a light accent, light text on a dark one.
		[[nodiscard]] ImVec4 TextOn(const ImVec4& a_fill) noexcept
		{
			const auto luminance =
				0.299f * a_fill.x + 0.587f * a_fill.y + 0.114f * a_fill.z;
			return luminance > 0.55f ?
				ImVec4{ 0.05f, 0.05f, 0.05f, 1.0f } :
				ImVec4{ 0.95f, 0.95f, 0.95f, 1.0f };
		}
	}

	ButtonColors ResolveButtonColors(DMUI_ButtonStyle a_style) noexcept
	{
		if (IsDisabledScope())
		{
			const auto gray = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
			return {
				a_style == DMUI_BUTTON_STYLE_SUBTLE ? Theme::WithOpacity(gray, 0.0f) : gray,
				gray,
				gray
			};
		}
		if (a_style == DMUI_BUTTON_STYLE_PRIMARY)
		{
			const auto accent = Theme::colors::Accent();
			return {
				accent,
				Theme::TowardColor(accent, { 1.0f, 1.0f, 1.0f, 1.0f }, 0.15f),
				Theme::TowardColor(accent, {}, 0.15f)
			};
		}
		const auto hovered = ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered);
		return {
			a_style == DMUI_BUTTON_STYLE_SUBTLE ?
				Theme::WithOpacity(hovered, 0.0f) :
				ImGui::GetStyleColorVec4(ImGuiCol_Button),
			hovered,
			ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive)
		};
	}

	float DrawButtonFill(
		ImGuiID a_id,
		const ImRect& a_bounds,
		const ButtonColors& a_colors,
		bool a_lit,
		bool a_held,
		ImDrawList* a_drawList) noexcept
	{
		const auto lit = Motion::Hover(a_id, a_lit);
		const auto press = Motion::Ease(
			ImHashStr("Press", 0, a_id), a_held, Motion::kHoverRate);
		a_drawList->AddRectFilled(
			a_bounds.Min,
			a_bounds.Max,
			ImGui::GetColorU32(ImLerp(
				ImLerp(a_colors.rest, a_colors.hovered, lit), a_colors.held, press)),
			ImGui::GetStyle().FrameRounding);
		return lit;
	}

	bool DrawButtonFrame(
		const char* a_id,
		const ImVec2& a_size,
		const ButtonColors& a_colors,
		float* a_glow) noexcept
	{
		for (const auto color : { ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive })
			ImGui::PushStyleColor(color, ImVec4{});
		const auto pressed = ImGui::Button(a_id, a_size);
		ImGui::PopStyleColor(3);
		ShowPressCursor();
		if (!ImGui::IsItemVisible())
			return pressed;
		const auto glow = DrawButtonFill(
			ImGui::GetItemID(),
			{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() },
			a_colors,
			ImGui::IsItemHovered(),
			ImGui::IsItemActive(),
			ImGui::GetWindowDrawList());
		if (a_glow)
			*a_glow = glow;
		return pressed;
	}

	bool DrawButton(const ButtonSpec& a_button) noexcept
	{
		const auto* window = ImGui::GetCurrentWindow();
		const auto* label = a_button.label ? a_button.label : "";
		const auto* id = a_button.id && a_button.id[0] ? a_button.id : label;
		if (!window || window->SkipItems)
			return false;

		const auto& style = ImGui::GetStyle();
		const auto textSize = ImGui::CalcTextSize(label);
		const auto layout = DecideInlineIconLayout(
			HasIconGlyph(a_button.glyph),
			textSize.x,
			textSize.y,
			ImGui::GetFontSize(),
			style.ItemSpacing.x);
		const ImVec2 size{
			a_button.width > 0.0f ?
				a_button.width :
				layout.contentWidth + style.FramePadding.x * 2.0f,
			ImGui::GetFrameHeight()
		};

		ImGui::PushID(id);
		ImGui::BeginDisabled(!a_button.enabled);
		const auto colors = ResolveButtonColors(a_button.style);
		const auto pressed = DrawButtonFrame("##Button", size, colors);
		const ImRect bounds{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
		const ImVec4 clip{ bounds.Min.x, bounds.Min.y, bounds.Max.x, bounds.Max.y };
		(void)DrawIconText(
			{ bounds.GetCenter().x - layout.contentWidth * 0.5f, bounds.Min.y },
			bounds.GetHeight(),
			a_button.glyph,
			label,
			a_button.style == DMUI_BUTTON_STYLE_PRIMARY ?
				ImGui::GetColorU32(TextOn(colors.rest)) :
				ImGui::GetColorU32(ImGuiCol_Text),
			&clip);
		ImGui::EndDisabled();
		ImGui::PopID();
		if (a_button.tooltip)
			Tooltip::Item(a_button.tooltip);
		return pressed && a_button.enabled;
	}
}
