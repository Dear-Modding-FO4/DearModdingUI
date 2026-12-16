#pragma once

#include <Support/ImageAnimation.h>

#include <atomic>
#include <filesystem>
#include <optional>
#include <string_view>

namespace DearModdingUI::Media
{
	// A single-frame GIF goes through the host's file loader.
	[[nodiscard]] std::optional<Support::ImageAnimation> LoadGifAnimation(
		const std::filesystem::path& file, const std::atomic_bool& cancelled);

	[[nodiscard]] Support::ImageAnimation LoadSwfAnimation(
		const std::filesystem::path& file, std::string_view symbol, const std::atomic_bool& cancelled);
}
