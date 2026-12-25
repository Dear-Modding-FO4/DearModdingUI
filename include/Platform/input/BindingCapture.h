#pragma once

#include <bitset>
#include <optional>

namespace DearModdingUI::EngineKeys
{
	// Codes match the engine's button events: virtual keys, then mouse buttons.
	struct BindingPress
	{
		int code;
		int modifiers;
	};

	struct BindingKeys
	{
		std::bitset<256> down;

		[[nodiscard]] bool EscapeDown() const noexcept;
		[[nodiscard]] std::optional<BindingPress> PressedSince(const BindingKeys& previous) const noexcept;
	};

	// Poll only while a binding prompt owns input in the foreground process.
	[[nodiscard]] std::optional<BindingKeys> ReadBindingKeys() noexcept;
}
