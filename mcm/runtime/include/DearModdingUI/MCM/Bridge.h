#pragma once

#include <F4SE/F4SE.h>

// Shows MCM menus as clients of the host it is built into.
namespace DearModdingUI::MCM::Bridge
{
	// Call while plugins load; the game binds script functions right after.
	void Initialize(bool a_enabled) noexcept;
	void HandleMessage(const F4SE::MessagingInterface::Message& a_message) noexcept;
	// The separate bridge plugin of 0.2 does the same work, so it keeps it.
	[[nodiscard]] bool SeparatePluginLoaded() noexcept;
}
