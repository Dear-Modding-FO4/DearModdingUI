#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	inline constexpr uint32_t kLegacyAbiMajor{ 2 };

	// Null without DearModdingUI-ABI2.dll, or for a minor it does not serve.
	[[nodiscard]] const DMUI_HostAPI* LegacyHostAPI(uint32_t a_requested) noexcept;
	[[nodiscard]] bool LegacyHostLoaded() noexcept;
}
