#pragma once

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace DearModdingUI
{
	// True until the widget that changed a value is released.
	[[nodiscard]] inline bool EditInProgress() noexcept
	{
		const auto& context = *ImGui::GetCurrentContext();
		return context.ActiveId && context.ActiveIdHasBeenEditedBefore;
	}
}
