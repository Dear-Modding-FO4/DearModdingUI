#include <DearModdingUI/MCM/GameMovieClip.h>

#include <F4SE/F4SE.h>
#include <RE/B/BSGraphics.h>
#include <RE/B/BSScaleformManager.h>
#include <RE/B/BSScaleformRenderer.h>
#include <Scaleform/G/GFx_Loader.h>
#include <Scaleform/G/GFx_Movie.h>
#include <Scaleform/G/GFx_MovieDef.h>
#include <Scaleform/G/GFx_Value.h>
#include <Scaleform/G/GFx_Viewport.h>

#include <Platform/rendering/D3D11State.h>
#include <Support/Utf8.h>

#include <d3d11.h>
#include <wrl/client.h>

// Declares BYTE data, so it follows the Windows headers.
#include <DearModdingUI/shaders/StraightAlphaCS.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <stdexcept>

namespace DearModdingUI::MCM
{
	namespace
	{
		namespace GFx = Scaleform::GFx;
		using Microsoft::WRL::ComPtr;
		using Clock = std::chrono::steady_clock;

		constexpr float kMaximumPixels{ 4096.0f };

		// Scaleform's D3D11 HAL. These slots match on 1.10.163, 1.10.984 and 1.11.240.
		class RenderHal
		{
		public:
			[[nodiscard]] static RenderHal& From(const RE::BSScaleformRenderer& a_renderer) noexcept
			{
				return *reinterpret_cast<RenderHal*>(a_renderer.renderConfig.get());
			}

			// The caller owns the returned reference.
			[[nodiscard]] void* CreateRenderTarget(ID3D11View* a_color, ID3D11View* a_depth)
			{
				return Slot<void* (*)(RenderHal*, ID3D11View*, ID3D11View*)>(this, 98)(this, a_color, a_depth);
			}

			void PushRenderTarget(const std::array<float, 4>& a_frame, void* a_target)
			{
				constexpr uint32_t transparent{};
				Slot<void (*)(RenderHal*, const float*, void*, uint32_t, const uint32_t*)>(this, 24)(
					this, a_frame.data(), a_target, 0, &transparent);
			}

			void PopRenderTarget()
			{
				Slot<void (*)(RenderHal*, uint32_t)>(this, 25)(this, 0);
			}

			static void Release(void* a_target)
			{
				Slot<void (*)(void*)>(a_target, 2)(a_target);
			}

		private:
			template <class Function>
			[[nodiscard]] static Function Slot(void* a_object, size_t a_index) noexcept
			{
				return reinterpret_cast<Function>((*static_cast<void***>(a_object))[a_index]);
			}
		};

		void BeginScene(RE::BSScaleformRenderer* a_renderer)
		{
			static const REL::Relocation<void (*)(RE::BSScaleformRenderer*)> function{
				REL::VariantID{ 1016804, 2284941 }
			};
			function(a_renderer);
		}

		void EndScene(RE::BSScaleformRenderer* a_renderer)
		{
			static const REL::Relocation<void (*)(RE::BSScaleformRenderer*)> function{
				REL::VariantID{ 1362130, 2284942 }
			};
			function(a_renderer);
		}

		bool DisplayMovie(RE::BSScaleformRenderer* a_renderer, const GFx::Movie& a_movie)
		{
			static const REL::Relocation<bool (*)(RE::BSScaleformRenderer*, const void*, bool)> function{
				REL::VariantID{ 1096456, 2284943 }
			};
			return function(a_renderer, &a_movie.GetDisplayHandle(), true);
		}

		void Check(HRESULT a_result)
		{
			if (FAILED(a_result))
				throw std::runtime_error("The game's device could not create a clip texture");
		}

