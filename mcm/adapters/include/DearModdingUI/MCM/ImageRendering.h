#pragma once

#include <DearModdingUI/MCM/Compatibility.h>

#include <functional>
#include <memory>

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

	using MovieClipOpener = std::unique_ptr<MovieClip> (*)(
		const std::filesystem::path&, std::string_view);

	// Release page-local clips and image handles when the page closes.
	[[nodiscard]] std::function<void()> AttachImageRendering(
		MappedPage& page, dmui::Client& client, MovieClipOpener open);
}
