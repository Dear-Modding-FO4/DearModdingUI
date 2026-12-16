#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <Support/ImageAnimation.h>

#include <atomic>
#include <functional>
#include <optional>

namespace DearModdingUI::MCM
{
	struct ImageDecoders
	{
		// An empty result identifies a still GIF for Client::LoadImageFile.
		std::optional<Support::ImageAnimation> (&gif)(
			const std::filesystem::path&, const std::atomic_bool&);
		Support::ImageAnimation (&swf)(
			const std::filesystem::path&, std::string_view, const std::atomic_bool&);
	};

	// Release page-local image handles and animation frames when the page closes.
	[[nodiscard]] std::function<void()> AttachImageRendering(
		MappedPage& page, dmui::Client& client, ImageDecoders decoders);
}
