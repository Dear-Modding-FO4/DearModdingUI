#pragma once

#include <DearModdingUI/MCM/Keybinds.h>

namespace DearModdingUI::MCM
{
	// Edits hotkeys through mcm.dll, or in its saved file without it.
	[[nodiscard]] KeybindEditorFactory GameKeybindEditors(
		const Support::TextCatalog& a_catalog);
}
