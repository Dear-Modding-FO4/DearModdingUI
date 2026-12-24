#pragma once

#include <cstdint>
#include <filesystem>

namespace DearModdingUI::Files
{
	// Takes MOVEFILE_* flags and reports the Windows error of a failed move.
	[[nodiscard]] bool Move(
		const std::filesystem::path& source, const std::filesystem::path& destination,
		uint32_t flags, uint32_t& nativeError) noexcept;

	[[nodiscard]] bool MoveWithWriteThrough(
		const std::filesystem::path& source, const std::filesystem::path& destination,
		bool replace) noexcept;
}