		// Textures and the wrapped target. Lives and dies on the render thread.
		class Canvas
		{
		public:
			Canvas(ID3D11Device* a_device, RenderHal& a_hal, uint32_t a_width, uint32_t a_height) :
				width(a_width),
				height(a_height)
			{
				D3D11_TEXTURE2D_DESC description{
					.Width = width,
					.Height = height,
					.MipLevels = 1,
					.ArraySize = 1,
					.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
					.SampleDesc = { 1, 0 },
					.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE
				};
				ComPtr<ID3D11Texture2D> texture;
				Check(a_device->CreateTexture2D(&description, nullptr, texture.GetAddressOf()));
				Check(a_device->CreateRenderTargetView(texture.Get(), nullptr, target_.GetAddressOf()));
				Check(a_device->CreateShaderResourceView(texture.Get(), nullptr, premultiplied_.GetAddressOf()));

				description.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
				Check(a_device->CreateTexture2D(&description, nullptr, texture.ReleaseAndGetAddressOf()));
				Check(a_device->CreateUnorderedAccessView(texture.Get(), nullptr, output_.GetAddressOf()));
				Check(a_device->CreateShaderResourceView(texture.Get(), nullptr, straight_.GetAddressOf()));

				// Flash masks draw through the stencil buffer.
				description.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
				description.BindFlags = D3D11_BIND_DEPTH_STENCIL;
				Check(a_device->CreateTexture2D(&description, nullptr, texture.ReleaseAndGetAddressOf()));
				Check(a_device->CreateDepthStencilView(texture.Get(), nullptr, depth_.GetAddressOf()));

				Check(a_device->CreateComputeShader(
					g_StraightAlphaCS, sizeof(g_StraightAlphaCS), nullptr, shader_.GetAddressOf()));
				wrapped_ = a_hal.CreateRenderTarget(target_.Get(), depth_.Get());
				if (!wrapped_)
					throw std::runtime_error("Scaleform could not use the clip texture");
			}

			~Canvas()
			{
				if (wrapped_)
					RenderHal::Release(wrapped_);
			}

			Canvas(const Canvas&) = delete;
			Canvas& operator=(const Canvas&) = delete;

			// The UI pass has already opened a Scaleform frame but not this menu's scene.
			[[nodiscard]] bool Draw(ID3D11DeviceContext* a_context,
				RE::BSScaleformRenderer* a_renderer, const GFx::Movie& a_movie)
			{
				a_context->ClearDepthStencilView(
					depth_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
				auto& hal = RenderHal::From(*a_renderer);
				hal.PushRenderTarget(
					{ 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height) }, wrapped_);
				BeginScene(a_renderer);
				const auto shown = DisplayMovie(a_renderer, a_movie);
				EndScene(a_renderer);
				hal.PopRenderTarget();
				if (shown)
					StraightenAlpha(a_context);
				return shown;
			}

			[[nodiscard]] ID3D11ShaderResourceView* View() const noexcept { return straight_.Get(); }

			const uint32_t width;
			const uint32_t height;

		private:
			void StraightenAlpha(ID3D11DeviceContext* a_context)
			{
				Rendering::ShaderState<ID3D11ComputeShader> shader;
				ComPtr<ID3D11ShaderResourceView> input;
				ComPtr<ID3D11UnorderedAccessView> output;
				a_context->CSGetShader(
					shader.shader.GetAddressOf(), shader.instances.data(), &shader.count);
				a_context->CSGetShaderResources(0, 1, input.GetAddressOf());
				a_context->CSGetUnorderedAccessViews(0, 1, output.GetAddressOf());

				constexpr UINT keepCount{ D3D11_KEEP_UNORDERED_ACCESS_VIEWS };
				a_context->CSSetShader(shader_.Get(), nullptr, 0);
				a_context->CSSetShaderResources(0, 1, premultiplied_.GetAddressOf());
				a_context->CSSetUnorderedAccessViews(0, 1, output_.GetAddressOf(), &keepCount);
				a_context->Dispatch((width + 7) / 8, (height + 7) / 8, 1);

				a_context->CSSetUnorderedAccessViews(0, 1, output.GetAddressOf(), &keepCount);
				a_context->CSSetShaderResources(0, 1, input.GetAddressOf());
				a_context->CSSetShader(shader.shader.Get(), shader.instances.data(), shader.count);
			}

