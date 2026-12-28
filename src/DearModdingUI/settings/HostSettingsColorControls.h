#pragma once

#include <DearModdingUI/settings/HostSettings.h>

#include <optional>

namespace DearModdingUI::HostSettingsViewDetail
{
	void DrawGameColorSyncControls(
		HostAccentColor& a_color,
		std::optional<HostAccentColor> a_hudColor,
		std::optional<HostAccentColor> a_pipboyColor) noexcept;
}
