#pragma once

#include <cfloat>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace DearModdingUI
{
	struct PaneFrame
	{
		// Empty in a look without boxes.
		ImRect box;
		// The size left for a child window drawn at the cursor.
		ImVec2 content{ -FLT_MIN, -FLT_MIN };
	};

	// Boxes the rest of the cell, if the look does, and moves the cursor inside.
	[[nodiscard]] PaneFrame DrawPaneFrame(float a_padding = 0.0f) noexcept;
}
