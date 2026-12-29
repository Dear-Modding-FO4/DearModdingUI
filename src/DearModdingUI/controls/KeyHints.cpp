#include <DearModdingUI/controls/KeyHints.h>

#include <DearModdingUI/presentation/Theme.h>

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
