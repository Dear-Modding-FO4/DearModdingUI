#pragma once

#include <DearModdingUI/ThemeDefaults.h>

// Included ahead of the 0.2 sources, whose heading colors were constants.
namespace DearModdingUI::Theme
{
	[[nodiscard]] FeatureHeadingDefaults LiveHeading() noexcept;
}

#define kFeatureHeadingDefaults LiveHeading()
