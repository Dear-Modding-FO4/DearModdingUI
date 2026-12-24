#include <DearModdingUI/MCM/ImageRendering.h>
#include <DearModdingUI/MCM/HoverHelp.h>
#include <DearModdingUI/MCM/PageLookup.h>

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <tuple>

namespace DearModdingUI::MCM
{
	namespace
	{
		[[nodiscard]] float FitScale(float w, float h)
		{
			const auto available = dmui::ui::GetContentRegionAvail().x;
			const auto maxScale = (w >= 256.f || h >= 256.f) ? 2.f : 1.f;
			return std::min({maxScale, available / w, std::max(400.f, available * 0.65f) / h});
		}

		void DrawCentered(dmui::ImageHandle handle, float w, float h, std::string_view help)
		{
			const auto offset = (dmui::ui::GetContentRegionAvail().x - w) * 0.5f;
			dmui::ui::SetCursorPosX(dmui::ui::GetCursorPosX() + offset);
			if (dmui::ui::Image(handle, {w, h}))
				DrawHoverHelp(help);
		}

		[[nodiscard]] bool Retryable(DMUI_Result result) noexcept
		{
			return result == DMUI_RESULT_BUSY || result == DMUI_RESULT_HOST_NOT_READY ||
				   result == DMUI_RESULT_STALE_HANDLE;
		}

		class ImageRow
		{
		public:
			void Draw(const Image& media, dmui::Client& client, MovieClipOpener open,
				std::string_view help)
			{
				if (error.empty())
				{
					try
					{
						DrawClip(media, client, open, help);
						return;
					}
					catch (const std::exception& e)
					{
						error = e.what();
						texture.reset();
						clip.reset();
					}
				}
				dmui::ui::TextWrapped("%s: %s", media.symbol.c_str(), error.c_str());
			}

		private:
			void DrawClip(const Image& media, dmui::Client& client, MovieClipOpener open,
				std::string_view help)
			{
				if (!clip)
					clip = open(media.file, media.symbol);
				const auto size = clip->Update();
				if (size.width <= 0 || size.height <= 0)
					return;
				const auto scale = FitScale(size.width, size.height);
				if (scale <= 0)
					return;
				// Draw at the size shown so text and outlines stay sharp.
				const auto picture = clip->Render(scale);
				if (!picture.view)
					return;
				if (!texture || picture.view != imported)
				{
					texture = client.ImportD3D11Image(picture.view, picture.width, picture.height);
					imported = texture ? picture.view : nullptr;
					if (!texture)
					{
						if (!Retryable(client.LastResult()))
							throw std::runtime_error(DMUI_ResultToString(client.LastResult()));
						return;
					}
				}
				DrawCentered(texture->Handle(), size.width * scale, size.height * scale, help);
			}

			std::unique_ptr<MovieClip> clip;
			std::optional<dmui::ImageResource> texture;
			void* imported{};
			std::string error;
		};
	}

	std::function<void()> AttachImageRendering(
		MappedPage& page, dmui::Client& client, MovieClipOpener open)
	{
		using Key = std::tuple<std::filesystem::path, std::string>;
		using Cache = std::map<Key, ImageRow>;
		auto cache = std::make_shared<Cache>();
		for (const auto& row : page.rows)
		{
			if (!row.image || row.image->file.empty())
				continue;
			if (auto* setting = FindSettingDescriptor(page.settings, row.id))
			{
				setting->control = dmui::ReadOnlySettingControl{
					[cache,
						&client,
						open,
						media = *row.image,
						help = row.hoverHelp] {
						(*cache)[{media.file, media.symbol}].Draw(media, client, open, help);
					}};
			}
		}

		return [cache] { cache->clear(); };
	}
}
