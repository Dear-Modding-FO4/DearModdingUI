#pragma once

#include <DearModdingUI/API.h>

namespace DearModdingUI
{
	// The descriptor's spans must be in this build's layout (TextRuns::SpanList).
	[[nodiscard]] DMUI_Result DrawTextView(
		DMUI_ClientHandle a_client,
		const DMUI_TextViewDescriptor& a_descriptor,
		DMUI_TextViewState& a_state,
		float a_height);
}
