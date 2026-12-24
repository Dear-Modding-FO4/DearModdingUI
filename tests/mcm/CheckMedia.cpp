#include "../support/MCMTestSupport.h"
#include <DearModdingUI/MCM/ImageRendering.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include "../support/D3DTestResources.h"
#include "../support/PresentationTestSupport.h"
#include <fstream>

namespace vmm_tests
{
	using namespace DearModdingUI::MCM;
	using namespace support::mcm;

	namespace
	{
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
				auto release = AttachImageRendering(page, client, OpenFakeClip);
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
