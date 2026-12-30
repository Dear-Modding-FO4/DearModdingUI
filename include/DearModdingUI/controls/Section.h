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
		// Muted text at the right end of the header.
		const char* detail{};
		bool collapsible{};
		// Only the first time the section is seen.
		bool startCollapsed{};
	};

	// False while collapsed; pair it with EndSection either way.
	[[nodiscard]] bool BeginSection(const SectionSpec& a_section) noexcept;
	// Opens the section without drawing it, for a reveal looking inside.
	void ProbeSection(const SectionSpec& a_section) noexcept;
	// Opens the section and holds its header back until FlushSectionHeaders.
	void BeginSectionDeferred(const SectionSpec& a_section) noexcept;
	// Draws the headers held back, outermost first, for the row about to draw.
	void FlushSectionHeaders() noexcept;
	// Expands every section now open, so the next draw shows what they hold.
	void ExpandOpenSections() noexcept;
	void EndSection() noexcept;
	// A section that starts here gets no gap above it.
	void MarkSectionContentStart() noexcept;
	[[nodiscard]] bool IsSectionContentStart() noexcept;

	class SectionScope
	{
	public:
		explicit SectionScope(const SectionSpec& a_section) noexcept :
			m_open(BeginSection(a_section))
		{}
		~SectionScope() noexcept { EndSection(); }

		SectionScope(const SectionScope&) = delete;
		SectionScope& operator=(const SectionScope&) = delete;

		[[nodiscard]] explicit operator bool() const noexcept { return m_open; }

	private:
		bool m_open;
	};
}
