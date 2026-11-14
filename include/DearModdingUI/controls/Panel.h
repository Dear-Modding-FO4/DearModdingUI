#pragma once

namespace DearModdingUI
{
	struct PanelSpec
	{
		const char* id{};
		// Zero fits the content.
		float height{};
		// A panel that fits its content is at least this tall.
		float minimumHeight{};
		bool background{ true };
		bool scrollable{};
	};

	// False while clipped; pair it with EndPanel either way.
	[[nodiscard]] bool BeginPanel(const PanelSpec& a_panel) noexcept;
	// How much taller than its content the minimum height made the panel.
	float EndPanel() noexcept;
}
