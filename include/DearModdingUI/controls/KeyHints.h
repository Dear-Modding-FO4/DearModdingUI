#pragma once

#include <imgui/imgui.h>

#include <span>

namespace DearModdingUI
{
	struct KeyHint
	{
		const char* key{};
		const char* label{};
	};

	[[nodiscard]] float KeyHintsHeight() noexcept;
	[[nodiscard]] float KeyHintsWidth(std::span<const KeyHint> a_hints) noexcept;
	// One line of keycaps, each followed by what its key does.
	void DrawKeyHints(std::span<const KeyHint> a_hints) noexcept;

	[[nodiscard]] ImVec2 KeyButtonSize(const KeyHint& a_hint) noexcept;
	// The game's key prompt, "Esc) CLOSE", drawn at the cursor.
	[[nodiscard]] bool DrawKeyButton(const KeyHint& a_hint) noexcept;
}
