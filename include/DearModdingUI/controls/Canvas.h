#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	struct CanvasSpec
	{
		const char* id{ "" };
		// Pixels. The width is all the cell has.
		float height{};
		// Takes keyboard and controller focus like a control.
		bool focusable{};
	};

	// Screen pixels. The pointer is zero unless hovered or held.
	struct CanvasState
	{
		DMUI_Vec2 min{};
		DMUI_Vec2 max{};
		DMUI_Vec2 pointer{};
		bool hovered{};
		bool pressed{};
		bool held{};
		bool focused{};
	};

	// Reserves a box at the cursor for shapes its caller draws afterwards.
	[[nodiscard]] CanvasState DrawCanvas(const CanvasSpec& a_canvas) noexcept;
}
