#pragma once

#include <Support/Message.h>

namespace DearModdingUI
{
	inline constexpr Support::Phrase kSettingsResetText{ "$DMUI_Pages_SettingsReset", "Reset" };

	void DrawHostSettingsControls(bool a_resetRequested) noexcept;
}
