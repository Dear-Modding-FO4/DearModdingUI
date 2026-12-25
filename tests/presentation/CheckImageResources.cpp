#include "../support/D3DTestResources.h"
#include "../support/PresentationTestSupport.h"
#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/host/UIAdapter.h>
#include <DearModdingUI/UI.h>
#include <imgui/imgui.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <thread>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using Microsoft::WRL::ComPtr;
	using support::CreateImageResources;
	using support::ReadPixels;
	using support::ReferenceCount;
	using support::presentation::ImGuiFrame;

	void run_presentation_image_resource_checks(Runner& runner)
	{
		runner.test("CPU images consume pixels and replace resources transactionally", [] {
			auto resources = CreateImageResources();
			ImGuiFrame frame;
			RenderExecution::Guard execution{
				RenderExecution::Phase::kFrameDraw
			};
			PresentationServices::SetDevice(resources.device.Get());
			PresentationServices::BeginFrame();

			std::array<uint8_t, 20> padded{
				1, 2, 3, 4, 5, 6, 7, 8,
				91, 92, 93, 94,
				9, 10, 11, 12, 13, 14, 15, 16
			};
			const std::vector<uint8_t> expectedOld{
				1, 2, 3, 4, 5, 6, 7, 8,
				9, 10, 11, 12, 13, 14, 15, 16
			};
			DMUI_ImageDescriptor descriptor{
				2,
				2,
				DMUI_PIXEL_FORMAT_RGBA8_UNORM,
				0,
				12,
				20,
				padded.data()
			};
			DMUI_ImageHandle image{};
			require(PresentationServices::CreateImage(
						21, &descriptor, &image) == DMUI_RESULT_OK,
				"padded CPU image creation failed");
			padded.fill(0);

			const DMUI_ImageDrawOptions options{
				{ 32.0f, 32.0f },
				{ 0.0f, 0.0f },
				{ 1.0f, 1.0f },
				{ 1.0f, 1.0f, 1.0f, 1.0f },
				0,
				0
			};
			{
				const RenderExecution::ClientGuard callback{ 21, true };
				uint32_t drawn{};
				require(PresentationServices::DrawImage(
							21, image, &options, &drawn) == DMUI_RESULT_OK && drawn,
					"created CPU image could not be drawn");
			}
			auto* oldView = PresentationServices::RetainImageViewForTests(21, image);
			require(oldView != nullptr, "created CPU view was not retained");
			oldView->Release();

			auto rejected = descriptor;
			rejected.accessibleByteCount = 19;
			rejected.pixels = expectedOld.data();
			require(PresentationServices::UpdateImage(
						21, image, &rejected) == DMUI_RESULT_INVALID_ARGUMENT,
				"short final-row extent was accepted");
			DMUI_ImageInfo info{};
			require(PresentationServices::QueryImage(21, image, &info) ==
						DMUI_RESULT_OK &&
					info.contentWidth == 2 &&
					info.contentHeight == 2,
				"rejected update changed image dimensions");

			std::array<uint8_t, 12> updated{
				21, 22, 23, 24,
				31, 32, 33, 34,
				41, 42, 43, 44
			};
			const auto expectedNew = std::vector<uint8_t>{
				updated.begin(), updated.end()
			};
			descriptor.width = 3;
			descriptor.height = 1;
			descriptor.rowPitch = 12;
			descriptor.accessibleByteCount = 12;
			descriptor.pixels = updated.data();
			require(PresentationServices::UpdateImage(
						21, image, &descriptor) == DMUI_RESULT_OK,
				"valid CPU image update failed");
			updated.fill(0);

			{
				const RenderExecution::ClientGuard callback{ 21, true };
				uint32_t drawn{};
				require(PresentationServices::DrawImage(
							21, image, &options, &drawn) == DMUI_RESULT_OK && drawn,
					"updated CPU image could not be drawn");
			}
			auto* newView = PresentationServices::RetainImageViewForTests(21, image);
			require(newView != nullptr, "updated CPU view was not retained");
			newView->Release();
			require(PresentationServices::ReleaseImage(21, image) ==
					DMUI_RESULT_OK,
				"CPU image release after queued draws failed");

			uint32_t width{};
			uint32_t height{};
			const auto oldPixels = ReadPixels(
				resources.device.Get(),
				resources.context.Get(),
				oldView,
				width,
				height);
			require(width == 2 && height == 2 && oldPixels == expectedOld,
				"queued old draw did not preserve original RGBA and alpha bytes");
			const auto newPixels = ReadPixels(
				resources.device.Get(),
				resources.context.Get(),
				newView,
				width,
				height);
			require(width == 3 && height == 1 && newPixels == expectedNew,
				"later draw did not expose updated RGBA and alpha bytes");
			PresentationServices::CompleteRenderSubmission();
			PresentationServices::InvalidateDevice();
		});

		runner.test("CPU image creation and updates enforce storage, thread, and resource ownership", [] {
			auto resources = CreateImageResources();
			RenderExecution::Guard execution{
				RenderExecution::Phase::kFrameObservation
			};
			PresentationServices::SetDevice(resources.device.Get());
			const std::array<uint8_t, 8> pixels{
				10, 20, 30, 40, 50, 60, 70, 80
			};
			DMUI_ImageDescriptor descriptor{
				2,
				1,
				DMUI_PIXEL_FORMAT_RGBA8_UNORM,
				0,
				8,
				8,
				pixels.data()
			};
			DMUI_ImageHandle image{};
			auto invalid = descriptor;
			invalid.rowPitch = 7;
			require(PresentationServices::CreateImage(
						22, &invalid, &image) == DMUI_RESULT_INVALID_ARGUMENT,
				"short CPU image row pitch was accepted");
			invalid = descriptor;
			invalid.width = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION + 1u;
			invalid.rowPitch = static_cast<uint64_t>(invalid.width) * 4u;
			invalid.accessibleByteCount = invalid.rowPitch;
			invalid.pixels = reinterpret_cast<const void*>(1);
			require(PresentationServices::CreateImage(
						22, &invalid, &image) == DMUI_RESULT_INVALID_ARGUMENT,
				"oversized CPU dimensions reached pixel memory");

			DMUI_Result workerResult{};
			std::thread worker{ [&] {
				DMUI_ImageHandle workerImage{};
				workerResult = PresentationServices::CreateImage(
					22, &descriptor, &workerImage);
			} };
			worker.join();
			require(workerResult == DMUI_RESULT_WRONG_THREAD,
				"CPU image creation accepted a non-render thread");

			require(PresentationServices::CreateImage(
						22, &descriptor, &image) == DMUI_RESULT_OK,
				"valid tight CPU image creation failed");
			workerResult = DMUI_RESULT_OK;
			std::thread updateWorker{ [&] {
				workerResult = PresentationServices::UpdateImage(
					22, image, &descriptor);
			} };
			updateWorker.join();
			require(workerResult == DMUI_RESULT_WRONG_THREAD,
				"CPU image update accepted a non-render thread");
			require(PresentationServices::UpdateImage(
						23, image, &descriptor) == DMUI_RESULT_STALE_HANDLE,
				"CPU image update ignored owner isolation");
			require(PresentationServices::ReleaseImage(22, image) == DMUI_RESULT_OK,
				"CPU slot could not be released for import");

			const DMUI_D3D11ImageDescriptor importedDescriptor{
				resources.view.Get(),
				0,
				0
			};
			DMUI_ImageHandle imported{};
			require(PresentationServices::ImportD3D11Image(
						22, &importedDescriptor, &imported) == DMUI_RESULT_OK,
				"import after CPU slot release failed");
			require(PresentationServices::UpdateImage(
						22, imported, &descriptor) ==
					DMUI_RESULT_UNSUPPORTED_RESOURCE,
				"CPU update mutated an imported SRV");
			require(PresentationServices::ReleaseImage(22, imported) ==
					DMUI_RESULT_OK,
				"imported image release failed");
			DMUI_ImageHandle reusedCpu{};
			require(PresentationServices::CreateImage(
						22, &descriptor, &reusedCpu) == DMUI_RESULT_OK &&
					PresentationServices::UpdateImage(
						22, reusedCpu, &descriptor) == DMUI_RESULT_OK,
				"import-to-CPU slot reuse retained imported provenance");
			auto replacement = CreateImageResources();
			PresentationServices::SetDevice(replacement.device.Get());
			require(PresentationServices::UpdateImage(
						22, reusedCpu, &descriptor) == DMUI_RESULT_STALE_HANDLE,
				"device replacement allowed an update to an invalidated CPU image");
			require(PresentationServices::ReleaseImage(22, reusedCpu) == DMUI_RESULT_OK,
				"invalidated CPU slot could not be released");
			PresentationServices::InvalidateDevice();
		});

		runner.test("sampled-image SRV formats accept HDR and depth and reject integer and stencil-only", [] {
			auto resources = CreateImageResources();
			RenderExecution::Guard execution{
				RenderExecution::Phase::kFrameObservation
			};
			PresentationServices::SetDevice(resources.device.Get());
			struct ViewFormat
			{
				DXGI_FORMAT texture;
				DXGI_FORMAT shaderView;
			};
			const auto makeView = [&](const ViewFormat& a_format) {
				const D3D11_TEXTURE2D_DESC description{
					16, 8, 1, 1, a_format.texture, { 1, 0 },
					D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0
				};
				ComPtr<ID3D11Texture2D> texture;
				require(SUCCEEDED(resources.device->CreateTexture2D(
							&description, nullptr, &texture)),
					"SRV format texture creation failed");
				D3D11_SHADER_RESOURCE_VIEW_DESC viewDescription{};
				viewDescription.Format = a_format.shaderView;
				viewDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
				viewDescription.Texture2D.MipLevels = 1;
				ComPtr<ID3D11ShaderResourceView> view;
				require(SUCCEEDED(resources.device->CreateShaderResourceView(
							texture.Get(), &viewDescription, &view)),
					"SRV format view creation failed");
				return view;
			};
			constexpr std::array accepted{
				ViewFormat{
					DXGI_FORMAT_R11G11B10_FLOAT,
					DXGI_FORMAT_R11G11B10_FLOAT },
				ViewFormat{
					DXGI_FORMAT_R24G8_TYPELESS,
					DXGI_FORMAT_R24_UNORM_X8_TYPELESS }
			};
			for (const auto& format : accepted)
			{
				auto view = makeView(format);
				const DMUI_D3D11ImageDescriptor descriptor{ view.Get(), 0, 0 };
				DMUI_ImageHandle image{};
				require(PresentationServices::ImportD3D11Image(
							31, &descriptor, &image) == DMUI_RESULT_OK,
					"sampleable HDR or depth SRV was rejected");
				require(PresentationServices::ReleaseImage(31, image) == DMUI_RESULT_OK,
					"sampleable SRV could not be released");
			}

			constexpr std::array formats{
				ViewFormat{
					DXGI_FORMAT_R10G10B10A2_TYPELESS,
					DXGI_FORMAT_R10G10B10A2_UINT },
				ViewFormat{
					DXGI_FORMAT_R24G8_TYPELESS,
					DXGI_FORMAT_X24_TYPELESS_G8_UINT }
			};
			for (const auto& format : formats)
			{
				const auto view = makeView(format);
				const DMUI_D3D11ImageDescriptor descriptor{
					view.Get(), 0, 0
				};
				DMUI_ImageHandle image{ 1 };
				require(PresentationServices::ImportD3D11Image(
							31, &descriptor, &image) ==
							DMUI_RESULT_UNSUPPORTED_RESOURCE &&
						image == DMUI_INVALID_IMAGE_HANDLE,
					"integer or stencil-only SRV was accepted");
			}
			const auto foreign = CreateImageResources();
			const DMUI_D3D11ImageDescriptor foreignDescriptor{ foreign.view.Get(), 0, 0 };
			DMUI_ImageHandle foreignImage{};
			require(PresentationServices::ImportD3D11Image(31, &foreignDescriptor, &foreignImage) ==
						DMUI_RESULT_UNSUPPORTED_RESOURCE,
				"SRV from another device was accepted");
			PresentationServices::InvalidateDevice();
		});

		runner.test("image handles retain queued draws and invalidate by device generation", [] {
			auto resources = CreateImageResources();
			ImGuiFrame frame;
			RenderExecution::Guard execution{
				RenderExecution::Phase::kFrameDraw
			};
			PresentationServices::SetDevice(resources.device.Get());
			PresentationServices::BeginFrame();
			const DMUI_D3D11ImageDescriptor descriptor{
				resources.view.Get(),
				0,
				0
			};
			auto* const queuedView = resources.view.Get();
			const auto consumerReferenceCount = ReferenceCount(queuedView);
			DMUI_ImageHandle image{};
			require(PresentationServices::ImportD3D11Image(
						7, &descriptor, &image) == DMUI_RESULT_OK,
				"valid same-device image import failed");
			require(ReferenceCount(queuedView) == consumerReferenceCount + 1,
				"image import did not retain the SRV");
			const DMUI_ImageDrawOptions options{
				{ 128.0f, 128.0f },
				{ 0.0f, 0.0f },
				{ 1.0f, 1.0f },
				{ 1.0f, 1.0f, 1.0f, 1.0f },
				1,
				0
			};
			{
				const RenderExecution::ClientGuard callback{ 7, true };
				uint32_t drawn{};
				require(PresentationServices::DrawImage(7, image, &options, &drawn) ==
						DMUI_RESULT_OK && drawn,
					"queued image draw failed");
			}
			require(ReferenceCount(queuedView) == consumerReferenceCount + 2,
				"queued draw did not acquire a submission lease");
			require(PresentationServices::ReleaseImage(7, image) ==
					DMUI_RESULT_OK,
				"release after a queued draw failed");
			require(ReferenceCount(queuedView) == consumerReferenceCount + 1,
				"handle release dropped the queued submission lease");
			resources.view.Reset();
			D3D11_SHADER_RESOURCE_VIEW_DESC queuedDescription{};
			queuedView->GetDesc(&queuedDescription);
			require(
				queuedDescription.ViewDimension ==
					D3D11_SRV_DIMENSION_TEXTURE2D,
				"consumer release destroyed the SRV before submission");
			PresentationServices::CompleteRenderSubmission();

			auto replacementResources = CreateImageResources();
			PresentationServices::SetDevice(replacementResources.device.Get());
			const DMUI_D3D11ImageDescriptor replacementDescriptor{
				replacementResources.view.Get(),
				0,
				0
			};
			DMUI_ImageHandle replacement{};
			require(PresentationServices::ImportD3D11Image(
						7, &replacementDescriptor, &replacement) ==
					DMUI_RESULT_OK,
				"replacement image import failed");
			PresentationServices::InvalidateDevice();
			DMUI_ImageInfo info{};
			require(PresentationServices::QueryImage(7, replacement, &info) ==
						DMUI_RESULT_OK &&
					info.status == DMUI_IMAGE_STATUS_INVALIDATED,
				"device loss did not invalidate the image handle");

			PresentationServices::SetDevice(replacementResources.device.Get());
			{
				const RenderExecution::ClientGuard callback{ 7, true };
				dmui::ui::detail::ScopedContext context{ &UI::API(), 7 };
				require(!dmui::ui::Image({ replacement }, options) &&
						context.Result() == DMUI_RESULT_OK,
					"device-lost image poisoned the page's sticky UI result");
				require(PresentationServices::ReleaseImage(7, replacement) == DMUI_RESULT_OK,
					"device-lost handle could not be released");
				require(!dmui::ui::Image({ replacement }, options) &&
						context.Result() == DMUI_RESULT_STALE_HANDLE,
					"released image failed to report a stale handle");
			}
			DMUI_ImageHandle reused{};
			require(PresentationServices::ImportD3D11Image(
						7, &replacementDescriptor, &reused) ==
						DMUI_RESULT_OK,
				"recycled image import failed");
			require(PresentationServices::ReleaseImage(8, reused) ==
						DMUI_RESULT_STALE_HANDLE,
				"recycled image ignored owner isolation");
			require(static_cast<uint32_t>(reused) == static_cast<uint32_t>(replacement) &&
					PresentationServices::QueryImage(7, replacement, &info) == DMUI_RESULT_STALE_HANDLE,
				"reused slot did not reject the previous generation");
			require(PresentationServices::ReleaseImage(7, reused) ==
					DMUI_RESULT_OK,
				"recycled image release failed");
			PresentationServices::InvalidateDevice();
		});
	}
}
