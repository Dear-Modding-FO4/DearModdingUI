#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	// The table DearModdingUI-ABI2.dll serves, loaded on the first ABI 2 request.
	// Null without that DLL, or for a minor it does not serve.
	[[nodiscard]] const DMUI_HostAPI* LegacyHostAPI(uint32_t a_requested) noexcept;
}
