#pragma once

#include <DearModdingUI/MCM/ImageRendering.h>

namespace DearModdingUI::MCM
{
	[[nodiscard]] std::unique_ptr<MovieClip> OpenGameMovieClip(
		const std::filesystem::path& a_library, std::string_view a_symbol);
}
