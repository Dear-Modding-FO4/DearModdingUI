#include "../support/MCMTestSupport.h"
#include <DearModdingUI/MCM/GifAnimation.h>
#include <DearModdingUI/MCM/ImageRendering.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include "../support/D3DTestResources.h"
#include "../support/PresentationTestSupport.h"
#include <fstream>
#include <thread>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using namespace support::mcm;

	namespace
	{
		void WriteAnimation(const std::filesystem::path& path)
		{
			// Red/red canvas. The second frame replaces only the right pixel with blue.
			const uint8_t bytes[]{
				'G','I','F','8','9','a',2,0,1,0,0x80,0,0,255,0,0,0,0,255,
				0x21,0xff,11,'N','E','T','S','C','A','P','E','2','.','0',3,1,1,0,0,
				0x21,0xf9,4,4,5,0,0,0,0x2c,0,0,0,0,2,0,1,0,0,2,2,4,10,0,
				0x21,0xf9,4,4,10,0,0,0,0x2c,1,0,0,0,1,0,1,0,0,2,2,0x4c,1,0,0x3b
			};
			std::ofstream(path, std::ios::binary).write(
				reinterpret_cast<const char*>(bytes), sizeof(bytes));
		}
	}

	void run_mcm_media_checks(Runner& runner)
	{
		runner.test("MCM photo rows preserve order and restrict file paths", [] {
			const auto result = ParseConfig(R"({
				"modName":"Media","content":[
					{"id":"photo","type":"image","imagePath":"photos/banner.jpg"},
					{"id":"escape","type":"image","imagePath":"../outside.gif"},
					{"id":"next","type":"text","text":"Next"}]})");
			const auto& page = result.pages.at(0);
			const auto& photo = RowNamed(page, "photo");
			require(photo.emitted && !photo.unsupported &&
				photo.image->file == std::filesystem::path("photos/banner.jpg"),
				"photo row did not resolve");
			require(!RowNamed(page, "escape").emitted &&
				page.settings.groups.at(0).settings.at(1).id == "next",
				"invalid path emitted or settings reordered");
		});

		runner.test("MCM GIF composes a partial frame and respects delays and repeats", [] {
			using namespace std::chrono_literals;
			const TemporaryFileCleanup file{ TemporaryConfigPath("animation").replace_extension(".gif") };
			WriteAnimation(file.path);
			const auto clip = LoadGif(file.path, std::atomic_bool{false});
			require(clip.width == 2 && clip.height == 1 && clip.frames.size() == 2,
				"unexpected GIF dimensions or frame count");
			require(clip.frames[0].rgba == std::vector<uint8_t>{255,0,0,255,255,0,0,255} &&
				clip.frames[1].rgba == std::vector<uint8_t>{255,0,0,255,0,0,255,255},
				"partial GIF frame lost the preceding canvas or swapped channels");
			require(clip.plays == 2 && clip.FrameAt(49ms) == 0 && clip.FrameAt(50ms) == 1 &&
				clip.FrameAt(150ms) == 0 && clip.FrameAt(300ms) == 1,
				"GIF timing or finite loop handling changed");
		});
		runner.test("MCM bridge submits photo and animated GIF rows to D3D11", [] {
			using namespace DearModdingUI;
			namespace images = PresentationServices;
			using namespace std::chrono_literals;
			const TemporaryFileCleanup config{ TemporaryConfigPath("media-draw") };
			const TemporaryFileCleanup gif{ std::filesystem::path(config.path).replace_extension(".gif") };
			const TemporaryFileCleanup bmp{ std::filesystem::path(config.path).replace_extension(".bmp") };
			WriteAnimation(gif.path);
			// Single opaque red BGR pixel and one padding byte.
			const uint8_t bitmap[]{'B','M',58,0,0,0,0,0,0,0,54,0,0,0,40,0,0,0,
				1,0,0,0,1,0,0,0,1,0,24,0,0,0,0,0,4,0,0,0,0,0,0,0,0,0,0,0,
				0,0,0,0,0,0,0,0,0,0,255,0};
			std::ofstream(bmp.path, std::ios::binary).write(
				reinterpret_cast<const char*>(bitmap), sizeof(bitmap));
			std::ofstream(config.path) << R"({"modName":"Media","content":[)"
				<< R"({"type":"image","imagePath":")" << gif.path.filename().string()
				<< R"("},{"type":"image","imagePath":")" << bmp.path.filename().string() << R"("}]})";
			auto result = LoadConfig(config.path);
			auto& page = result.pages.at(0);
			const auto resources = support::CreateImageResources();
			images::SetDevice(resources.device.Get());
			struct ResetDevice { ~ResetDevice() { images::SetDevice(nullptr); } } reset;
			support::presentation::InteractiveImGui gui;
			RenderExecution::Guard execution{ RenderExecution::Phase::kFrameDraw };
			RenderExecution::ClientGuard drawing{ 1, true };
			DMUI_HostAPI api{};
			auto ui = UI::API();
			static DMUI_ImageHandle handles[2];
			handles[0] = handles[1] = DMUI_INVALID_IMAGE_HANDLE;
			ui.image = [](auto client, auto handle, const DMUI_ImageDrawOptions* options, auto* drawn) noexcept {
				const auto status = UI::API().image(client, handle, options, drawn);
				if (status == DMUI_RESULT_OK && *drawn)
					handles[options->size.x > 1.5f] = handle;
				return status;
			};
			api.ui = &ui;
			api.createImage = &images::CreateImage;
			api.updateImage = &images::UpdateImage;
			api.queryImage = &images::QueryImage;
			api.releaseImage = &images::ReleaseImage;
			api.loadImageFile = &images::LoadImageFile;
			dmui::Client client{ "media.test", "Media", {1, 0} };
			dmui::detail::ClientTestAccess::Bind(client, api, 1);
			auto release = AttachImageRendering(page, client);
			bool sawSecondFrame = false;
			const auto deadline = std::chrono::steady_clock::now() + 5s;
			do {
				images::BeginFrame();
				gui.Begin({}, false);
				const auto drawResult = dmui::detail::ClientTestAccess::Draw(client, [&] {
					for (auto& setting : page.settings.groups.at(0).settings)
						std::get<dmui::ReadOnlySettingControl>(setting.control).draw();
				});
				gui.End();
				images::CompleteRenderSubmission();
				require(drawResult == DMUI_RESULT_OK, "bridge page reported a UI failure");
				if (handles[1]) {
					Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
					view.Attach(images::RetainImageViewForTests(1, handles[1]));
					uint32_t w{}, h{};
					const auto pixels = support::ReadPixels(resources.device.Get(), resources.context.Get(),
						view.Get(), w, h);
					sawSecondFrame = w == 2 && h == 1 && pixels[6] == 255;
				}
				std::this_thread::sleep_for(5ms);
			} while ((!handles[0] || !sawSecondFrame) && std::chrono::steady_clock::now() < deadline);
			require(handles[0] && sawSecondFrame, "expected a still and the second animated frame on the device");
			release();
			DMUI_ImageInfo info{};
			for (auto handle : handles)
				require(images::QueryImage(1, handle, &info) == DMUI_RESULT_OK &&
					info.status == DMUI_IMAGE_STATUS_RELEASED, "page retained its image after close");
		});
	}
}
