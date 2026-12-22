#pragma once

#include <DearModdingUI/settings/HostSettings.h>

#include <cstddef>
#include <optional>
#include <span>

namespace DearModdingUI::HostSettingsViewDetail
{
	struct ColorPreset
	{
		const char* name;
		const char* description;
		HostAccentColor color;
	};

	void DrawColorSettingControl(
		HostAccentColor& a_color,
		std::span<const ColorPreset> a_presets,
		float a_width) noexcept;

	void DrawGameColorSyncControls(
		HostAccentColor& a_color,
		std::optional<HostAccentColor> a_hudColor,
		std::optional<HostAccentColor> a_pipboyColor,
		float a_width) noexcept;
}
