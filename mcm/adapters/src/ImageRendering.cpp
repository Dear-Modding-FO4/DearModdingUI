#include <DearModdingUI/MCM/ImageRendering.h>

#include <DearModdingUI/Draw.h>
#include <DearModdingUI/UI.h>

#include <algorithm>
#include <stdexcept>

namespace DearModdingUI::MCM
{
	namespace
	{
		namespace ui = dmui::ui;

		[[nodiscard]] float FitScale(MovieClip::Size a_size, float a_available)
		{
			const auto largest = a_size.width >= 256.0f || a_size.height >= 256.0f ? 2.0f : 1.0f;
			return (std::min)({ largest,
				a_available / a_size.width,
				(std::max)(400.0f, a_available * 0.65f) / a_size.height });
		}
	}

	void PageClips::Draw(const std::string& a_id, const Image& a_image)
	{
		auto& clip = clips_[{ a_image.file, a_image.symbol }];
		if (clip.error.empty())
		{
			try
			{
				Draw(a_id, a_image, clip);
				return;
			}
			catch (const std::exception& error)
			{
				clip = {};
				clip.error = error.what();
			}
		}
		ui::Text(a_image.symbol + ": " + clip.error, { .wrap = true });
	}

	void PageClips::Draw(const std::string& a_id, const Image& a_media, Clip& a_clip)
	{
		if (!a_clip.movie)
			a_clip.movie = open_(a_media.file, a_media.symbol);
		const auto size = a_clip.movie->Update();
		// The cell's width is known only once a canvas is in it.
		const auto area = ui::Canvas(a_id,
			{ .heightUnits = (std::max)(a_clip.height, 1.0f) / ui::Metrics().unit });
		if (size.width <= 0.0f || size.height <= 0.0f)
			return;
		const auto scale = FitScale(size, area.Width());
		if (scale <= 0.0f)
			return;
		a_clip.height = size.height * scale;
		// Draw at the size shown so text and outlines stay sharp.
		const auto picture = a_clip.movie->Render(scale);
		if (!picture.view)
			return;
		if (!a_clip.image || picture.view != a_clip.view)
		{
			a_clip.image =
				client_.CreateImageFromD3D11(picture.view, picture.width, picture.height);
			if (!a_clip.image)
				throw std::runtime_error(DMUI_ResultToString(a_clip.image.Info().failure));
			a_clip.view = picture.view;
		}
		const auto left = area.min.x + (area.Width() - size.width * scale) * 0.5f;
		ui::Draw([&](ui::Shapes& a_shapes) {
			a_shapes.Image(a_clip.image,
				{ left, area.min.y },
				{ left + size.width * scale, area.min.y + a_clip.height });
		});
	}
}
