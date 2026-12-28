#pragma once

#include <DearModdingUI/MCM/Compatibility.h>

#include <DearModdingUI/Client.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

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

		// Throws on failure. The size is zero until artwork exists.
		[[nodiscard]] virtual Size Update() = 0;
		// The view has straight alpha and is null until a frame exists.
		[[nodiscard]] virtual Picture Render(float a_scale) = 0;
	};

	using MovieClipOpener = std::unique_ptr<MovieClip> (*)(
		const std::filesystem::path&, std::string_view);

	// One page's clips, opened as its rows draw them.
	class PageClips
	{
	public:
		PageClips(dmui::Client& a_client, MovieClipOpener a_open) noexcept :
			client_(a_client), open_(a_open)
		{}

		[[nodiscard]] bool Available() const noexcept { return open_ != nullptr; }
		// Centered in the row, or the reason it cannot be shown.
		void Draw(const std::string& a_id, const Image& a_image);
		// For when the page closes; a later Draw opens the clips again.
		void Close() noexcept { clips_.clear(); }

	private:
		struct Clip
		{
			std::unique_ptr<MovieClip> movie;
			dmui::Image image;
			void* view{};
			// Pixels, from the last frame's cell.
			float height{};
			std::string error;
		};

		void Draw(const std::string& a_id, const Image& a_media, Clip& a_clip);

		dmui::Client& client_;
		MovieClipOpener open_;
		std::map<std::pair<std::filesystem::path, std::string>, Clip> clips_;
	};
}
