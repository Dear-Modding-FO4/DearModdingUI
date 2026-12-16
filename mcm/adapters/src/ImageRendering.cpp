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

		enum class Source { kFile, kGif, kSwf };

		Source SourceFor(const std::filesystem::path& path)
		{
			const auto ext = Support::PathToUtf8(path.extension());
			if (ext && EqualsIgnoringCase(*ext, ".gif"))
				return Source::kGif;
			if (ext && EqualsIgnoringCase(*ext, ".swf"))
				return Source::kSwf;
			return Source::kFile;
		}

		struct ImageRow
		{
			explicit ImageRow(const Image& media) : source(SourceFor(media.file)) {}

			Source source;
			std::atomic_bool cancelled{};
			std::future<std::optional<Support::ImageAnimation>> pending;
			std::optional<Support::ImageAnimation> animation;
			std::optional<dmui::ImageResource> texture;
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

			void Animate(const Image& media, dmui::Client& client, ImageDecoders decoders)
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
								[this, path = useFallback ? media.fallback : media.file,
									symbol = media.symbol, decoders, kind = source]()
									-> std::optional<Support::ImageAnimation>
								{
									struct Slot
									{
										~Slot() { decoderSlots.release(); }
									} slot;
									if (kind == Source::kSwf)
										return decoders.swf(path, symbol, cancelled);
									return decoders.gif(path, cancelled);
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
					try
					{
						animation = pending.get();
					}
					catch (const std::exception&)
					{
						if (!useFallback && !media.fallback.empty())
						{
							useFallback = true;
							source = SourceFor(media.fallback);
							return;
						}

						throw;
					}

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
				else if (client.LastResult() != DMUI_RESULT_BUSY &&
						 client.LastResult() != DMUI_RESULT_HOST_NOT_READY &&
						 client.LastResult() != DMUI_RESULT_STALE_HANDLE)
				{
					error = DMUI_ResultToString(client.LastResult());
				}
			}

			void Draw(const Image& media, dmui::Client& client, ImageDecoders decoders,
				std::string_view help)
			{
				const auto& path = useFallback ? media.fallback : media.file;
				if (error.empty())
				{
					try
					{
						if (source != Source::kFile)
							Animate(media, client, decoders);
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
								const auto density = animation ? animation->rasterScale : 1.f;
								const auto w = static_cast<float>(info->contentWidth) / density;
								const auto h = static_cast<float>(info->contentHeight) / density;
								const auto available = dmui::ui::GetContentRegionAvail().x;
								if (w <= 0 || h <= 0)
									return;
								const auto maxScale = (w >= 256.f || h >= 256.f) ? 2.f : 1.f;
								const auto scale = std::min({maxScale,
									available / w,
									std::max(400.f, available * 0.65f) / h});
								if (scale > 0)
								{
									const auto offset = (available - w * scale) * 0.5f;
									dmui::ui::SetCursorPosX(dmui::ui::GetCursorPosX() + offset);
									if (dmui::ui::Image(texture->Handle(), {w * scale, h * scale}))
										DrawHoverHelp(help);
								}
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
						error = e.what();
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
		MappedPage& page, dmui::Client& client, ImageDecoders decoders)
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
						decoders,
						media = *row.image,
						key = Key{row.image->file, row.image->symbol, row.image->fallback},
						help = row.hoverHelp] {
						auto& image = cache->try_emplace(key, media).first->second;
						image.Draw(media, client, decoders, help);
					}};
			}
		}

		return [cache] { cache->clear(); };
	}
}
