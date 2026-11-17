#pragma once

namespace DearModdingUIPreview
{
	struct PreviewOptions;

	// Bridged clients with long source labels, and 48 mods of 40 pages.
	void RegisterNavigationStress();
	// Each MCM config under the preview's Data folder, as a bridged mod.
	void RegisterMCMPreview(const PreviewOptions& a_options);
	// Labeled Health entries in each state.
	void RegisterSyntheticHealth();
}
