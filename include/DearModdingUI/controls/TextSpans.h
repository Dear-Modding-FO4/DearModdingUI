#pragma once

#include <DearModdingUI/API.h>

#include <span>
#include <string_view>

namespace DearModdingUI
{
	// One inline item in the active font; text and spans must be valid.
	void DrawTextSpans(
		std::string_view a_text,
		std::span<const DMUI_TextSpan> a_spans,
		const DMUI_TextOptions& a_options);
}
