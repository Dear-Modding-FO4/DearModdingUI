#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	// Draws at the cursor at its natural size. The id is set and the label,
	// null for none, is already translated.
	[[nodiscard]] DMUI_ToggleResult DrawToggle(const DMUI_ToggleDescriptor& a_toggle);
}
