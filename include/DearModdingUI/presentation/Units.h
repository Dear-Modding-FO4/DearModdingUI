#pragma once

#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>

namespace DearModdingUI
{
	// A client size is in units: the body font's height at the current scale.
	[[nodiscard]] inline float UnitsToPixels(float a_units) noexcept
	{
		return a_units * Theme::FontSize(Theme::FontRole::kBody) * ImGui::GetStyle().FontScaleMain;
	}
}
