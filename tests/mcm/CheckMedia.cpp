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

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using DearModdingUI::Media::LoadGifAnimation;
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

		std::unique_ptr<MovieClip> RejectLibrary(const std::filesystem::path&, std::string_view)
		{
			throw std::runtime_error("unsupported library");
		}

		struct FakeStage
		{
			ID3D11ShaderResourceView* view{};
			MovieClip::Size artwork;
			float scale{};
			std::string symbol;
			bool failed{};
			unsigned live{};
		} stage;

		std::unique_ptr<MovieClip> OpenFakeClip(const std::filesystem::path&, std::string_view symbol)
		{
			struct Fake final : MovieClip
			{
				Fake() { ++stage.live; }
				~Fake() override { --stage.live; }
				Size Update() override
				{
					if (stage.failed)
						throw std::runtime_error("the game stopped the clip");
					return stage.artwork;
				}
				Picture Render(float scale) override
				{
					stage.scale = scale;
					return { stage.view, 1, 1 };
				}
			};
			stage.symbol = symbol;
			return std::make_unique<Fake>();
		}
	}

	void run_mcm_media_checks(Runner& runner)
	{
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
				std::ofstream(library.path) << "library";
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
					AttachImageRendering(page, client, {LoadGifAnimation, RejectLibrary});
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

		runner.test("MCM clips drawn by the game wait for artwork and import each texture once",
			[]
			{
				using namespace DearModdingUI;
				namespace images = PresentationServices;
				const TemporaryFileCleanup folder{
					TemporaryConfigPath("clip-draw").replace_extension()};
				std::filesystem::create_directories(folder.path);
				const TemporaryFileCleanup config{folder.path / "config.json"};
				const TemporaryFileCleanup library{folder.path / "lib.swf"};
				std::ofstream(library.path) << "library";
				std::ofstream(config.path)
					<< R"({"modName":"Media","content":[{"type":"image","className":"View.Clip","libName":")"
					<< folder.path.filename().string() << R"("}]})";
				auto result = LoadConfig(config.path);
				auto& page = result.pages.at(0);
				require(page.rows.at(0).emitted, "library clip row was not emitted");

				const auto first = support::CreateImageResources();
				images::SetDevice(first.device.Get());
				struct Reset
				{
					~Reset()
					{
						images::SetDevice(nullptr);
						stage = {};
					}
				} reset;
				support::presentation::InteractiveImGui gui;
				RenderExecution::Guard execution{RenderExecution::Phase::kFrameDraw};
				RenderExecution::ClientGuard drawing{1, true};
				static unsigned imports, drawn;
				static DMUI_Vec2 drawnSize;
				imports = drawn = 0;
				DMUI_HostAPI api{};
				auto ui = UI::API();
				ui.image = [](auto client, auto handle, const DMUI_ImageDrawOptions* options,
							   auto* visible) noexcept
				{
					++drawn;
					drawnSize = options->size;
					return UI::API().image(client, handle, options, visible);
				};
				api.ui = &ui;
				api.queryImage = &images::QueryImage;
				api.releaseImage = &images::ReleaseImage;
				api.importD3D11Image = [](auto owner, const auto* description, auto* out) noexcept
				{
					++imports;
					return images::ImportD3D11Image(owner, description, out);
				};
				dmui::Client client{"media.test", "Media", {1, 0}};
				dmui::detail::ClientTestAccess::Bind(client, api, 1);
				auto release = AttachImageRendering(page, client, {LoadGifAnimation, OpenFakeClip});
				const auto frame = [&]
				{
					images::BeginFrame();
					gui.Begin({}, false);
					const auto drawResult = dmui::detail::ClientTestAccess::Draw(client,
						[&]
						{
							std::get<dmui::ReadOnlySettingControl>(
								page.settings.groups.at(0).settings.at(0).control).draw();
						});
					gui.End();
					images::CompleteRenderSubmission();
					require(drawResult == DMUI_RESULT_OK, "clip row reported a UI failure");
				};

				stage.view = first.view.Get();
				frame();
				require(stage.symbol == "View.Clip" && !drawn && !imports,
					"a clip without artwork was drawn");
				stage.artwork = {8, 4};
				frame();
				frame();
				require(imports == 1 && drawn == 2 && drawnSize.x == 8 * stage.scale &&
							drawnSize.y == 4 * stage.scale,
					"clip was imported again or drawn at its texture size");
				Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> resized;
				Microsoft::WRL::ComPtr<ID3D11Resource> texture;
				first.view->GetResource(texture.GetAddressOf());
				require(SUCCEEDED(first.device->CreateShaderResourceView(
							texture.Get(), nullptr, resized.GetAddressOf())),
					"could not create the replacement view");
				stage.view = resized.Get();
				frame();
				require(imports == 2 && drawn == 3, "a resized clip kept its old texture");
				stage.failed = true;
				frame();
				frame();
				require(drawn == 3, "a failed clip kept drawing");
				release();
				require(!stage.live, "page kept its clip after close");
			});
	}
}
