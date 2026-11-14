#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	// The item count against the items array; the strings are not checked.
	[[nodiscard]] DMUI_Result ValidateStringList(
		const DMUI_StringListDescriptor& a_list) noexcept;

	// A result's added text stays valid until the next call.
	[[nodiscard]] DMUI_StringListResult DrawStringList(
		const DMUI_StringListDescriptor& a_list);
}
