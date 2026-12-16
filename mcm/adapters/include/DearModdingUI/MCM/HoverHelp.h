#pragma once

#include <DearModdingUI/UI.h>
#include <string_view>

namespace DearModdingUI::MCM
{
	inline void DrawHoverHelp(std::string_view help)
	{
		if (help.empty() || !dmui::ui::BeginItemTooltip())
			return;

		// An auto-sized tooltip has no usable content width on its first frame.
		dmui::ui::PushTextWrapPos(dmui::ui::GetCursorPosX() + 32.f * dmui::ui::GetFontSize());
		dmui::ui::TextUnformatted(help);
		dmui::ui::PopTextWrapPos();
		dmui::ui::EndTooltip();
	}
}
