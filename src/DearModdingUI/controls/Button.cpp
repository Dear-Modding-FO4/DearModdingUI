#include <DearModdingUI/controls/Button.h>

#include <DearModdingUI/controls/Controls.h>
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
		[[nodiscard]] ImVec4 Mixed(ImVec4 a_color, float a_toward, float a_amount) noexcept
		{
			return {
				a_color.x + (a_toward - a_color.x) * a_amount,
				a_color.y + (a_toward - a_color.y) * a_amount,
				a_color.z + (a_toward - a_color.z) * a_amount,
				a_color.w
			};
		}

		// Dark text on a light accent, light text on a dark one.
		[[nodiscard]] ImVec4 TextOn(const ImVec4& a_fill) noexcept
		{
			const auto luminance =
				0.299f * a_fill.x + 0.587f * a_fill.y + 0.114f * a_fill.z;
			return luminance > 0.55f ?
				ImVec4{ 0.05f, 0.05f, 0.05f, 1.0f } :
				ImVec4{ 0.95f, 0.95f, 0.95f, 1.0f };
		}

		struct StyleColors
		{
			explicit StyleColors(DMUI_ButtonStyle a_style) noexcept
			{
				if (a_style == DMUI_BUTTON_STYLE_PRIMARY)
				{
					const auto accent = Theme::colors::Accent();
					m_text = TextOn(accent);
					ImGui::PushStyleColor(ImGuiCol_Button, accent);
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Mixed(accent, 1.0f, 0.15f));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, Mixed(accent, 0.0f, 0.15f));
					m_pushed = 3;
				}
				else if (a_style == DMUI_BUTTON_STYLE_SUBTLE)
				{
					ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{});
					m_pushed = 1;
				}
			}

			~StyleColors() noexcept
			{
				ImGui::PopStyleColor(m_pushed);
			}

			StyleColors(const StyleColors&) = delete;
			StyleColors& operator=(const StyleColors&) = delete;

			[[nodiscard]] ImU32 Text() const noexcept
			{
				return m_pushed == 3 ?
					ImGui::GetColorU32(m_text) :
					ImGui::GetColorU32(ImGuiCol_Text);
			}

		private:
			ImVec4 m_text;
			int m_pushed{};
		};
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
		bool pressed{};
		{
			const StyleColors colors{ a_button.style };
			pressed = ImGui::Button("##Button", size);
			const ImRect bounds{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
			const ImVec4 clip{ bounds.Min.x, bounds.Min.y, bounds.Max.x, bounds.Max.y };
			(void)DrawIconText(
				{ bounds.GetCenter().x - layout.contentWidth * 0.5f, bounds.Min.y },
				bounds.GetHeight(),
				a_button.glyph,
				label,
				colors.Text(),
				&clip);
		}
		ImGui::EndDisabled();
		ImGui::PopID();
		if (a_button.tooltip)
			Tooltip::Item(a_button.tooltip);
		return pressed && a_button.enabled;
	}
}
