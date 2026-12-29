#pragma once

#include <optional>
#include <span>

namespace DearModdingUI
{
	struct Segment
	{
		const char* label{ "" };
		const char* tooltip{};
		bool enabled{ true };
		char32_t glyph{};
	};

	// Equal cells that wrap into rows; returns the one pressed this frame.
	[[nodiscard]] std::optional<size_t> DrawSegments(
		const char* a_id,
		std::span<const Segment> a_segments,
		std::optional<size_t> a_selected) noexcept;
}
