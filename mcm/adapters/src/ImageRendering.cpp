#include <DearModdingUI/MCM/ImageRendering.h>
#include <DearModdingUI/MCM/HoverHelp.h>
#include <DearModdingUI/MCM/PageLookup.h>
#include <Support/KeyCatalog.h>
#include <Support/Utf8.h>

#include <algorithm>
#include <future>
#include <map>
#include <memory>
#include <semaphore>
#include <stdexcept>
#include <tuple>

namespace DearModdingUI::MCM
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		std::counting_semaphore<2> decoderSlots{2};

		enum class Source { kFile, kGif, kMovie };

		Source SourceFor(const std::filesystem::path& path)
		{
			const auto ext = Support::PathToUtf8(path.extension());
			if (ext && EqualsIgnoringCase(*ext, ".gif"))
				return Source::kGif;
			if (ext && EqualsIgnoringCase(*ext, ".swf"))
				return Source::kMovie;
			return Source::kFile;
		}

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

		struct ImageRow
		{
			explicit ImageRow(const Image& media) : source(SourceFor(media.file)) {}

			Source source;
			std::atomic_bool cancelled{};
			std::future<std::optional<Support::ImageAnimation>> pending;
			std::optional<Support::ImageAnimation> animation;
			std::unique_ptr<MovieClip> clip;
			std::optional<dmui::ImageResource> texture;
			void* imported{};
			std::optional<size_t> uploaded;
			std::string error;
			bool useFallback{};
			Clock::time_point start;

			~ImageRow()
			{
				cancelled.store(true);
				if (pending.valid())
					pending.wait();
			}

			void Animate(const Image& media, dmui::Client& client, ImageSources sources)
			{
				if (!animation)
				{
					if (!pending.valid())
					{
						if (!decoderSlots.try_acquire())
							return;
						try
						{
							pending = std::async(std::launch::async,
								[this, path = useFallback ? media.fallback : media.file, sources]
								{
									struct Slot
									{
										~Slot() { decoderSlots.release(); }
									} slot;
									return sources.gif(path, cancelled);
								});
						}
						catch (...)
						{
							decoderSlots.release();
							throw;
						}

						return;
					}

					if (pending.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
						return;
					animation = pending.get();
					if (!animation)
					{
						source = Source::kFile;
						return;
					}
					start = Clock::now();
				}

				const auto frame = animation->FrameAt(
					std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start));
				if (texture && frame == uploaded)
					return;
				const auto& pixels = animation->frames[frame].rgba;
				const DMUI_ImageDescriptor desc{animation->width,
					animation->height,
					DMUI_PIXEL_FORMAT_RGBA8_UNORM,
					0,
					uint64_t(animation->width) * 4,
					pixels.size(),
					pixels.data()};
				if (!texture)
					texture = client.CreateImage(desc);
				else if (!client.UpdateImage(texture->Handle(), desc))
					texture.reset();
				if (texture)
				{
					uploaded = frame;
				}
				else if (!Retryable(client.LastResult()))
				{
					error = DMUI_ResultToString(client.LastResult());
				}
			}

			void DrawMovie(const Image& media, dmui::Client& client, ImageSources sources,
				std::string_view help)
			{
				if (!clip)
					clip = sources.movie(media.file, media.symbol);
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

			void Draw(const Image& media, dmui::Client& client, ImageSources sources,
				std::string_view help)
			{
				const auto& path = useFallback ? media.fallback : media.file;
				if (error.empty())
				{
					try
					{
						if (source == Source::kMovie)
						{
							DrawMovie(media, client, sources, help);
							return;
						}
						if (source == Source::kGif)
							Animate(media, client, sources);
						else if (!texture)
						{
							const auto bytes = Support::PathToUtf8(path);
							if (!bytes)
								throw std::runtime_error("Invalid image path");
							texture = client.LoadImageFile(bytes->c_str());
							if (!texture && client.LastResult() != DMUI_RESULT_BUSY &&
								client.LastResult() != DMUI_RESULT_HOST_NOT_READY)
								error = DMUI_ResultToString(client.LastResult());
						}

						if (texture)
						{
							const auto info = client.QueryImage(texture->Handle());
							if (info && info->status == DMUI_IMAGE_STATUS_READY)
							{
								const auto w = static_cast<float>(info->contentWidth);
								const auto h = static_cast<float>(info->contentHeight);
								const auto scale = w > 0 && h > 0 ? FitScale(w, h) : 0.f;
								if (scale > 0)
									DrawCentered(texture->Handle(), w * scale, h * scale, help);
							}
							else if (info && info->status == DMUI_IMAGE_STATUS_FAILED)
							{
								error = DMUI_ResultToString(info->failure);
							}
							else if (animation && info &&
									 info->status == DMUI_IMAGE_STATUS_INVALIDATED)
							{
								texture.reset();
								uploaded.reset();
							}
						}
					}
					catch (const std::exception& e)
					{
						if (useFallback || media.fallback.empty())
							error = e.what();
						else
						{
							useFallback = true;
							source = SourceFor(media.fallback);
							texture.reset();
							clip.reset();
						}
					}
				}

				if (!error.empty())
				{
					const auto name = path.filename().u8string();
					dmui::ui::TextWrapped(
						"%s: %s", reinterpret_cast<const char*>(name.c_str()), error.c_str());
				}
			}
		};
	}

	std::function<void()> AttachImageRendering(
		MappedPage& page, dmui::Client& client, ImageSources sources)
	{
		using Key = std::tuple<std::filesystem::path, std::string, std::filesystem::path>;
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
						sources,
						media = *row.image,
						key = Key{row.image->file, row.image->symbol, row.image->fallback},
						help = row.hoverHelp] {
						auto& image = cache->try_emplace(key, media).first->second;
						image.Draw(media, client, sources, help);
					}};
			}
		}

		return [cache] { cache->clear(); };
	}
}
