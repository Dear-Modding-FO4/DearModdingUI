#include <DearModdingUI/controls/KeyHints.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/CaseFold.h>

#include <imgui/imgui.h>

namespace DearModdingUI
{
	namespace
	{
		struct HintMetrics
		{
			float keyWidth;
			float labelGap;
			float width;
		};

		// Wider than the gap to the label, so each label belongs to its key.
		[[nodiscard]] float GroupGap() noexcept
		{
			return ImGui::GetFontSize() * 1.25f;
		}

		[[nodiscard]] HintMetrics Measure(const KeyHint& a_hint) noexcept
		{
			const auto& style = ImGui::GetStyle();
			const auto keyWidth = ImGui::CalcTextSize(a_hint.key).x + style.FramePadding.x * 2.0f;
			const auto labelGap = style.ItemInnerSpacing.x;
			return { keyWidth, labelGap,
				keyWidth + labelGap + ImGui::CalcTextSize(a_hint.label).x };
		}
	}

	namespace
	{
		inline constexpr float kKeyButtonTextScale{ 1.2f };

		// The key and what it does share a size and differ in weight.
		[[nodiscard]] Theme::FontGuard PushKeyButtonFont(Theme::FontRole a_role) noexcept
		{
			return Theme::FontGuard{ a_role, kKeyButtonTextScale * Theme::BodySizeScale(a_role) };
		}

		struct KeyButtonText
		{
			explicit KeyButtonText(const KeyHint& a_hint) :
				key(std::string{ a_hint.key } + ") "),
				label(Support::UpperCase(a_hint.label))
			{
				{
					const auto font = PushKeyButtonFont(Theme::FontRole::kBody);
					keySize = ImGui::CalcTextSize(key.c_str());
				}
				const auto font = PushKeyButtonFont(Theme::FontRole::kTitle);
				labelWidth = ImGui::CalcTextSize(label.c_str()).x;
			}

			[[nodiscard]] ImVec2 ButtonSize() const noexcept
			{
				const auto padding = ImGui::GetFontSize() * 0.5f;
				return { keySize.x + labelWidth + padding * 2.0f, keySize.y + padding };
			}

			std::string key;
			std::string label;
			ImVec2 keySize;
			float labelWidth{};
		};
	}

	ImVec2 KeyButtonSize(const KeyHint& a_hint) noexcept
	{
		return KeyButtonText{ a_hint }.ButtonSize();
	}

	bool DrawKeyButton(const KeyHint& a_hint) noexcept
	{
		const KeyButtonText text{ a_hint };
		const auto size = text.ButtonSize();
		const auto origin = ImGui::GetCursorScreenPos();
		const auto pressed = DrawButtonFrame(
			"##Key", size, ResolveButtonColors(DMUI_BUTTON_STYLE_DEFAULT));
		const auto x = origin.x + (size.x - text.keySize.x - text.labelWidth) * 0.5f;
		const auto y = RowContentY(origin.y, size.y, text.keySize.y);
		const auto color = ImGui::GetColorU32(ImGuiCol_Text);
		auto* draw = ImGui::GetWindowDrawList();
		{
			const auto font = PushKeyButtonFont(Theme::FontRole::kBody);
			draw->AddText({ x, y }, color, text.key.c_str());
		}
		const auto font = PushKeyButtonFont(Theme::FontRole::kTitle);
		draw->AddText({ x + text.keySize.x, y }, color, text.label.c_str());
		return pressed;
	}

	float KeyHintsHeight() noexcept
	{
		return ImGui::GetTextLineHeight();
	}

	float KeyHintsWidth(std::span<const KeyHint> a_hints) noexcept
	{
		if (a_hints.empty())
			return 0.0f;
		auto width = GroupGap() * static_cast<float>(a_hints.size() - 1);
		for (const auto& hint : a_hints)
			width += Measure(hint).width;
		return width;
	}

	void DrawKeyHints(std::span<const KeyHint> a_hints) noexcept
	{
		auto position = ImGui::GetCursorScreenPos();
		auto* draw = ImGui::GetWindowDrawList();
		const auto& style = ImGui::GetStyle();
		const auto& look = Theme::kKeycapDefaults;
		const auto height = KeyHintsHeight();
		const auto width = KeyHintsWidth(a_hints);
		for (const auto& hint : a_hints)
		{
			const auto metrics = Measure(hint);
			const ImVec2 maximum{ position.x + metrics.keyWidth, position.y + height };
			const auto rounding = style.FrameRounding * 0.5f;
			draw->AddRectFilled(position, maximum,
				ImGui::GetColorU32(ImGuiCol_Text, look.fillOpacity), rounding);
			draw->AddRect(position, maximum,
				ImGui::GetColorU32(ImGuiCol_Text, look.edgeOpacity), rounding);
			draw->AddText({ position.x + style.FramePadding.x, position.y },
				ImGui::GetColorU32(ImGuiCol_Text), hint.key);
			draw->AddText({ maximum.x + metrics.labelGap, position.y },
				ImGui::GetColorU32(ImGuiCol_TextDisabled), hint.label);
			position.x += metrics.width + GroupGap();
		}
		ImGui::Dummy({ width, height });
	}
}
