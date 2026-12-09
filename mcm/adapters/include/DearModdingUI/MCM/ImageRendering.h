#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <functional>

namespace DearModdingUI::MCM
{
	// Release page-local image handles and animation frames when the page closes.
	[[nodiscard]] std::function<void()> AttachImageRendering(
		MappedPage& page, dmui::Client& client);
}
