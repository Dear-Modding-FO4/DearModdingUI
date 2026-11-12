#pragma once

#include <DearModdingUI/API.h>
#include <Platform/files/ExternalOpen.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace DearModdingUI
{
	struct LinkRowEntry
	{
		std::string_view label;
		ExternalOpenRequest external;
		// Empty shows the target.
		std::string_view tooltip;
		char32_t glyph{};
		bool enabled{ true };
		DMUI_LinkAction action{ DMUI_LINK_ACTION_COPY_TARGET };
	};

	[[nodiscard]] DMUI_Result DrawLinkRow(
		const char* a_id,
		std::span<const LinkRowEntry> a_links) noexcept;
}
