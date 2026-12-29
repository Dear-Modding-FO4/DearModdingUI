#pragma once

#include <DearModdingUI/presentation/FontMetrics.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace DearModdingUI::Theme
{
	inline constexpr ImVec4 kDefaultAccent{
		66.0f / 255.0f,
		250.0f / 255.0f,
		96.0f / 255.0f,
		1.0f
	};

	enum class IconColorMode : uint32_t
	{
		kColored,
		kMonochrome
	};

	struct IconDefaults
	{
		IconColorMode colorMode{ IconColorMode::kColored };
		float baselineOffsetRatio{ 4.0f / 21.0f };
	};

	inline constexpr float kHeaderBaseTextScale{ 1.7f };
	inline constexpr float kHeaderFallbackTextScale{ 1.5f };
	inline constexpr float kSeparatorThickness{ 1.0f };
	// The rules that close off the header and the footer.
	inline constexpr float kChromeSeparatorThickness{ 2.0f };
	// How strongly a slider shows the grab color from its start to the grab.
	inline constexpr float kSliderFillOpacity{ 0.33f };
	inline constexpr float kFeatureTitleScale{ 1.5f };
	inline constexpr float kVersionTextOpacity{ 0.6f };
	inline constexpr float kSearchIconSize{ 20.0f };
	inline constexpr float kSearchIconAlpha{ 0.5f };
	inline constexpr float kIconRestOpacity{ 0.85f };
	inline constexpr float kSearchIconStrokeRatio{ 0.11f };
	inline constexpr float kSearchIconHandleStrokeRatio{ 0.105f };

	struct StyleDefaults
	{
		float windowBorderSize{ 0.0f };
		float childBorderSize{ 0.0f };
		float frameBorderSize{ 0.0f };
		float popupBorderSize{ 1.0f };
		ImVec2 windowPadding{ 10.0f, 10.0f };
		float windowRounding{ 10.0f };
		float childRounding{ 8.0f };
		float popupRounding{ 8.0f };
		float indentSpacing{ 14.0f };
		ImVec2 framePadding{ 8.0f, 5.0f };
		ImVec2 cellPadding{ 8.0f, 4.0f };
		ImVec2 itemSpacing{ 8.0f, 6.0f };
		ImVec2 itemInnerSpacing{ 6.0f, 4.0f };
		float frameRounding{ 6.0f };
		float tabRounding{ 6.0f };
		float scrollbarRounding{ 10.0f };
		float scrollbarSize{ 10.0f };
		float grabRounding{ 6.0f };
		float grabMinSize{ 10.0f };
		ImVec2 separatorTextPadding{ 16.0f, 3.0f };
	};

	struct ScrollbarOpacityDefaults
	{
		float background{ 0.0f };
		float thumb{ 0.35f };
		float thumbHovered{ 0.55f };
		float thumbActive{ 0.8f };
	};

	struct StatusPaletteDefaults
	{
		ImVec4 disable{ 0.58f, 0.58f, 0.58f, 1.0f };
		ImVec4 error{ 1.0f, 0.42f, 0.42f, 1.0f };
		ImVec4 warning{ 1.0f, 0.65f, 0.25f, 1.0f };
		ImVec4 success{ 0.36f, 0.75f, 0.47f, 1.0f };
		ImVec4 info{ 0.35f, 0.65f, 1.0f, 1.0f };
	};

	struct FeatureHeadingDefaults
	{
		ImVec4 colorDefault{ 0.84f, 0.84f, 0.84f, 1.0f };
		ImVec4 colorHovered{ 1.0f, 1.0f, 1.0f, 1.0f };
		float minimizedFactor{ 0.7f };
		float countFactor{ 0.6f };
	};

	// The one look of a chosen or hovered row, wherever rows are drawn.
	struct RowHighlightDefaults
	{
		float fillOpacity{ 0.14f };
		float hoverRatio{ 0.7f };
		float pressBoost{ 1.5f };
		float selectedShade{ 0.8f };
		float pressedShade{ 0.85f };
		float barWidth{ 3.0f };
		float barInset{ 0.2f };
	};

	struct SegmentDefaults
	{
		float inset{ 3.0f };
		float fillOpacity{ 0.2f };
		float outlineOpacity{ 0.7f };
	};

	struct TableDefaults
	{
		float highlightInset{ 3.0f };
		float cellInset{ 2.0f };
	};

	struct SurfaceDefaults
	{
		float lift{ 0.04f };
		// Keeps the menu behind a floating part from competing with its text.
		float minimumOpacity{ 0.97f };
		float hairlineOpacity{ 0.08f };
	};

	struct KeycapDefaults
	{
		float fillOpacity{ 0.1f };
		float edgeOpacity{ 0.18f };
	};

	struct PaletteWindowDefaults
	{
		// Shares of the screen, with room for a title and its path on a small one.
		ImVec2 size{ 0.42f, 0.6f };
		ImVec2 minimumFontSizes{ 30.0f, 20.0f };
		float rowPadding{ 4.0f };
	};

	struct ToastDefaults
	{
		ImVec2 padding{ 16.0f, 12.0f };
		float stripeWidth{ 3.0f };
		float borderSize{ 1.15f };
		float borderOpacity{ 0.65f };
		float roundingRatio{ 1.25f };
		float shadowSpread{ 2.0f };
		float shadowOpacity{ 0.3f };
		ImVec2 shadowOffset{ 3.0f, 4.0f };
		float fadeInSeconds{ 0.18f };
		float fadeOutSeconds{ 0.55f };
	};

	struct CursorDefaults
	{
		struct Image
		{
			std::string_view file;
			float hotspotX{ 0.0f };
			float hotspotY{ 0.0f };
		};

		float scale{ 1.0f };
		bool useCustomCursor{ false };
		std::array<Image, ImGuiMouseCursor_COUNT> types{};
	};

	inline constexpr StyleDefaults kStyleDefaults{};
	inline constexpr IconDefaults kIconDefaults{};
	inline constexpr ScrollbarOpacityDefaults kScrollbarOpacityDefaults{};
	inline constexpr StatusPaletteDefaults kStatusPaletteDefaults{};
	inline constexpr FeatureHeadingDefaults kFeatureHeadingDefaults{};
	inline constexpr RowHighlightDefaults kRowHighlightDefaults{};
	inline constexpr SegmentDefaults kSegmentDefaults{};
	inline constexpr TableDefaults kTableDefaults{};
	inline constexpr SurfaceDefaults kSurfaceDefaults{};
	inline constexpr KeycapDefaults kKeycapDefaults{};
	inline constexpr PaletteWindowDefaults kPaletteWindowDefaults{};
	inline constexpr ToastDefaults kToastDefaults{};
	inline constexpr CursorDefaults kCursorDefaults{};
	inline constexpr float kTooltipHoverDelay{ 0.5f };

	static_assert(ImGuiCol_COUNT == 63);
	// Accent entries carry only their opacity; the palette fills in the color.
	inline const std::array<ImVec4, ImGuiCol_COUNT> kFullPalette{
		ImVec4(0.94f, 0.94f, 0.94f, 1.0f),  // Text
		ImVec4(0.5f, 0.5f, 0.5f, 1.0f),  // TextDisabled
		ImVec4(0.08f, 0.08f, 0.08f, 0.74f),  // WindowBg
		ImVec4(0.0f, 0.0f, 0.0f, 0.0f),  // ChildBg
		ImVec4(0.125f, 0.125f, 0.125f, 0.97f),  // PopupBg
		ImVec4(0.6f, 0.6f, 0.6f, 0.28f),  // Border
		ImVec4(0.0f, 0.0f, 0.0f, 0.0f),  // BorderShadow
		ImVec4(0.145f, 0.145f, 0.145f, 0.95f),  // FrameBg
		ImVec4(0.145f, 0.145f, 0.145f, 0.95f),  // FrameBgHovered
		ImVec4(0.145f, 0.145f, 0.145f, 1.0f),  // FrameBgActive
		ImVec4(0.08f, 0.08f, 0.08f, 0.9f),  // TitleBg
		ImVec4(0.135f, 0.135f, 0.135f, 0.95f),  // TitleBgActive
		ImVec4(0.08f, 0.08f, 0.08f, 0.9f),  // TitleBgCollapsed
		ImVec4(0.12f, 0.12f, 0.12f, 0.9f),  // MenuBarBg
		ImVec4(0.0f, 0.0f, 0.0f, 0.0f),  // ScrollbarBg
		ImVec4(0.94f, 0.94f, 0.94f, 0.35f),  // ScrollbarGrab
		ImVec4(0.94f, 0.94f, 0.94f, 0.55f),  // ScrollbarGrabHovered
		ImVec4(0.94f, 0.94f, 0.94f, 0.8f),  // ScrollbarGrabActive
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // CheckMark
		ImVec4(0.145f, 0.145f, 0.145f, 0.95f),  // CheckboxSelectedBg
		ImVec4(0.26f, 0.98f, 0.3752f, 0.85f),  // SliderGrab
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // SliderGrabActive
		ImVec4(0.26f, 0.98f, 0.3752f, 0.28f),  // Button
		ImVec4(0.26f, 0.98f, 0.3752f, 0.38f),  // ButtonHovered
		ImVec4(0.26f, 0.98f, 0.3752f, 0.46f),  // ButtonActive
		ImVec4(0.26f, 0.98f, 0.3752f, 0.26f),  // Header
		ImVec4(0.26f, 0.98f, 0.3752f, 0.38f),  // HeaderHovered
		ImVec4(0.26f, 0.98f, 0.3752f, 0.46f),  // HeaderActive
		ImVec4(0.6f, 0.6f, 0.6f, 0.22f),  // Separator
		ImVec4(0.26f, 0.98f, 0.3752f, 0.7f),  // SeparatorHovered
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // SeparatorActive
		ImVec4(0.6f, 0.6f, 0.6f, 0.45f),  // ResizeGrip
		ImVec4(0.26f, 0.98f, 0.3752f, 0.7f),  // ResizeGripHovered
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // ResizeGripActive
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // InputTextCursor
		ImVec4(0.26f, 0.98f, 0.3752f, 0.38f),  // TabHovered
		ImVec4(0.145f, 0.145f, 0.145f, 0.6f),  // Tab
		ImVec4(0.26f, 0.98f, 0.3752f, 0.28f),  // TabSelected
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // TabSelectedOverline
		ImVec4(0.145f, 0.145f, 0.145f, 0.5f),  // TabDimmed
		ImVec4(0.26f, 0.98f, 0.3752f, 0.22f),  // TabDimmedSelected
		ImVec4(0.26f, 0.98f, 0.3752f, 0.0f),  // TabDimmedSelectedOverline
		ImVec4(0.26f, 0.98f, 0.3752f, 0.5f),  // DockingPreview
		ImVec4(0.0f, 0.0f, 0.0f, 0.0f),  // DockingEmptyBg
		ImVec4(0.94f, 0.94f, 0.94f, 1.0f),  // PlotLines
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // PlotLinesHovered
		ImVec4(0.26f, 0.98f, 0.3752f, 0.85f),  // PlotHistogram
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // PlotHistogramHovered
		ImVec4(0.145f, 0.145f, 0.145f, 0.95f),  // TableHeaderBg
		ImVec4(0.6f, 0.6f, 0.6f, 0.3f),  // TableBorderStrong
		ImVec4(0.6f, 0.6f, 0.6f, 0.14f),  // TableBorderLight
		ImVec4(0.0f, 0.0f, 0.0f, 0.0f),  // TableRowBg
		ImVec4(1.0f, 1.0f, 1.0f, 0.035f),  // TableRowBgAlt
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // TextLink
		ImVec4(0.26f, 0.98f, 0.3752f, 0.35f),  // TextSelectedBg
		ImVec4(0.6f, 0.6f, 0.6f, 0.28f),  // TreeLines
		ImVec4(0.26f, 0.98f, 0.3752f, 0.9f),  // DragDropTarget
		ImVec4(0.0f, 0.0f, 0.0f, 0.0f),  // DragDropTargetBg
		ImVec4(0.26f, 0.98f, 0.3752f, 1.0f),  // UnsavedMarker
		ImVec4(0.26f, 0.98f, 0.3752f, 0.8f),  // NavCursor
		ImVec4(1.0f, 1.0f, 1.0f, 0.7f),  // NavWindowingHighlight
		ImVec4(0.0f, 0.0f, 0.0f, 0.35f),  // NavWindowingDimBg
		ImVec4(0.0f, 0.0f, 0.0f, 0.5f)  // ModalWindowDimBg
	};

	// Mixes the color and keeps its opacity.
	[[nodiscard]] constexpr ImVec4 TowardColor(
		const ImVec4& a_color,
		const ImVec4& a_target,
		float a_share) noexcept
	{
		return {
			a_color.x + (a_target.x - a_color.x) * a_share,
			a_color.y + (a_target.y - a_color.y) * a_share,
			a_color.z + (a_target.z - a_color.z) * a_share,
			a_color.w
		};
	}

	[[nodiscard]] constexpr ImVec4 WithOpacity(ImVec4 a_color, float a_opacity) noexcept
	{
		a_color.w *= a_opacity;
		return a_color;
	}

	[[nodiscard]] inline std::array<ImVec4, ImGuiCol_COUNT>
		MakeEffectivePalette(
			const ImVec4& a_accent = kDefaultAccent,
			float a_windowOpacity = 0.55f) noexcept
	{
		auto palette = kFullPalette;
		const auto accent = ImVec4{
			std::clamp(a_accent.x, 0.0f, 1.0f),
			std::clamp(a_accent.y, 0.0f, 1.0f),
			std::clamp(a_accent.z, 0.0f, 1.0f),
			1.0f
		};
		constexpr ImGuiCol accentColors[]{
			ImGuiCol_CheckMark,
			ImGuiCol_SliderGrab,
			ImGuiCol_SliderGrabActive,
			ImGuiCol_Button,
			ImGuiCol_ButtonHovered,
			ImGuiCol_ButtonActive,
			ImGuiCol_Header,
			ImGuiCol_HeaderHovered,
			ImGuiCol_HeaderActive,
			ImGuiCol_SeparatorHovered,
			ImGuiCol_SeparatorActive,
			ImGuiCol_ResizeGripHovered,
			ImGuiCol_ResizeGripActive,
			ImGuiCol_InputTextCursor,
			ImGuiCol_TabHovered,
			ImGuiCol_TabSelected,
			ImGuiCol_TabSelectedOverline,
			ImGuiCol_TabDimmedSelected,
			ImGuiCol_TabDimmedSelectedOverline,
			ImGuiCol_DockingPreview,
			ImGuiCol_PlotLinesHovered,
			ImGuiCol_PlotHistogram,
			ImGuiCol_PlotHistogramHovered,
			ImGuiCol_TextLink,
			ImGuiCol_TextSelectedBg,
			ImGuiCol_DragDropTarget,
			ImGuiCol_UnsavedMarker,
			ImGuiCol_NavCursor
		};
		for (const auto color : accentColors)
		{
			palette[color].x = accent.x;
			palette[color].y = accent.y;
			palette[color].z = accent.z;
		}
		// Frames warm toward the accent as they are pointed at and held.
		palette[ImGuiCol_FrameBgHovered] =
			TowardColor(palette[ImGuiCol_FrameBgHovered], accent, 0.18f);
		palette[ImGuiCol_FrameBgActive] =
			TowardColor(palette[ImGuiCol_FrameBgActive], accent, 0.32f);
		palette[ImGuiCol_SliderGrabActive] = TowardColor(
			palette[ImGuiCol_SliderGrabActive], { 1.0f, 1.0f, 1.0f, 1.0f }, 0.15f);
		palette[ImGuiCol_WindowBg].w =
			std::isfinite(a_windowOpacity) ?
				std::clamp(a_windowOpacity, 0.0f, 1.0f) :
				0.55f;
		palette[ImGuiCol_ScrollbarBg].w =
			kScrollbarOpacityDefaults.background;
		palette[ImGuiCol_ScrollbarGrab].w =
			kScrollbarOpacityDefaults.thumb;
		palette[ImGuiCol_ScrollbarGrabHovered].w =
			kScrollbarOpacityDefaults.thumbHovered;
		palette[ImGuiCol_ScrollbarGrabActive].w =
			kScrollbarOpacityDefaults.thumbActive;
		return palette;
	}

	[[nodiscard]] constexpr ImVec4 ResolveIconTint(
		IconColorMode a_mode,
		const ImVec4& a_accent,
		const ImVec4& a_text) noexcept
	{
		return a_mode == IconColorMode::kColored ? a_accent : a_text;
	}

	[[nodiscard]] inline ImGuiStyle MakeBaseStyle() noexcept
	{
		ImGuiStyle style{};
		style.WindowBorderSize = kStyleDefaults.windowBorderSize;
		style.ChildBorderSize = kStyleDefaults.childBorderSize;
		style.FrameBorderSize = kStyleDefaults.frameBorderSize;
		style.PopupBorderSize = kStyleDefaults.popupBorderSize;
		style.WindowPadding = kStyleDefaults.windowPadding;
		style.WindowRounding = kStyleDefaults.windowRounding;
		style.ChildRounding = kStyleDefaults.childRounding;
		style.PopupRounding = kStyleDefaults.popupRounding;
		style.IndentSpacing = kStyleDefaults.indentSpacing;
		style.FramePadding = kStyleDefaults.framePadding;
		style.CellPadding = kStyleDefaults.cellPadding;
		style.ItemSpacing = kStyleDefaults.itemSpacing;
		style.ItemInnerSpacing = kStyleDefaults.itemInnerSpacing;
		style.FrameRounding = kStyleDefaults.frameRounding;
		style.TabRounding = kStyleDefaults.tabRounding;
		style.ScrollbarRounding = kStyleDefaults.scrollbarRounding;
		style.ScrollbarSize = kStyleDefaults.scrollbarSize;
		style.GrabRounding = kStyleDefaults.grabRounding;
		style.GrabMinSize = kStyleDefaults.grabMinSize;
		style.SeparatorTextPadding = kStyleDefaults.separatorTextPadding;
		return style;
	}

}
