#include <DearModdingUI/MCM/GifAnimation.h>

#include <Windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace DearModdingUI::MCM
{
	namespace
	{
		constexpr size_t maxBytes = 64 * 1024 * 1024;

		struct GdiSession
		{
			ULONG_PTR token{};
			GdiSession()
			{
				Gdiplus::GdiplusStartupInput options;
				if (Gdiplus::GdiplusStartup(&token, &options, nullptr) != Gdiplus::Ok)
					throw std::runtime_error("GDI+ unavailable");
			}
			~GdiSession() { Gdiplus::GdiplusShutdown(token); }
		};

		template <class T>
		std::vector<T> Property(Gdiplus::Bitmap& image, PROPID id, WORD type)
		{
			const auto size = image.GetPropertyItemSize(id);
			if (size < sizeof(Gdiplus::PropertyItem) || size > 256 * 1024)
				return {};
			std::vector<BYTE> storage(size);
			auto* item = reinterpret_cast<Gdiplus::PropertyItem*>(storage.data());
			if (image.GetPropertyItem(id, size, item) != Gdiplus::Ok ||
				item->type != type || !item->value || !item->length ||
				item->length > size || item->length % sizeof(T))
				return {};
			std::vector<T> values(item->length / sizeof(T));
			std::memcpy(values.data(), item->value, item->length);
			return values;
		}
	}

	size_t GifAnimation::FrameAt(std::chrono::milliseconds elapsed) const
	{
		const auto duration = frames.back().end;
		if (plays && elapsed / duration >= plays)
			return frames.size() - 1;
		const auto time = elapsed % duration;
		return static_cast<size_t>(std::upper_bound(frames.begin(), frames.end(), time,
			[](auto t, const GifFrame& frame) { return t < frame.end; }) - frames.begin());
	}

	GifAnimation LoadGif(const std::filesystem::path& file, const std::atomic_bool& cancelled)
	{
		if (std::filesystem::file_size(file) > maxBytes)
			throw std::runtime_error("GIF exceeds file size limit");
		GdiSession session;
		Gdiplus::Bitmap image(file.c_str());
		GUID format{};
		if (image.GetRawFormat(&format) != Gdiplus::Ok || format != Gdiplus::ImageFormatGIF)
			throw std::runtime_error("invalid GIF");
		GifAnimation result;
		result.width = image.GetWidth();
		result.height = image.GetHeight();
		const auto bytes = uint64_t(result.width) * result.height * 4;
		const auto count = image.GetFrameCount(&Gdiplus::FrameDimensionTime);
		if (!count || count > 4096 || !bytes || result.width > 8192 ||
			result.height > 8192 || bytes > maxBytes)
			throw std::runtime_error("unsupported GIF dimensions or frame count");

		const auto delays = Property<uint32_t>(image, PropertyTagFrameDelay, PropertyTagTypeLong);
		const auto loops = Property<uint16_t>(image, PropertyTagLoopCount, PropertyTagTypeShort);
		if (!loops.empty())
			result.plays = loops[0] == 0 ? 0u : loops[0] + 1u;

		std::chrono::milliseconds end{};
		const Gdiplus::Rect rect(0, 0, result.width, result.height);
		std::vector<uint8_t> rgba(static_cast<size_t>(bytes));
		for (UINT i = 0; i < count; ++i) {
			if (cancelled.load())
				throw std::runtime_error("cancelled");
			if (image.SelectActiveFrame(&Gdiplus::FrameDimensionTime, i) != Gdiplus::Ok)
				throw std::runtime_error("invalid GIF frame");
			Gdiplus::BitmapData data{};
			if (image.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok)
				throw std::runtime_error("could not read GIF pixels");
			for (UINT y = 0; y < result.height; ++y) {
				const auto* src = static_cast<const BYTE*>(data.Scan0) + ptrdiff_t(y) * data.Stride;
				auto* dst = rgba.data() + size_t(y) * result.width * 4;
				for (UINT x = 0; x < result.width; ++x, src += 4, dst += 4) {
					dst[0] = src[2];
					dst[1] = src[1];
					dst[2] = src[0];
					dst[3] = src[3];
				}
			}
			image.UnlockBits(&data);
			const auto delay = i < delays.size() && delays[i] ? delays[i] : 10u;
			end += std::chrono::milliseconds{ int64_t(delay) * 10 };
			if (result.frames.empty() || result.frames.back().rgba != rgba) {
				if ((result.frames.size() + 1) * bytes > maxBytes)
					throw std::runtime_error("GIF exceeds decoded frame budget");
				result.frames.push_back({ rgba, end });
			} else {
				result.frames.back().end = end;
			}
		}
		return result;
	}
}
