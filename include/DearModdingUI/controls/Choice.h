#pragma once

#include <DearModdingUI/API.h>

#include <span>

namespace DearModdingUI
{
	// Draws a_options, already translated; the descriptor's own array is not read.
	[[nodiscard]] DMUI_ChoiceResult DrawChoice(
		const DMUI_ChoiceDescriptor& a_choice,
		std::span<const DMUI_ChoiceOption> a_options);
}