			ComPtr<ID3D11RenderTargetView> target_;
			ComPtr<ID3D11ShaderResourceView> premultiplied_;
			ComPtr<ID3D11UnorderedAccessView> output_;
			ComPtr<ID3D11ShaderResourceView> straight_;
			ComPtr<ID3D11DepthStencilView> depth_;
			ComPtr<ID3D11ComputeShader> shader_;
			void* wrapped_{};
		};

		[[nodiscard]] double Number(const GFx::Value& a_object, const char* a_name)
		{
			GFx::Value value;
			if (!a_object.IsObject() || !a_object.GetMember(a_name, &value))
				return 0.0;
			return value.IsNumber() ? value.GetNumber() :
				value.IsInt()       ? value.GetInt() :
				value.IsUInt()      ? value.GetUInt() :
									  0.0;
		}

		// The game's image creator makes no bitmaps outside menus. This copy always does.
		class BitmapCreator
		{
		public:
			explicit BitmapCreator(const GFx::State& a_game) :
				type_(a_game.GetStateType()),
				game_(reinterpret_cast<const BitmapCreator*>(&a_game))
			{
				static_assert(offsetof(BitmapCreator, type_) == 0x10);
				static_assert(offsetof(BitmapCreator, textures_) == 0x18);
				static const REL::Relocation<uintptr_t> createImage{
					REL::VariantID{ 1134157, 2295679, 4495056 }
				};
				textures_ = game_->textures_;
				std::copy_n(game_->functions_, slots_.size(), slots_.begin());
				slots_[1] = reinterpret_cast<void*>(&LoadProtocolImage);
				slots_[4] = reinterpret_cast<void*>(createImage.address());
				functions_ = slots_.data();
			}

			BitmapCreator(const BitmapCreator&) = delete;
			BitmapCreator& operator=(const BitmapCreator&) = delete;

			[[nodiscard]] GFx::State* State() noexcept { return reinterpret_cast<GFx::State*>(this); }

		private:
			// Named images live in a table only the game's creator has.
			static void* LoadProtocolImage(const BitmapCreator* a_this, const void* a_info, const void* a_url)
			{
				using Function = void* (*)(const BitmapCreator*, const void*, const void*);
				const auto* game = a_this->game_;
				return reinterpret_cast<Function>(game->functions_[1])(game, a_info, a_url);
			}

			// Mirrors Scaleform's ImageCreator, which is the same on every runtime.
			void* const* functions_{};
			int32_t references_{ 1 };
			alignas(8) GFx::State::StateType type_;
			void* textures_{};

			const BitmapCreator* game_;
			std::array<void*, 6> slots_{};
		};

		// Clips keep the creator they were opened with, so the game gets its own back.
		class BitmapLoading
		{
		public:
			explicit BitmapLoading(GFx::Loader& a_loader) :
				lock_(mutex_),
				loader_(a_loader),
				game_(a_loader.GetStateAddRef(kType))
			{
				if (!game_)
					throw std::runtime_error("The game's image loader is unavailable");
				// Loaded libraries hold on to it, so it is never freed.
				static BitmapCreator creator{ *game_ };
				loader_.SetState(kType, creator.State());
			}

			~BitmapLoading()
			{
				loader_.SetState(kType, game_);
				game_->Release();
			}

			BitmapLoading(const BitmapLoading&) = delete;
			BitmapLoading& operator=(const BitmapLoading&) = delete;

		private:
			// CommonLib numbers the image creator 11, but the game uses 14.
			static constexpr auto kType{ static_cast<GFx::State::StateType>(14) };
			static inline std::mutex mutex_;

			std::scoped_lock<std::mutex> lock_;
			GFx::Loader& loader_;
			GFx::State* game_;
		};

		// The movie runs in UI tasks, which gameplay spreads over several threads.
		class Player
		{
		public:
			Player(std::string a_library, std::string a_symbol) :
				library_(std::move(a_library)),
				symbol_(std::move(a_symbol))
			{}

