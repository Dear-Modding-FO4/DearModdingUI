#pragma once

#include <filesystem>

namespace DearModdingUI::Files
{
	[[nodiscard]] bool MoveWithWriteThrough(
		const std::filesystem::path& source, const std::filesystem::path& destination,
		bool replace) noexcept;
}
