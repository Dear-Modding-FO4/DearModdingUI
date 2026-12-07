#pragma once
#include <DearModdingUI/MCM/Keybinds.h>

namespace DearModdingUI::MCM
{
	std::function<void()> AttachHotkeyEditors(MappedPage& page,
		const KeybindDefinitions& definitions, const Support::TextCatalog& catalog);
}
