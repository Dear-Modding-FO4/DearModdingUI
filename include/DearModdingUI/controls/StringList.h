#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	// The item count against the items array; the strings are not checked.
	[[nodiscard]] DMUI_Result ValidateStringList(
		const DMUI_StringListDescriptor& a_list) noexcept;

	// Draws at the cursor across the width given. The id and every item are set
	// and the add hint, null for none, is already translated. A result's added
	// text stays valid until the next call.
	[[nodiscard]] DMUI_StringListResult DrawStringList(
		const DMUI_StringListDescriptor& a_list);
}
