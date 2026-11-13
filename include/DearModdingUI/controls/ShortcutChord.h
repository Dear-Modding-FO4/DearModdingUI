#pragma once

#include <imgui/imgui.h>

#include <cstdint>
#include <optional>
#include <string_view>

namespace DearModdingUI
{
	struct ShortcutChord
	{
		ImGuiKeyChord chord{};
		// The same chord in host hotkey terms, for conflict checks.
		uint32_t keyCode{};
		uint32_t modifiers{};
	};

	// One keyboard key plus modifiers in the hotkey grammar, or nothing.
	[[nodiscard]] std::optional<ShortcutChord> ParseShortcutChord(
		std::string_view a_text) noexcept;

	// False when a host hotkey acts on the chord; an owner routes it to an item.
	[[nodiscard]] bool ShortcutPressed(
		const ShortcutChord& a_chord,
		ImGuiInputFlags a_flags,
		ImGuiID a_owner = 0) noexcept;
}
