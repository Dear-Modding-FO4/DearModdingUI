#pragma once

#include <DearModdingUI/API.h>

#include <span>

namespace DearModdingUI
{
	// Flags and the preset count; the presets themselves are not checked.
	[[nodiscard]] DMUI_Result ValidateColorEdit(
		const DMUI_ColorEditDescriptor& a_color) noexcept;

	// Draws at the cursor across the width given. The presets are the
	// descriptor's array in this build's layout, with names and tooltips already
	// translated; the descriptor's own pointer is not read. The id is set and
	// the presets label, null for none, is already translated.
	[[nodiscard]] DMUI_ColorEditResult DrawColorEdit(
		const DMUI_ColorEditDescriptor& a_color,
		std::span<const DMUI_ColorPreset> a_presets);
}
