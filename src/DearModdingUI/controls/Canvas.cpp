#include <DearModdingUI/controls/Canvas.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>

namespace DearModdingUI
{
	CanvasState DrawCanvas(const CanvasSpec& a_canvas) noexcept
	{
		auto* window = ImGui::GetCurrentWindow();
		if (!window || window->SkipItems)
			return {};
		const auto min = window->DC.CursorPos;
		const ImRect bounds{
			min,
			{ min.x + (std::max)(ImGui::GetContentRegionAvail().x, 1.0f),
				min.y + (std::max)(a_canvas.height, 1.0f) }
		};
		const auto id = window->GetID(a_canvas.id);
		CanvasState state{
			.min = { bounds.Min.x, bounds.Min.y },
			.max = { bounds.Max.x, bounds.Max.y }
		};
		ImGui::ItemSize(bounds);
		if (!ImGui::ItemAdd(
				bounds,
				id,
				nullptr,
				a_canvas.focusable ? ImGuiItemFlags_None : ImGuiItemFlags_NoNav))
			return state;

		// Pressed on the way down, so a drag starts where the pointer landed.
		state.pressed = ImGui::ButtonBehavior(
			bounds, id, &state.hovered, &state.held, ImGuiButtonFlags_PressedOnClick);
		ImGui::RenderNavCursor(bounds, id);
		state.focused = a_canvas.focusable && ImGui::IsItemFocused();
		if (state.hovered || state.held)
		{
			const auto pointer = ImGui::GetIO().MousePos;
			state.pointer = { pointer.x, pointer.y };
		}
		return state;
	}
}
