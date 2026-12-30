#pragma once

#include <DearModdingUI/controls/Segments.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <optional>
#include <span>

namespace DearModdingUI
{
	struct TabStripOptions
	{
		ImVec2 origin;
		float width{};
		float gap{};
		// Where the open tab is centered; without it the strip is.
		std::optional<float> anchorX;
		// The color of the tabs that are not open.
		ImGuiCol restColor{ ImGuiCol_Text };
	};

	struct TabStripResult
	{
		std::optional<size_t> pressed;
		ImRect open;
	};

	// Plain words; when they do not all fit, those around the open one show.
	[[nodiscard]] TabStripResult DrawTabStrip(
		const char* a_id,
		std::span<const Segment> a_tabs,
		size_t a_open,
		const TabStripOptions& a_options) noexcept;
}
