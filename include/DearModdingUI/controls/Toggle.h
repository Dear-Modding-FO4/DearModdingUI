#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	// The label, null for none, is already translated.
	[[nodiscard]] DMUI_ToggleResult DrawToggle(const DMUI_ToggleDescriptor& a_toggle);
}
