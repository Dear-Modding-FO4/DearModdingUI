#include "../support/MCMTestSupport.h"
#include <Platform/images/Animation.h>
#include <DearModdingUI/MCM/ImageRendering.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include "../support/D3DTestResources.h"
#include "../support/PresentationTestSupport.h"
#include <array>
#include <fstream>
#include <thread>
#include <set>
#include <iostream>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using DearModdingUI::Media::LoadGifAnimation;
	using DearModdingUI::Media::LoadSwfAnimation;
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

			std::ofstream(path, std::ios::binary)
				.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
		}
	}

	void run_mcm_media_checks(Runner& runner)
	{
		runner.test("MCM native MovieClip renders its own colors and timeline",
			[]
			{
				using namespace std::chrono_literals;
				// Hand-built uncompressed SWF: a 4x4 square changes from red to blue at 10 fps.
				const uint8_t bytes[]{
					0x46, 0x57, 0x53, 0x09, 0x70, 0x00, 0x00, 0x00, 0x40, 0x02, 0x80, 0x02, 0x80, 0x00,
					0x0a, 0x01, 0x00, 0x19, 0x08, 0x01, 0x00, 0x40, 0x02, 0x80, 0x02, 0x80, 0x01, 0x00,
					0xff, 0x00, 0x00, 0xff, 0x00, 0x10, 0x13, 0xb0, 0xa1, 0xb2, 0xa1, 0xb1, 0x61, 0xb3,
					0x60, 0x00, 0x19, 0x08, 0x02, 0x00, 0x40, 0x02, 0x80, 0x02, 0x80, 0x01, 0x00, 0x00,
					0x00, 0xff, 0xff, 0x00, 0x10, 0x13, 0xb0, 0xa1, 0xb2, 0xa1, 0xb1, 0x61, 0xb3, 0x60,
					0x00, 0xd8, 0x09, 0x03, 0x00, 0x02, 0x00, 0x85, 0x06, 0x02, 0x01, 0x00, 0x01, 0x00,
					0x40, 0x00, 0x85, 0x06, 0x02, 0x01, 0x00, 0x02, 0x00, 0x40, 0x00, 0x00, 0x00, 0x09,
					0x13, 0x01, 0x00, 0x03, 0x00, 0x43, 0x6c, 0x69, 0x70, 0x00, 0x40, 0x00, 0x00, 0x00,
				};
				const TemporaryFileCleanup file{
					TemporaryConfigPath("movieclip").replace_extension(".swf")};
				std::ofstream(file.path, std::ios::binary)
					.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
				const auto clip = LoadSwfAnimation(file.path, "Clip", std::atomic_bool{false});
				require(clip.width == 4 && clip.height == 4 && clip.frames.size() == 2,
					"wrong MovieClip bounds or frames");
				const auto& red = clip.frames[0].rgba;
				const auto& blue = clip.frames[1].rgba;
				require(red[20] == 255 && red[22] == 0 && red[23] == 255 && blue[20] == 0 &&
							blue[22] == 255 && blue[23] == 255,
					"wrong MovieClip fill or layer");
				require(
					clip.FrameAt(99ms) == 0 && clip.FrameAt(100ms) == 1 && clip.FrameAt(200ms) == 0,
					"wrong MovieClip playback timing");
			});

		runner.test("Clipped SWF fills extend the edge color and tiled fills repeat",
			[]
			{
				// A two-pixel red/blue bitmap fills an eight-pixel-wide rectangle.
				// Both symbols share the same bitmap and differ only in fill style.
				const uint8_t bytes[]{
					0x46, 0x57, 0x53, 0x09, 0xa4, 0x00, 0x00, 0x00, 0x48, 0x01, 0x40, 0x00, 0x14, 0x00,
					0x00, 0x0a, 0x01, 0x00, 0x14, 0x09, 0x01, 0x00, 0x05, 0x02, 0x00, 0x01, 0x00, 0x78,
					0x9c, 0xfb, 0xff, 0x9f, 0x81, 0x01, 0x84, 0x00, 0x13, 0xf4, 0x03, 0xfd, 0x20, 0x08,
					0x02, 0x00, 0x48, 0x01, 0x40, 0x00, 0x14, 0x00, 0x01, 0x40, 0x01, 0x00, 0xd9, 0x40,
					0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x10, 0x13, 0xb8, 0xa0, 0xdd, 0x14, 0x6e, 0x58,
					0x37, 0x7b, 0x00, 0x00, 0x20, 0x08, 0x03, 0x00, 0x48, 0x01, 0x40, 0x00, 0x14, 0x00,
					0x01, 0x41, 0x01, 0x00, 0xd9, 0x40, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x10, 0x13,
					0xb8, 0xa0, 0xdd, 0x14, 0x6e, 0x58, 0x37, 0x7b, 0x00, 0x00, 0xcf, 0x09, 0x04, 0x00,
					0x01, 0x00, 0x85, 0x06, 0x02, 0x01, 0x00, 0x02, 0x00, 0x40, 0x00, 0x00, 0x00, 0xcf,
					0x09, 0x05, 0x00, 0x01, 0x00, 0x85, 0x06, 0x02, 0x01, 0x00, 0x03, 0x00, 0x40, 0x00,
					0x00, 0x00, 0x10, 0x13, 0x02, 0x00, 0x04, 0x00, 0x54, 0x69, 0x6c, 0x65, 0x00, 0x05,
					0x00, 0x43, 0x6c, 0x69, 0x70, 0x00, 0x40, 0x00, 0x00, 0x00,
				};
				const TemporaryFileCleanup file{
					TemporaryConfigPath("bitmap-wrap").replace_extension(".swf")};
				std::ofstream(file.path, std::ios::binary)
					.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
				const auto tiled = LoadSwfAnimation(file.path, "Tile", std::atomic_bool{false});
				const auto clipped = LoadSwfAnimation(file.path, "Clip", std::atomic_bool{false});
				require(tiled.width == 8 && clipped.width == 8, "incorrect bitmap fixture bounds");
				const auto& repeated = tiled.frames.at(0).rgba;
				const auto& extended = clipped.frames.at(0).rgba;
				require(repeated[16] > 230 && repeated[18] < 25 && extended[16] < 25 &&
							extended[18] > 230 && extended[19] > 230,
					"out-of-bounds bitmap pixel did not use the correct wrap mode");
			});

		wchar_t* env{};
		size_t size{};
		_wdupenv_s(&env, &size, L"DMUI_TEST_NATIVE_MCM_CONFIG");
		const std::unique_ptr<wchar_t, decltype(&std::free)> configPath(env, std::free);
		if (const auto* config = configPath.get())
		{
			runner.test("Installed MCM config renders every library symbol directly from SWF",
				[config]
				{
					auto result = LoadConfig(config);
					std::set<std::pair<std::filesystem::path, std::string>> symbols;
					size_t rows{};
					for (const auto& page : result.pages)
						for (const auto& row : page.rows)
						{
							if (!row.image)
								continue;
							const auto& image = *row.image;
							require(row.emitted && !row.unsupported &&
										image.file.extension() == L".swf",
								"expected native SWF source for " + image.symbol);
							symbols.emplace(image.file, image.symbol);
							++rows;
						}
					require(rows > 0, "no native media rows in selected config");
					for (const auto& [file, symbol] : symbols)
					{
						try
						{
							const auto clip =
								LoadSwfAnimation(file, symbol, std::atomic_bool{false});
							require(
								!clip.frames.empty() && clip.width && clip.height, "empty symbol");
							for (const auto& frame : clip.frames)
								require(frame.rgba.size() == size_t(clip.width) * clip.height * 4,
									"invalid frame");
							bool visible = false;
							for (size_t i = 3; i < clip.frames[0].rgba.size(); i += 4)
								visible |= clip.frames[0].rgba[i] != 0;
							require(visible, "empty first frame");
							if (clip.frames.size() > 1)
								require(
									clip.frames[0].rgba != clip.frames[1].rgba, "static animation");
							std::cout << symbol << " " << clip.width << "x" << clip.height
									  << " frames=" << clip.frames.size()
									  << " duration_ms=" << clip.frames.back().end.count() << '\n';
						}
						catch (const std::exception& error)
						{
							throw Failure(symbol + ": " + error.what());
						}
					}

					std::cout << "Native SWF: " << rows << " rows, " << symbols.size()
							  << " unique symbols\n";
				});
		}

		runner.test("MCM photo rows preserve order and restrict file paths",
			[]
			{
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

		runner.test("MCM GIF composes a partial frame and respects delays and repeats",
			[]
			{
				using namespace std::chrono_literals;
				const TemporaryFileCleanup file{
					TemporaryConfigPath("animation").replace_extension(".gif")};
				WriteAnimation(file.path);
				const auto decoded = LoadGifAnimation(file.path, std::atomic_bool{false});
				require(decoded.has_value(), "animated GIF sent to the still image loader");
				const auto& clip = *decoded;
				require(clip.width == 2 && clip.height == 1 && clip.frames.size() == 2,
					"unexpected GIF dimensions or frame count");
				require(
					clip.frames[0].rgba == std::vector<uint8_t>{255, 0, 0, 255, 255, 0, 0, 255} &&
						clip.frames[1].rgba == std::vector<uint8_t>{255, 0, 0, 255, 0, 0, 255, 255},
					"partial GIF frame lost the preceding canvas or swapped channels");
				require(clip.plays == 2 && clip.FrameAt(49ms) == 0 && clip.FrameAt(50ms) == 1 &&
							clip.FrameAt(150ms) == 0 && clip.FrameAt(300ms) == 1,
					"GIF timing or finite loop handling changed");
			});

		runner.test("MCM uses the host for still images and plays the animated fallback on D3D11",
			[]
			{
				using namespace DearModdingUI;
				namespace images = PresentationServices;
				using namespace std::chrono_literals;
				const TemporaryFileCleanup folder{
					TemporaryConfigPath("media-draw").replace_extension()};
				const TemporaryFileCleanup loose{folder.path / "DMUI"};
				std::filesystem::create_directories(loose.path);
				const TemporaryFileCleanup config{folder.path / "config.json"};
				const TemporaryFileCleanup library{folder.path / "lib.swf"};
				const TemporaryFileCleanup gif{loose.path / "Badge.gif"};
				std::ofstream(library.path, std::ios::binary) << "unsupported library";
				WriteAnimation(gif.path);
				const TemporaryFileCleanup still{folder.path / "Preview.GIF"};
				const uint8_t single[]{
					'G','I','F','8','9','a',3,0,1,0,0x80,0,0,255,0,0,0,0,255,
					0x2c,0,0,0,0,3,0,1,0,0,2,2,0x84,0x0b,0,0x3b
				};
				std::ofstream(still.path, std::ios::binary)
					.write(reinterpret_cast<const char*>(single), sizeof(single));
				const TemporaryFileCleanup bmp{loose.path / "Poster.bmp"};
				// Single opaque red BGR pixel and one padding byte.
				const uint8_t bitmap[]{
					'B','M',58,0,0,0,0,0,0,0,54,0,0,0,40,0,0,0,
					1,0,0,0,1,0,0,0,1,0,24,0,0,0,0,0,4,0,0,0,0,0,0,0,0,0,0,0,
					0,0,0,0,0,0,0,0,0,0,255,0
				};
				std::ofstream(bmp.path, std::ios::binary)
					.write(reinterpret_cast<const char*>(bitmap), sizeof(bitmap));
				std::ofstream(config.path)
					<< R"({"modName":"Media","content":[)"
					<< R"({"type":"image","className":"Badge","libName":")"
					<< folder.path.filename().string() << R"("},)"
					<< R"({"type":"image","className":"Poster","libName":")"
					<< folder.path.filename().string() << R"("},)"
					<< R"({"type":"image","imagePath":"Preview.GIF"}]})";
				auto result = LoadConfig(config.path);
				auto& page = result.pages.at(0);
				require(page.rows.at(0).image->file == library.path &&
							page.rows.at(0).image->fallback == gif.path &&
							page.rows.at(1).image->fallback == bmp.path,
					"parser did not retain both the native and loose candidates");
				const auto resources = support::CreateImageResources();
				images::SetDevice(resources.device.Get());
				struct ResetDevice
				{
					~ResetDevice() { images::SetDevice(nullptr); }
				} reset;
				support::presentation::InteractiveImGui gui;
				RenderExecution::Guard execution{RenderExecution::Phase::kFrameDraw};
				RenderExecution::ClientGuard drawing{1, true};
				DMUI_HostAPI api{};
				auto ui = UI::API();
				// The BMP, animation and still GIF are one, two and three pixels wide.
				static std::array<DMUI_ImageHandle, 3> handles;
				handles.fill(DMUI_INVALID_IMAGE_HANDLE);
				ui.image = [](auto client,
							   auto handle,
							   const DMUI_ImageDrawOptions* options,
							   auto* drawn) noexcept
				{
					const auto status = UI::API().image(client, handle, options, drawn);
					if (status == DMUI_RESULT_OK && *drawn &&
						options->size.x >= 1 && options->size.x <= 3)
						handles[static_cast<size_t>(options->size.x) - 1] = handle;
					return status;
				};

				api.ui = &ui;
				api.createImage = &images::CreateImage;
				api.updateImage = &images::UpdateImage;
				api.queryImage = &images::QueryImage;
				api.releaseImage = &images::ReleaseImage;
				static unsigned gifRequests, bmpRequests;
				gifRequests = bmpRequests = 0;
				api.loadImageFile = [](auto owner, const char* path, DMUI_ImageHandle* out) noexcept
					-> DMUI_Result
				{
					const std::string_view name(path);
					if (name.ends_with("Preview.GIF"))
					{
						if (++gifRequests == 1)
							return DMUI_RESULT_BUSY;
					}
					else if (name.ends_with("Poster.bmp"))
						++bmpRequests;
					else
						return DMUI_RESULT_INVALID_ARGUMENT;
					return images::LoadImageFile(owner, path, out);
				};
				dmui::Client client{"media.test", "Media", {1, 0}};
				dmui::detail::ClientTestAccess::Bind(client, api, 1);
				auto release =
					AttachImageRendering(page, client, {LoadGifAnimation, LoadSwfAnimation});
				bool sawSecondFrame = false;
				const auto deadline = std::chrono::steady_clock::now() + 5s;
				do
				{
					images::BeginFrame();
					gui.Begin({}, false);
					const auto drawResult = dmui::detail::ClientTestAccess::Draw(client,
						[&]
						{
							for (auto& setting : page.settings.groups.at(0).settings)
								std::get<dmui::ReadOnlySettingControl>(setting.control).draw();
						});
					gui.End();
					images::CompleteRenderSubmission();
					require(drawResult == DMUI_RESULT_OK, "bridge page reported a UI failure");
					if (handles[1])
					{
						Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
						view.Attach(images::RetainImageViewForTests(1, handles[1]));
						uint32_t w{}, h{};
						const auto pixels = support::ReadPixels(
							resources.device.Get(), resources.context.Get(), view.Get(), w, h);
						sawSecondFrame = w == 2 && h == 1 && pixels[6] == 255;
					}

					std::this_thread::sleep_for(5ms);
				} while ((!handles[0] || !handles[2] || !sawSecondFrame) &&
						 std::chrono::steady_clock::now() < deadline);
				require(gifRequests == 2 && bmpRequests == 1,
					"expected one file load per still and one retry after busy");
				require(handles[0] && handles[2] && sawSecondFrame,
					"expected both stills and the second animated frame on the device");
				release();
				DMUI_ImageInfo info{};
				for (auto handle : handles)
					require(images::QueryImage(1, handle, &info) == DMUI_RESULT_OK &&
								info.status == DMUI_IMAGE_STATUS_RELEASED,
						"page retained its image after close");
			});
	}
}
