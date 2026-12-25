#pragma once

#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/Keybinds.h>

// Provides MCM's script functions, saved settings, and hotkeys without mcm.dll.
namespace DearModdingUI::MCM::Standalone
{
	inline constexpr uint32_t kMcmVersion = 9;

	// False while mcm.dll owns these.
	[[nodiscard]] bool Active() noexcept;
	void RegisterScripts();
	void AddHotkeys(const KeybindDefinitions& a_definitions, ActionExecutor& a_executor);
	void UseBindings(UserKeybinds a_bindings);
	void ListenForHotkeys();
}
