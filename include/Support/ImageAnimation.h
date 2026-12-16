#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace DearModdingUI::Support
{
	struct ImageFrame
	{
		std::vector<uint8_t> rgba;
		std::chrono::milliseconds end;
	};

	struct ImageAnimation
	{
		uint32_t width{}, height{};
		float rasterScale{1.0f};
		uint32_t plays{1}; // Zero means loop indefinitely.
		std::vector<ImageFrame> frames;

		[[nodiscard]] size_t FrameAt(std::chrono::milliseconds elapsed) const
		{
			const auto duration = frames.back().end;
			if (plays && elapsed / duration >= plays)
				return frames.size() - 1;
			const auto time = elapsed % duration;
			return static_cast<size_t>(
				std::upper_bound(frames.begin(), frames.end(), time,
					[](auto t, const ImageFrame& frame) { return t < frame.end; }) -
				frames.begin());
		}
	};
}
