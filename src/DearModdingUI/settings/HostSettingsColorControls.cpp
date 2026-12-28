#include "HostSettingsColorControls.h"

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/localization/Localization.h>

#include <imgui/imgui.h>

namespace DearModdingUI::HostSettingsViewDetail
{
	void DrawGameColorSyncControls(
		HostAccentColor& a_color,
		std::optional<HostAccentColor> a_hudColor,
		std::optional<HostAccentColor> a_pipboyColor) noexcept
	{
		const auto drawButton = [&](
			const char* a_id,
			const char* a_label,
			std::optional<HostAccentColor> a_source) noexcept {
			const auto pressed = DrawButton({
				.id = a_id,
				.label = a_label,
				.tooltip = a_source ?
					Localization::Text(
						"$DMUI_Settings_SyncColorAvailable",
						"Copy this game color to the accent.") :
					Localization::Text(
						"$DMUI_Settings_SyncColorUnavailable",
						"Color unavailable. Requires Fallout 4 with valid game color preferences."),
				.enabled = a_source.has_value()
			});
			if (pressed && a_source)
				a_color = *a_source;
		};

		const auto* hudText = Localization::Text(
			"$DMUI_Settings_SyncFromHud",
			"Sync from HUD");
		const auto* pipboyText = Localization::Text(
			"$DMUI_Settings_SyncFromPipboy",
			"Sync from Pip-Boy");
		const auto& style = ImGui::GetStyle();
		const auto buttonWidth = ImGui::CalcTextSize(hudText).x +
			ImGui::CalcTextSize(pipboyText).x +
			style.FramePadding.x * 4.0f + style.ItemSpacing.x;
		const auto fits = buttonWidth <= ImGui::GetContentRegionAvail().x;
		drawButton("SyncFromHud", hudText, a_hudColor);
		if (fits)
			ImGui::SameLine();
		drawButton("SyncFromPipboy", pipboyText, a_pipboyColor);
	}
}
