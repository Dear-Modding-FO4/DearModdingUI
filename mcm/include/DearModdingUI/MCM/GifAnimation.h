#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace DearModdingUI::MCM
{
	struct GifFrame
	{
		std::vector<uint8_t> rgba;
		std::chrono::milliseconds end;
	};

	struct GifAnimation
	{
		uint32_t width{}, height{};
		float rasterScale{ 1.0f };
		uint32_t plays{ 1 };  // Zero means loop indefinitely.
		std::vector<GifFrame> frames;

		[[nodiscard]] size_t FrameAt(std::chrono::milliseconds elapsed) const;
	};

	// Decode on a worker. Frames are full, composited logical-screen images.
	[[nodiscard]] GifAnimation LoadGif(const std::filesystem::path& file,
		const std::atomic_bool& cancelled);
}
