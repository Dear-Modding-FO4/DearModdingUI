#pragma once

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
}
