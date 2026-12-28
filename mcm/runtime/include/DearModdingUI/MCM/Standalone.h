#pragma once

#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/PapyrusDispatcher.h>

// Provides MCM's script functions, saved settings, and hotkeys without mcm.dll.
namespace DearModdingUI::MCM::Standalone
{
	inline constexpr uint32_t kMcmVersion = 9;

	// False while mcm.dll owns these.
	[[nodiscard]] bool Active() noexcept;
	void RegisterScripts();
	// Handles MCM's GetModSetting and SetModSetting functions; false when it fails.
	[[nodiscard]] bool DispatchSetting(
		std::string_view a_function,
		std::span<const PapyrusArgument> a_arguments,
		const std::optional<dmui::SettingValue>& a_target,
		const PapyrusDispatchCompletion& a_completion);
	void AddHotkeys(const KeybindDefinitions& a_definitions, ActionExecutor& a_executor);
	void UseBindings(UserKeybinds a_bindings);
	void ListenForHotkeys();
}
