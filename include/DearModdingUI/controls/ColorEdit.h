#pragma once

#include <DearModdingUI/API.h>

#include <span>

namespace DearModdingUI
{
	// Flags and the preset count; the presets themselves are not checked.
	[[nodiscard]] DMUI_Result ValidateColorEdit(
		const DMUI_ColorEditDescriptor& a_color) noexcept;

	// Draws a_presets, already translated; the descriptor's own array is not read.
	[[nodiscard]] DMUI_ColorEditResult DrawColorEdit(
		const DMUI_ColorEditDescriptor& a_color,
		std::span<const DMUI_ColorPreset> a_presets);
}
