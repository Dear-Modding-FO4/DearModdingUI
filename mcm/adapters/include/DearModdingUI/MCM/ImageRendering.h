#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <Support/ImageAnimation.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace DearModdingUI::MCM
{
	// A library clip drawn by the game. Use and destroy it inside host callbacks.
	class MovieClip
	{
	public:
		struct Size
		{
			float width{};
			float height{};
		};

		struct Picture
		{
			void* view{};
			uint32_t width{};
			uint32_t height{};
		};

		MovieClip() = default;
		virtual ~MovieClip() = default;
		MovieClip(const MovieClip&) = delete;
		MovieClip& operator=(const MovieClip&) = delete;

		// Plays on and returns the artwork size, zero while it has none. Throws on failure.
		[[nodiscard]] virtual Size Update() = 0;
		// Draws at a pixel scale. The straight-alpha view is null until a frame exists.
		[[nodiscard]] virtual Picture Render(float a_scale) = 0;
	};

	struct ImageSources
	{
		// An empty result identifies a still GIF for Client::LoadImageFile.
		std::optional<Support::ImageAnimation> (&gif)(
			const std::filesystem::path&, const std::atomic_bool&);
		std::unique_ptr<MovieClip> (&movie)(
			const std::filesystem::path&, std::string_view);
	};

	// Release page-local image handles, clips and animation frames when the page closes.
	[[nodiscard]] std::function<void()> AttachImageRendering(
		MappedPage& page, dmui::Client& client, ImageSources sources);
}