			void Advance() noexcept
			{
				const std::scoped_lock lock{ mutex };
				queued = false;
				if (!error.empty())
					return;
				try
				{
					if (!movie)
						Open();
					const auto now = Clock::now();
					const auto elapsed = std::chrono::duration<float>(now - last_).count();
					last_ = now;
					movie->Advance((std::min)(elapsed, 0.1f));
					// Artwork can appear or grow after the first frame.
					if (GrowBounds() || scale != placedScale_)
						Place();
				}
				catch (const std::exception& failure)
				{
					error = failure.what();
				}
				catch (...)
				{
					error = "The game could not play this clip";
				}
			}

			void Close() noexcept
			{
				const std::scoped_lock lock{ mutex };
				clip_ = GFx::Value{};
				root_ = GFx::Value{};
				movie.reset();
			}

			[[nodiscard]] MovieClip::Size Artwork() const noexcept
			{
				return { right_ - left_, bottom_ - top_ };
			}

			std::mutex mutex;
			bool queued{};
			float scale{ 1.0f };
			std::string error;
			Scaleform::Ptr<GFx::Movie> movie;
			// Pixels the captured frame covers.
			uint32_t width{};
			uint32_t height{};

		private:
			void Open()
			{
				auto* manager = RE::BSScaleformManager::GetSingleton();
				if (!manager || !manager->loader)
					throw std::runtime_error("The game's Scaleform loader is unavailable");
				const BitmapLoading bitmaps{ *manager->loader };
				const REX::TEnumSet constants{
					GFx::Loader::LoadConstants::kKeepBindData,
					GFx::Loader::LoadConstants::kWaitFrame1
				};
				const Scaleform::Ptr definition{
					manager->loader->CreateMovie(library_.c_str(), constants.get())
				};
				if (!definition)
					throw std::runtime_error("The game could not open this library");
				definition->Release();
				Scaleform::Ptr<GFx::Movie> opened;
				opened.reset(definition->CreateInstance(true));
				if (!opened)
					throw std::runtime_error("The game could not start this library");
				opened->Release();
				opened->SetViewScaleMode(GFx::Movie::ScaleModeType::kNoScale);
				opened->SetViewAlignment(GFx::Movie::AlignType::kTopLeft);
				opened->SetBackgroundAlpha(0.0f);

				// Leave the named clip alone on the stage.
				if (!opened->GetVariable(&root_, "root") || !root_.IsObject())
					throw std::runtime_error("This library has no stage");
				for (auto left = static_cast<int>(Number(root_, "numChildren")); left > 0; --left)
					root_.Invoke("removeChildAt", std::array{ GFx::Value{ 0 } });
				opened->CreateObject(&clip_, symbol_.c_str());
				GFx::Value added;
				if (!clip_.IsObject() ||
					!root_.Invoke("addChild", &added, std::array{ clip_ }) || !added.IsObject())
					throw std::runtime_error("This library has no such clip");
				movie = std::move(opened);
				last_ = Clock::now();
			}

			[[nodiscard]] bool GrowBounds()
			{
				GFx::Value bounds;
				if (!clip_.Invoke("getBounds", &bounds, std::array{ clip_ }))
					return false;
				const auto artWidth = static_cast<float>(Number(bounds, "width"));
				const auto artHeight = static_cast<float>(Number(bounds, "height"));
				if (!(artWidth > 0.0f && artHeight > 0.0f))
					return false;
				const auto x = static_cast<float>(Number(bounds, "x"));
				const auto y = static_cast<float>(Number(bounds, "y"));
				const auto empty = right_ <= left_;
				const auto left = empty ? x : (std::min)(left_, x);
				const auto top = empty ? y : (std::min)(top_, y);
				const auto right = empty ? x + artWidth : (std::max)(right_, x + artWidth);
				const auto bottom = empty ? y + artHeight : (std::max)(bottom_, y + artHeight);
				const auto grew = empty || left != left_ || top != top_ ||
					right != right_ || bottom != bottom_;
				left_ = left;
				top_ = top;
				right_ = right;
				bottom_ = bottom;
				return grew;
			}

