#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/presentation/FontCatalog.h>
#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/settings/Presets.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <DearModdingUI/presentation/TypographyHealth.h>
#include <DearModdingUI/localization/Localization.h>
#include <Platform/fonts/SystemFonts.h>
#include <Support/HealthLog.h>
#include <Support/Revision.h>
#include <Support/Runtime.h>
#include <Support/Utf8.h>

#include <REX/REX.h>

#include <imgui/backends/imgui_impl_dx11.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace DearModdingUI::Theme
{
	using namespace std::literals;

	namespace
	{
		inline constexpr std::string_view kFontRoot{
			"Data\\F4SE\\Plugins\\DearModdingUI\\Fonts"
		};
		inline constexpr std::string_view kIconFontFile{
			"Phosphor\\Phosphor-Fill.ttf"
		};
		inline constexpr ImWchar kIconGlyphRanges[]{
			static_cast<ImWchar>(PhosphorGlyph::kFirstPrivateUse),
			static_cast<ImWchar>(PhosphorGlyph::kLastPrivateUse),
			static_cast<ImWchar>(BrandGlyph::kNexusMods),
			static_cast<ImWchar>(BrandGlyph::kNexusMods),
			0
		};
		constexpr unsigned char kBrandIconFont[]{
#include <BrandIcons.ttf.h>
		};
		inline constexpr size_t kRoleCount{ static_cast<size_t>(FontRole::kCount) };
		// Faces load once; roles size dynamically through PushFont.
		inline constexpr float kReferenceFontSize{ kBaselineFontSize };

		constexpr Support::Phrase kTypographyRebuilding{
			"$DMUI_Typography_Rebuilding",
			"Rebuilding the font atlas for the requested family."
		};

		SubsystemHealth s_typographyHealth{
			"dmui.typography",
			{ "$DMUI_Health_SubsystemTypography", "Typography" },
			HostHealthLog(),
			HostSubsystemHealthRegistry()
		};

		struct RoleFont
		{
			ImFont* font{ nullptr };
			float size{ 0.0f };
		};

		struct FontStyles
		{
			ImFont* regular{};
			ImFont* bold{};
			ImFont* italic{};
			ImFont* boldItalic{};
		};

		std::array<RoleFont, kRoleCount> g_roles;
		std::vector<FontStyles> g_fontStyles;
		uint32_t g_roleBackBufferHeight{ 0 };
		float g_roleUserScale{ 0.0f };
		std::vector<FontCatalog::FontFamily> g_fontFamilies;
		std::vector<std::string> g_fontFamilyNames;
		std::string g_fontRequestFamily;
		const Look* g_fontRequestLook{};
		std::string g_effectiveBodyFontFamily;

		struct AppliedStyle
		{
			uint64_t settingsRevision{};
			float bodySize{};
			// Mid-frame pops restore stale values, so the next frame edge reapplies.
			bool atFrameEdge{};
		};
		std::optional<AppliedStyle> g_appliedStyle;

		[[nodiscard]] RoleFont& Role(FontRole a_role) noexcept
		{
			return g_roles[static_cast<size_t>(a_role)];
		}

		[[nodiscard]] std::filesystem::path AssetPath(std::string_view a_relative)
		{
			auto path = std::filesystem::path{ Support::GetRuntimeDirectory() };
			path /= kFontRoot;
			path /= Support::PathFromUtf8(a_relative);
			return path;
		}

		[[nodiscard]] ImFontConfig ReferenceConfig() noexcept
		{
			ImFontConfig config{};
			config.SizePixels = kReferenceFontSize;
			return config;
		}

		[[nodiscard]] ImFont* AddFont(
			ImFontAtlas& a_atlas,
			std::string_view a_relative) noexcept
		{
			if (a_relative.empty())
			{
				const auto config = ReferenceConfig();
				return a_atlas.AddFontDefaultVector(&config);
			}
			const auto path = AssetPath(a_relative);
			std::error_code error;
			if (!std::filesystem::exists(path, error))
				return nullptr;

			static const ImWchar ranges[] =
			{
			    0x0020, 0xFFFD, // ALL
			    0,
			};

			auto config = ReferenceConfig();
			config.OversampleH = 3;
			config.OversampleV = 2;
			config.PixelSnapH = true;
			config.RasterizerMultiply = 1.1f;
			// JetBrains Mono has its own symbols where the merged icons belong.
			config.GlyphExcludeRanges = kIconGlyphRanges;
			const auto file = Support::PathToUtf8(path);
			return file ?
				a_atlas.AddFontFromFileTTF(file->c_str(), 0.0f, &config, ranges) :
				nullptr;
		}

		[[nodiscard]] bool MergeIconFont(
			ImFontAtlas& a_atlas,
			ImFont* a_destination) noexcept
		{
			const auto path = AssetPath(kIconFontFile);
			std::error_code error;
			if (!std::filesystem::exists(path, error))
				return false;

			const auto size = a_destination->LegacySize;
			ImFontConfig config{};
			config.MergeMode = true;
			config.PixelSnapH = true;
			config.GlyphOffset.y = size * kIconDefaults.baselineOffsetRatio;
			config.GlyphMinAdvanceX = size;
			config.GlyphMaxAdvanceX = size;
			config.DstFont = a_destination;
			const auto file = Support::PathToUtf8(path);
			if (!file ||
				!a_atlas.AddFontFromFileTTF(
					file->c_str(),
					size,
					&config,
					kIconGlyphRanges))
				return false;
			config.FontDataOwnedByAtlas = false;
			return a_atlas.AddFontFromMemoryTTF(
				const_cast<unsigned char*>(kBrandIconFont),
				static_cast<int>(sizeof(kBrandIconFont)),
				size,
				&config,
				kIconGlyphRanges) != nullptr;
		}

		[[nodiscard]] bool MergeSystemFont(
			ImFontAtlas& a_atlas,
			ImFont* a_destination,
			const SystemFontFace& a_face) noexcept
		{
			ImFontConfig config{};
			config.MergeMode = true;
			config.DstFont = a_destination;
			// The face is a shared process-lifetime mapping, never freed by the atlas.
			config.FontDataOwnedByAtlas = false;
			return a_atlas.AddFontFromMemoryTTF(
				const_cast<std::byte*>(a_face.data.data()),
				static_cast<int>(a_face.data.size()),
				a_destination->LegacySize,
				&config) != nullptr;
		}

		// Icons merge first so the Phosphor private-use range wins over system faces.
		void MergeFallbacks(
			ImFontAtlas& a_atlas,
			TypographyLoadOutcome& a_outcome)
		{
			std::vector<ImFont*> fonts;
			const auto add = [&](ImFont* a_font) {
				if (a_font && !std::ranges::contains(fonts, a_font))
					fonts.push_back(a_font);
			};
			for (const auto& role : g_roles)
				add(role.font);
			for (const auto& styles : g_fontStyles)
			{
				add(styles.bold);
				add(styles.italic);
				add(styles.boldItalic);
			}
			a_outcome.iconsLoaded = !fonts.empty() &&
				std::ranges::all_of(fonts, [&](ImFont* a_font) {
					return MergeIconFont(a_atlas, a_font);
				});
			for (const auto& face : SystemFallbackFonts(Localization::Language()))
			{
				const auto merged = std::ranges::all_of(fonts, [&](ImFont* a_font) {
					return MergeSystemFont(a_atlas, a_font, face);
				});
				if (merged)
					++a_outcome.systemFallbacksLoaded;
			}
		}

		void RefreshFontFamilies()
		{
			g_fontFamilies = FontCatalog::Enumerate(AssetPath({}));
			g_fontFamilyNames.clear();
			g_fontFamilyNames.reserve(g_fontFamilies.size());
			for (const auto& family : g_fontFamilies)
				g_fontFamilyNames.push_back(family.name);
		}

		[[nodiscard]] const FontCatalog::FontFamily* ResolveFamily(
			std::string_view a_requested) noexcept
		{
			return FontCatalog::Resolve(
				a_requested,
				g_fontFamilies,
				kDefaultBodyFontFamily);
		}

		void ResolveRoleSizes(uint32_t a_backBufferHeight, float a_userScale) noexcept
		{
			for (size_t index = 0; index < kRoleCount; ++index)
			{
				g_roles[index].size = ResolveRoleFontSize(
					static_cast<FontRole>(index),
					a_backBufferHeight,
					a_userScale);
			}
			g_roleBackBufferHeight = a_backBufferHeight;
			g_roleUserScale = a_userScale;
		}

		[[nodiscard]] TypographyLoadOutcome LoadFonts(
			ImGuiIO& a_io,
			std::string_view a_requestedFamily,
			const FontCatalog::FontFamily* a_family,
			bool a_requestedFamilyFound,
			const Look& a_look)
		{
			TypographyLoadOutcome outcome;
			outcome.requestedFamily = a_requestedFamily;
			outcome.requestedFamilyFound = a_requestedFamilyFound;
			for (auto& role : g_roles)
				role.font = nullptr;
			g_fontStyles.clear();
			auto& atlas = *a_io.Fonts;
			using LoadedFile = std::pair<std::string, ImFont*>;
			std::vector<LoadedFile> loaded;

			auto loadFile = [&](std::string_view a_file) {
				std::string file{ a_file };
				std::ranges::replace(file, '\\', '/');
				const auto cached = std::ranges::find(loaded, file, &LoadedFile::first);
				if (cached != loaded.end())
					return cached->second;
				auto* font = AddFont(atlas, file);
				loaded.emplace_back(std::move(file), font);
				return font;
			};

			const auto& defaultBody =
				kFontRoleDefaults[static_cast<size_t>(FontRole::kBody)];
			const auto requestedFile = a_family ?
				std::string_view{ a_family->regularFile } :
				defaultBody.file;
			auto& body = Role(FontRole::kBody);
			body.font = loadFile(requestedFile);
			outcome.requestedBodyLoaded =
				a_requestedFamilyFound && body.font != nullptr;
			g_effectiveBodyFontFamily = a_family ?
				a_family->name :
				std::string{ kDefaultBodyFontFamily };
			if (!body.font && requestedFile != defaultBody.file)
			{
				body.font = loadFile(defaultBody.file);
				g_effectiveBodyFontFamily = kDefaultBodyFontFamily;
			}
			for (size_t index = 0; index < kRoleCount; ++index)
			{
				auto& role = g_roles[index];
				if (&role != &body)
					role.font = a_look.fonts[index].empty() ? nullptr :
						loadFile(a_look.fonts[index]);
				if (!role.font)
					role.font = loadFile(kFontRoleDefaults[index].file);
				outcome.rolesLoaded[index] = role.font != nullptr;
			}
			if (!body.font)
			{
				const auto config = ReferenceConfig();
				body.font = atlas.AddFontDefault(&config);
				g_effectiveBodyFontFamily = "Built-in fallback";
				outcome.emergencyFontUsed = body.font != nullptr;
			}
			// A missing monospace face keeps a fixed pitch through the built-in font.
			auto& monospace = Role(FontRole::kMonospace);
			if (!monospace.font)
				monospace.font = loadFile({});
			for (auto& role : g_roles)
			{
				if (!role.font)
					role.font = body.font;
			}
			const auto loadStyle = [&](std::string_view a_file, bool a_bold, bool a_italic) {
				ImFont* font{};
				for (const auto& file : FontCatalog::StyledFiles(a_file, a_bold, a_italic))
				{
					if (!font)
						font = loadFile(file);
				}
				return font;
			};
			for (const auto& [file, font] : std::vector{ loaded })
			{
				if (font && !file.empty())
					g_fontStyles.push_back({
						font,
						loadStyle(file, true, false),
						loadStyle(file, false, true),
						loadStyle(file, true, true)
					});
			}
			a_io.FontDefault = body.font;
			MergeFallbacks(atlas, outcome);
			outcome.effectiveFamily = g_effectiveBodyFontFamily;
			outcome.usableAtlas = body.font != nullptr;
			return outcome;
		}

		[[nodiscard]] bool LoadEmergencyFont(ImGuiIO& a_io) noexcept
		{
			a_io.Fonts->Clear();
			g_fontStyles.clear();
			const auto config = ReferenceConfig();
			auto* font = a_io.Fonts->AddFontDefault(&config);
			for (auto& role : g_roles)
				role.font = font;
			g_effectiveBodyFontFamily = "Built-in fallback";
			a_io.FontDefault = font;
			return font != nullptr;
		}

		[[nodiscard]] TypographyLoadOutcome RebuildFonts(
			ImGuiIO& a_io,
			std::string_view a_requestedFamily,
			const Look& a_look) noexcept
		{
			const auto* requestedFamily = FontCatalog::Find(
				a_requestedFamily,
				g_fontFamilies);
			TypographyLoadOutcome loaded;
			a_io.Fonts->Clear();
			try
			{
				loaded = LoadFonts(
					a_io,
					a_requestedFamily,
					ResolveFamily(a_requestedFamily),
					requestedFamily != nullptr,
					a_look);
			}
			catch (...)
			{
				loaded = {};
			}
			if (!loaded.usableAtlas)
			{
				loaded.requestedFamily = a_requestedFamily;
				loaded.requestedFamilyFound = requestedFamily != nullptr;
				loaded.emergencyFontUsed = LoadEmergencyFont(a_io);
				loaded.usableAtlas = loaded.emergencyFontUsed;
				loaded.effectiveFamily = g_effectiveBodyFontFamily;
			}
			return loaded;
		}

		void PublishTypographyOutcome(
			const TypographyLoadOutcome& a_outcome) noexcept
		{
			try
			{
				const auto observation =
					ClassifyTypographyHealth(a_outcome);
				(void)s_typographyHealth.Observe(
					observation.state,
					observation.reason);
			}
			catch (const std::exception& error)
			{
				REX::WARN(
					"DearModdingUI: typography health could not be published: {}"sv,
					error.what());
			}
			catch (...)
			{
				REX::WARN(
					"DearModdingUI: typography health could not be published"sv);
			}
		}
	}

	namespace
	{
		struct InvertedColors
		{
			ImVec4 accent;
			std::array<ImVec4, ImGuiCol_COUNT> restore;
		};

		thread_local std::optional<InvertedColors> s_inverted;
	}

	void PushInverted() noexcept
	{
		if (s_inverted)
			return;
		const auto accent = colors::Accent();
		const auto ink = TextOn(accent);
		auto& colors = ImGui::GetStyle().Colors;
		s_inverted.emplace(InvertedColors{ ink, std::to_array(colors) });
		std::ranges::copy(
			MakeEffectivePalette(ActiveLook(), ink, colors[ImGuiCol_WindowBg].w), colors);
		colors[ImGuiCol_Text] = colors[ImGuiCol_TextDisabled] = ink;
		for (const auto frame : { ImGuiCol_FrameBg, ImGuiCol_CheckboxSelectedBg })
			colors[frame] = {};
		colors[ImGuiCol_FrameBgHovered] = colors[ImGuiCol_FrameBgActive] = WithOpacity(ink, 0.15f);
		// A tooltip opened from the row keeps text and fill apart.
		colors[ImGuiCol_PopupBg] = accent;
	}

	void PopInverted() noexcept
	{
		if (!s_inverted)
			return;
		std::ranges::copy(s_inverted->restore, ImGui::GetStyle().Colors);
		s_inverted.reset();
	}

	namespace colors
	{
		ImVec4 Accent() noexcept
		{
			return s_inverted ? s_inverted->accent : HostAccentToImVec4(
				HostSettings::EffectivePreview().accentColor);
		}

		ImVec4 AccentMuted() noexcept
		{
			auto accent = Accent();
			accent.w = kMutedAccentOpacity;
			return accent;
		}
	}

	void ApplyStyle() noexcept
	{
		const auto settingsRevision = HostSettings::Revision();
		const auto bodySize = FontSize(FontRole::kBody);
		const auto* context = ImGui::GetCurrentContext();
		const auto withinFrame = context && context->WithinFrameScope;
		if (g_appliedStyle &&
			g_appliedStyle->settingsRevision == settingsRevision &&
			g_appliedStyle->bodySize == bodySize &&
			(withinFrame || g_appliedStyle->atFrameEdge))
			return;
		g_appliedStyle = { settingsRevision, bodySize, !withinFrame };

		const auto settings = HostSettings::EffectivePreview();
		const auto& look = *settings.look;
		SetActiveLook(look);
		const auto baseStyle = MakeBaseStyle(look.style);
		auto style = baseStyle;
		const auto scaleFactor = ResolveStyleScale(bodySize);
		style.ScaleAllSizes(scaleFactor);
		const LayoutStyle layoutDefaults;
		Layout() = { ImTrunc(bodySize),
			{ ImTrunc(layoutDefaults.panelPadding.x * scaleFactor),
				ImTrunc(layoutDefaults.panelPadding.y * scaleFactor) } };

		const auto scaleBorder = [scaleFactor](float a_value) {
			if (a_value <= 0.0f)
				return 0.0f;
			return ImMax(1.0f, ImTrunc(a_value * scaleFactor));
		};
		style.WindowBorderSize = scaleBorder(look.style.windowBorderSize);
		style.ChildBorderSize = scaleBorder(look.style.childBorderSize);
		style.PopupBorderSize = scaleBorder(baseStyle.PopupBorderSize);
		style.FrameBorderSize = scaleBorder(look.style.frameBorderSize);
		style.TabBorderSize = scaleBorder(baseStyle.TabBorderSize);
		style.TabBarBorderSize = scaleBorder(baseStyle.TabBarBorderSize);
		style.SeparatorTextBorderSize =
			scaleBorder(baseStyle.SeparatorTextBorderSize);
		style.DockingSeparatorSize = scaleBorder(baseStyle.DockingSeparatorSize);
		style.MouseCursorScale = ImMax(1.0f, baseStyle.MouseCursorScale);
		style.HoverDelayNormal = kTooltipHoverDelay;
		style.FontScaleMain = std::exp2(kDefaultGlobalScale);
		// Mid-frame the live value tracks the pushed font; rebase at frame edges.
		style.FontSizeBase = withinFrame ?
			ImGui::GetStyle().FontSizeBase :
			bodySize;

		Motion::SetReduced(settings.reduceAnimations);
		FieldFeedback::SetPlacement(settings.feedbackPlacement);
		SetStatusColors({
			ToPackedColor(settings.infoColor),
			ToPackedColor(settings.warningColor),
			ToPackedColor(settings.errorColor)
		});
		const auto palette = MakeEffectivePalette(
			look,
			HostAccentToImVec4(settings.accentColor),
			settings.windowBackgroundOpacity);
		for (size_t index = 0; index < palette.size(); ++index)
			style.Colors[index] = palette[index];
		ImGui::GetStyle() = style;
	}

	void Initialize([[maybe_unused]] void* a_window) noexcept
	{
		auto& io = ImGui::GetIO();
		io.ConfigDockingWithShift = true;
		io.ConfigInputTrickleEventQueue = false;
		RefreshFontFamilies();
		const auto settings = HostSettings::Current();
		ResolveRoleSizes(static_cast<uint32_t>(kDefaultScreenHeight), settings.uiScale);
		g_fontRequestLook = &HostSettings::PresetLook(settings.preset);
		const auto loaded = RebuildFonts(io, settings.bodyFontFamily, *g_fontRequestLook);
		g_fontRequestFamily = settings.bodyFontFamily;
		g_appliedStyle.reset();
		ApplyStyle();
		PublishTypographyOutcome(loaded);
	}

	bool PrepareFrame(uint32_t a_backBufferHeight) noexcept
	{
		const auto& settings = HostSettings::Current();
		const auto& look = HostSettings::PresetLook(settings.preset);
		const auto familyChanged = settings.bodyFontFamily != g_fontRequestFamily ||
			look.fonts != g_fontRequestLook->fonts;
		const auto sizeChanged = a_backBufferHeight != g_roleBackBufferHeight ||
			settings.uiScale != g_roleUserScale;
		if (!familyChanged && !sizeChanged)
		{
			ApplyStyle();
			return true;
		}

		auto* context = ImGui::GetCurrentContext();
		if (!context || context->WithinFrameScope)
			return false;

		if (familyChanged)
		{
			(void)s_typographyHealth.Observe(
				HealthState::kProgressing,
				Support::Message{ kTypographyRebuilding });
			const auto loaded = RebuildFonts(ImGui::GetIO(), settings.bodyFontFamily, look);
			PublishTypographyOutcome(loaded);
			if (!loaded.usableAtlas)
				return false;
			g_fontRequestFamily = settings.bodyFontFamily;
			g_fontRequestLook = &look;
		}
		if (sizeChanged)
		{
			ResolveRoleSizes(a_backBufferHeight, settings.uiScale);
			REX::INFO("DearModdingUI: typography resolved to {:.0f}px at {}p"sv,
				FontSize(FontRole::kBody), a_backBufferHeight);
		}
		ApplyStyle();
		return true;
	}

	bool FontsReady() noexcept
	{
		return Role(FontRole::kBody).font != nullptr;
	}

	float FontSize(FontRole a_role) noexcept
	{
		const auto size = Role(a_role).size;
		return size > 0.0f ? size : kBaselineFontSize;
	}

	StyledFace FindStyledFace(ImFont* a_font, bool a_bold, bool a_italic) noexcept
	{
		const auto styles = std::ranges::find(g_fontStyles, a_font, &FontStyles::regular);
		if (styles == g_fontStyles.end())
			return { a_font, a_bold, a_italic };
		if (a_bold && a_italic && styles->boldItalic)
			return { styles->boldItalic, false, false };
		if (a_bold && styles->bold)
			return { styles->bold, false, a_italic };
		if (a_italic && styles->italic)
			return { styles->italic, a_bold, false };
		return { a_font, a_bold, a_italic };
	}

	bool PushFont(FontRole a_role, float a_scale) noexcept
	{
		const auto& role = Role(a_role);
		if (!role.font)
			return false;
		ImGui::PushFont(role.font, FontSize(a_role) * a_scale);
		return true;
	}

	void PopFont() noexcept
	{
		ImGui::PopFont();
	}

	float Scale() noexcept
	{
		return FontSize(FontRole::kBody) / kBaselineFontSize;
	}

	float SearchScale() noexcept
	{
		return FontSize(FontRole::kBody) / kSearchBaselineFontSize;
	}

	ImVec4 IconTint() noexcept
	{
		if (s_inverted)
			return s_inverted->accent;
		const auto settings = HostSettings::EffectivePreview();
		return ResolveIconTint(
			settings.iconColorMode,
			HostAccentToImVec4(settings.accentColor),
			PaletteColor(ImGuiCol_Text));
	}

	const std::vector<std::string>& AvailableBodyFontFamilies() noexcept
	{
		return g_fontFamilyNames;
	}

	std::string_view ResolveBodyFontFamily(
		std::string_view a_requested) noexcept
	{
		if (const auto* family = ResolveFamily(a_requested))
			return family->name;
		return kDefaultBodyFontFamily;
	}

	std::string_view EffectiveBodyFontFamily() noexcept
	{
		return g_effectiveBodyFontFamily;
	}

	FontGuard::FontGuard(FontRole a_role, float a_scale) noexcept
	{
		m_pushed = PushFont(a_role, a_scale);
	}

	FontGuard::~FontGuard() noexcept
	{
		if (m_pushed)
			PopFont();
	}
}
