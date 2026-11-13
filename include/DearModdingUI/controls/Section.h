#pragma once

#include <cstddef>
#include <optional>

namespace DearModdingUI
{
	struct SectionSpec
	{
		// Scopes the contents and keys the open state.
		const char* id{};
		// With no title and no glyph the header is a plain rule.
		const char* title{};
		char32_t glyph{};
		std::optional<size_t> count;
		bool collapsible{};
		// Only the first time the section is seen.
		bool startCollapsed{};
	};

	// Draws the header and opens the id scope; false while collapsed. Either way
	// pair it with EndSection.
	[[nodiscard]] bool BeginSection(const SectionSpec& a_section) noexcept;
	void EndSection() noexcept;
	// A section that starts here gets no gap above it.
	void MarkSectionContentStart() noexcept;
}