			void Place()
			{
				placedScale_ = scale;
				const auto size = Artwork();
				if (!(size.width > 0.0f && size.height > 0.0f))
					return;
				const auto fitted = (std::min)({ scale,
					kMaximumPixels / size.width, kMaximumPixels / size.height });
				const auto pixels = [&](float a_length) {
					return (std::max)(static_cast<uint32_t>(std::lround(a_length * fitted)), 1u);
				};
				width = pixels(size.width);
				height = pixels(size.height);
				clip_.SetMember("scaleX", GFx::Value{ static_cast<double>(fitted) });
				clip_.SetMember("scaleY", GFx::Value{ static_cast<double>(fitted) });
				clip_.SetMember("x", GFx::Value{ static_cast<double>(-left_ * fitted) });
				clip_.SetMember("y", GFx::Value{ static_cast<double>(-top_ * fitted) });

				GFx::Viewport viewport{};
				viewport.bufferWidth = viewport.width = static_cast<int32_t>(width);
				viewport.bufferHeight = viewport.height = static_cast<int32_t>(height);
				viewport.scale = 1.0f;
				viewport.aspectRatio = 1.0f;
				movie->SetViewport(viewport);
				movie->Advance(0.0f);
			}

			std::string library_;
			std::string symbol_;
			// Declared after the movie so they release first.
			GFx::Value root_;
			GFx::Value clip_;
			Clock::time_point last_;
			float placedScale_{};
			float left_{};
			float top_{};
			float right_{};
			float bottom_{};
		};

		class GameMovieClip final : public MovieClip
		{
		public:
			GameMovieClip(std::string a_library, std::string a_symbol) :
				player_(std::make_shared<Player>(std::move(a_library), std::move(a_symbol)))
			{}

			~GameMovieClip() override
			{
				canvas_.reset();
				if (const auto* tasks = F4SE::GetTaskInterface())
					tasks->AddUITask([player = player_] { player->Close(); });
			}

			Size Update() override
			{
				const std::scoped_lock lock{ player_->mutex };
				if (!player_->error.empty())
					throw std::runtime_error(player_->error);
				if (!player_->queued)
				{
					const auto* tasks = F4SE::GetTaskInterface();
					if (!tasks)
						throw std::runtime_error("The F4SE task interface is unavailable");
					tasks->AddUITask([player = player_] { player->Advance(); });
					player_->queued = true;
				}
				return player_->Artwork();
			}

			Picture Render(float a_scale) override
			{
				const std::scoped_lock lock{ player_->mutex };
				player_->scale = a_scale;
				if (!player_->movie || !player_->width)
					return {};
				auto* data = RE::BSGraphics::GetRendererData();
				auto* manager = RE::BSScaleformManager::GetSingleton();
				auto* renderer = manager ? manager->renderer : nullptr;
				if (!data || !renderer || !renderer->renderConfig)
					return {};
				if (!canvas_ || canvas_->width != player_->width || canvas_->height != player_->height)
				{
					canvas_.reset();
					canvas_ = std::make_unique<Canvas>(reinterpret_cast<ID3D11Device*>(data->device),
						RenderHal::From(*renderer), player_->width, player_->height);
				}
				if (!canvas_->Draw(reinterpret_cast<ID3D11DeviceContext*>(data->context),
						renderer, *player_->movie))
					return {};
				return { canvas_->View(), canvas_->width, canvas_->height };
			}

		private:
			std::shared_ptr<Player> player_;
			std::unique_ptr<Canvas> canvas_;
		};
	}

	std::unique_ptr<MovieClip> OpenGameMovieClip(
		const std::filesystem::path& a_library, std::string_view a_symbol)
	{
		// The game's loader resolves paths against Data.
		const auto relative = a_library.lexically_relative(std::filesystem::current_path() / "Data");
		if (relative.empty() || *relative.begin() == "..")
			throw std::runtime_error("This library is outside the game's Data folder");
		const auto path = Support::PathToUtf8(relative);
		if (!path)
			throw std::runtime_error("Invalid library path");
		return std::make_unique<GameMovieClip>(*path, std::string{ a_symbol });
	}
}
