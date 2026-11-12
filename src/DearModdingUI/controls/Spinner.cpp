#include <DearModdingUI/controls/Spinner.h>

#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace DearModdingUI
{
	void DrawSpinner(const char* a_id, float a_diameter) noexcept
	{
		auto* window = ImGui::GetCurrentWindow();
		if (!window || window->SkipItems)
			return;
		const auto diameter = a_diameter > 0.0f ? a_diameter : ImGui::GetTextLineHeight();
		const auto min = window->DC.CursorPos;
		const ImRect bounds{ min, { min.x + diameter, min.y + diameter } };
		ImGui::ItemSize(bounds);
		if (!ImGui::ItemAdd(bounds, window->GetID(a_id), nullptr, ImGuiItemFlags_NoNav))
			return;

		constexpr int segments{ 30 };
		constexpr auto turn = std::numbers::pi_v<float> * 2.0f;
		const auto time = static_cast<float>(ImGui::GetTime());
		const auto thickness = (std::max)(2.0f, diameter / 8.0f);
		const auto radius = (std::max)(diameter * 0.5f - thickness * 0.5f, 1.0f);
		const auto center = bounds.GetCenter();
		// The arc grows and shrinks while it turns.
		const auto first = std::fabs(std::sin(time * 1.8f)) * static_cast<float>(segments - 5);
		const auto from = turn * first / static_cast<float>(segments);
		const auto to = turn * static_cast<float>(segments - 3) / static_cast<float>(segments);
		auto* draw = window->DrawList;
		draw->PathClear();
		for (int index = 0; index < segments; ++index)
		{
			const auto angle = from +
				static_cast<float>(index) / static_cast<float>(segments) * (to - from) +
				time * 8.0f;
			draw->PathLineTo({
				center.x + std::cos(angle) * radius,
				center.y + std::sin(angle) * radius
			});
		}
		draw->PathStroke(ImGui::GetColorU32(Theme::colors::Accent()), 0, thickness);
	}
}
