#pragma once

#include <DearModdingUI/presentation/FontMetrics.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace DearModdingUI::Theme
{
	enum class IconColorMode : uint32_t
	{
		kColored,
		kMonochrome
	};

	// Mixed toward the accent, so one color can retint a whole look.
	struct LookColor
	{
		ImVec4 color;
		float accent{ 0.0f };
	};

	struct IconDefaults
	{
		float baselineOffsetRatio{ 4.0f / 21.0f };
	};

	inline constexpr float kHeaderFallbackTextScale{ 1.5f };
	inline constexpr float kSeparatorThickness{ 1.0f };
	// The rules that close off the header and the footer.
	inline constexpr float kChromeSeparatorThickness{ 2.0f };
	// How strongly a slider shows the grab color from its start to the grab.
	inline constexpr float kSliderFillOpacity{ 0.33f };
	inline constexpr float kFeatureTitleScale{ 1.5f };
	inline constexpr float kSearchIconSize{ 20.0f };
	inline constexpr float kSearchIconAlpha{ 0.5f };
	inline constexpr float kIconRestOpacity{ 0.85f };
	inline constexpr float kSearchIconStrokeRatio{ 0.11f };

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
		// Between the rows of a section, which join without one.
		float rowGap{ 0.0f };
	};

	struct StatusPaletteDefaults
	{
		LookColor disable{ { 0.58f, 0.58f, 0.58f, 1.0f } };
		LookColor success{ { 0.36f, 0.75f, 0.47f, 1.0f } };
	};

	// The status colors the player can change.
	struct StatusColors
	{
		ImU32 info{ IM_COL32(0x59, 0xA6, 0xFF, 0xFF) };
		ImU32 warning{ IM_COL32(0xFF, 0xA6, 0x40, 0xFF) };
		ImU32 error{ IM_COL32(0xFF, 0x6B, 0x6B, 0xFF) };
	};

	struct FeatureHeadingDefaults
	{
		LookColor colorDefault{ { 0.84f, 0.84f, 0.84f, 1.0f } };
		LookColor colorHovered{ { 1.0f, 1.0f, 1.0f, 1.0f } };
		float minimizedFactor{ 0.7f };
		float countFactor{ 0.6f };
		// The line under a page's title.
		float summaryOpacity{ 0.6f };
		// Without rules and icons, a heading is plain text at the left.
		bool plain{ false };
		bool capitals{ false };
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

	struct ShapeDefaults
	{
		// Filled to the value, with the number inverted over the fill.
		bool solidSliders{ false };
		// A filled square in place of the check mark.
		bool squareChecks{ false };
		// Buttons have corner brackets in place of a full border.
		bool bracketButtons{ false };
		// The host tabs, a Mods tab, and the open mod's pages, across the top.
		bool titleTabs{ false };
		// The footer's parts are blocks in place of text between rules.
		bool footerBlocks{ false };
		// The sidebar is a list of names in capitals, the host pages with it.
		bool menuList{ false };
		// The sidebar and the page have a box each, with the game between them.
		bool framedPanes{ false };
		// A row is one line with its value as text, and a solid bar when chosen.
		bool menuRows{ false };
	};

	// Drawn over the menu window; zero draws nothing.
	struct ScreenDefaults
	{
		float scanLines{ 0.0f };
		float vignette{ 0.0f };
		// The opacity of a dark copy behind the text.
		float textShadow{ 0.0f };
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

	inline constexpr IconDefaults kIconDefaults{};
	inline constexpr TableDefaults kTableDefaults{};
	inline constexpr KeycapDefaults kKeycapDefaults{};
	inline constexpr PaletteWindowDefaults kPaletteWindowDefaults{};
	inline constexpr ToastDefaults kToastDefaults{};
	inline constexpr float kTooltipHoverDelay{ 0.5f };
	inline constexpr float kRowHelpScale{ 0.72f };

	static_assert(ImGuiCol_COUNT == 63);
	using LookPalette = std::array<LookColor, ImGuiCol_COUNT>;
	inline constexpr LookPalette kDefaultPalette{ {
		LookColor{ { 0.94f, 0.94f, 0.94f, 1.0f } },  // Text
		LookColor{ { 0.5f, 0.5f, 0.5f, 1.0f } },  // TextDisabled
		LookColor{ { 0.08f, 0.08f, 0.08f, 0.74f } },  // WindowBg
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.0f } },  // ChildBg
		LookColor{ { 0.125f, 0.125f, 0.125f, 0.97f } },  // PopupBg
		LookColor{ { 0.6f, 0.6f, 0.6f, 0.28f } },  // Border
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.0f } },  // BorderShadow
		LookColor{ { 0.145f, 0.145f, 0.145f, 0.95f } },  // FrameBg
		LookColor{ { 0.145f, 0.145f, 0.145f, 0.95f }, 0.18f },  // FrameBgHovered
		LookColor{ { 0.145f, 0.145f, 0.145f, 1.0f }, 0.32f },  // FrameBgActive
		LookColor{ { 0.08f, 0.08f, 0.08f, 0.9f } },  // TitleBg
		LookColor{ { 0.135f, 0.135f, 0.135f, 0.95f } },  // TitleBgActive
		LookColor{ { 0.08f, 0.08f, 0.08f, 0.9f } },  // TitleBgCollapsed
		LookColor{ { 0.12f, 0.12f, 0.12f, 0.9f } },  // MenuBarBg
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.0f } },  // ScrollbarBg
		LookColor{ { 0.94f, 0.94f, 0.94f, 0.35f } },  // ScrollbarGrab
		LookColor{ { 0.94f, 0.94f, 0.94f, 0.55f } },  // ScrollbarGrabHovered
		LookColor{ { 0.94f, 0.94f, 0.94f, 0.8f } },  // ScrollbarGrabActive
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // CheckMark
		LookColor{ { 0.145f, 0.145f, 0.145f, 0.95f } },  // CheckboxSelectedBg
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.85f }, 1.0f },  // SliderGrab
		LookColor{ { 1.0f, 1.0f, 1.0f, 1.0f }, 0.85f },  // SliderGrabActive
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.28f }, 1.0f },  // Button
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.38f }, 1.0f },  // ButtonHovered
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.46f }, 1.0f },  // ButtonActive
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.26f }, 1.0f },  // Header
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.38f }, 1.0f },  // HeaderHovered
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.46f }, 1.0f },  // HeaderActive
		LookColor{ { 0.6f, 0.6f, 0.6f, 0.22f } },  // Separator
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.7f }, 1.0f },  // SeparatorHovered
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // SeparatorActive
		LookColor{ { 0.6f, 0.6f, 0.6f, 0.45f } },  // ResizeGrip
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.7f }, 1.0f },  // ResizeGripHovered
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // ResizeGripActive
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // InputTextCursor
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.38f }, 1.0f },  // TabHovered
		LookColor{ { 0.145f, 0.145f, 0.145f, 0.6f } },  // Tab
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.28f }, 1.0f },  // TabSelected
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // TabSelectedOverline
		LookColor{ { 0.145f, 0.145f, 0.145f, 0.5f } },  // TabDimmed
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.22f }, 1.0f },  // TabDimmedSelected
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.0f }, 1.0f },  // TabDimmedSelectedOverline
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.5f }, 1.0f },  // DockingPreview
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.0f } },  // DockingEmptyBg
		LookColor{ { 0.94f, 0.94f, 0.94f, 1.0f } },  // PlotLines
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // PlotLinesHovered
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.85f }, 1.0f },  // PlotHistogram
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // PlotHistogramHovered
		LookColor{ { 0.145f, 0.145f, 0.145f, 0.95f } },  // TableHeaderBg
		LookColor{ { 0.6f, 0.6f, 0.6f, 0.3f } },  // TableBorderStrong
		LookColor{ { 0.6f, 0.6f, 0.6f, 0.14f } },  // TableBorderLight
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.0f } },  // TableRowBg
		LookColor{ { 1.0f, 1.0f, 1.0f, 0.035f } },  // TableRowBgAlt
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // TextLink
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.35f }, 1.0f },  // TextSelectedBg
		LookColor{ { 0.6f, 0.6f, 0.6f, 0.28f } },  // TreeLines
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.9f }, 1.0f },  // DragDropTarget
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.0f } },  // DragDropTargetBg
		LookColor{ { 0.0f, 0.0f, 0.0f, 1.0f }, 1.0f },  // UnsavedMarker
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.8f }, 1.0f },  // NavCursor
		LookColor{ { 1.0f, 1.0f, 1.0f, 0.7f } },  // NavWindowingHighlight
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.35f } },  // NavWindowingDimBg
		LookColor{ { 0.0f, 0.0f, 0.0f, 0.5f } }  // ModalWindowDimBg
	} };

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

	[[nodiscard]] constexpr ImVec4 Mix(const LookColor& a_color, const ImVec4& a_accent) noexcept
	{
		return TowardColor(a_color.color, a_accent, a_color.accent);
	}

	// Dark text on a light fill, light text on a dark one.
	[[nodiscard]] constexpr ImVec4 TextOn(const ImVec4& a_fill) noexcept
	{
		const auto luminance =
			0.299f * a_fill.x + 0.587f * a_fill.y + 0.114f * a_fill.z;
		return luminance > 0.55f ?
			ImVec4{ 0.05f, 0.05f, 0.05f, 1.0f } :
			ImVec4{ 0.95f, 0.95f, 0.95f, 1.0f };
	}

	// Text over an accent fill this strong needs a color of its own.
	[[nodiscard]] constexpr bool IsSolidFill(float a_opacity) noexcept { return a_opacity > 0.6f; }

	// Everything a preset decides about how the menu is drawn.
	struct Look
	{
		LookPalette palette{ kDefaultPalette };
		StyleDefaults style;
		StatusPaletteDefaults status;
		FeatureHeadingDefaults heading;
		RowHighlightDefaults highlight;
		SegmentDefaults segment;
		SurfaceDefaults surface;
		ShapeDefaults shape;
		ScreenDefaults screen;
		// Font files by role; an empty one is the role's own.
		std::array<std::string, static_cast<size_t>(FontRole::kCount)> fonts;
	};

	[[nodiscard]] inline std::array<ImVec4, ImGuiCol_COUNT> MakeEffectivePalette(
		const Look& a_look,
		const ImVec4& a_accent,
		float a_windowOpacity) noexcept
	{
		std::array<ImVec4, ImGuiCol_COUNT> palette;
		for (size_t index = 0; index < palette.size(); ++index)
			palette[index] = Mix(a_look.palette[index], a_accent);
		palette[ImGuiCol_WindowBg].w =
			std::isfinite(a_windowOpacity) ?
				std::clamp(a_windowOpacity, 0.0f, 1.0f) :
				0.55f;
		return palette;
	}

	[[nodiscard]] constexpr ImVec4 ResolveIconTint(
		IconColorMode a_mode,
		const ImVec4& a_accent,
		const ImVec4& a_text) noexcept
	{
		return a_mode == IconColorMode::kColored ? a_accent : a_text;
	}

	[[nodiscard]] inline ImGuiStyle MakeBaseStyle(const StyleDefaults& a_defaults) noexcept
	{
		ImGuiStyle style{};
		style.WindowBorderSize = a_defaults.windowBorderSize;
		style.ChildBorderSize = a_defaults.childBorderSize;
		style.FrameBorderSize = a_defaults.frameBorderSize;
		style.PopupBorderSize = a_defaults.popupBorderSize;
		style.WindowPadding = a_defaults.windowPadding;
		style.WindowRounding = a_defaults.windowRounding;
		style.ChildRounding = a_defaults.childRounding;
		style.PopupRounding = a_defaults.popupRounding;
		style.IndentSpacing = a_defaults.indentSpacing;
		style.FramePadding = a_defaults.framePadding;
		style.CellPadding = a_defaults.cellPadding;
		style.ItemSpacing = a_defaults.itemSpacing;
		style.ItemInnerSpacing = a_defaults.itemInnerSpacing;
		style.FrameRounding = a_defaults.frameRounding;
		style.TabRounding = a_defaults.tabRounding;
		style.ScrollbarRounding = a_defaults.scrollbarRounding;
		style.ScrollbarSize = a_defaults.scrollbarSize;
		style.GrabRounding = a_defaults.grabRounding;
		style.GrabMinSize = a_defaults.grabMinSize;
		style.SeparatorTextPadding = a_defaults.separatorTextPadding;
		return style;
	}

}
