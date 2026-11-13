#pragma once

#include <DearModdingUI/API.h>

#include <span>

namespace DearModdingUI
{
	// Draws at the cursor across the width given. The options are the
	// descriptor's array in this build's layout, with labels and tooltips already
	// translated; the descriptor's own pointer is not read. The id is set and
	// the unmatched label, null for none, is already translated.
	[[nodiscard]] DMUI_ChoiceResult DrawChoice(
		const DMUI_ChoiceDescriptor& a_choice,
		std::span<const DMUI_ChoiceOption> a_options);
}
