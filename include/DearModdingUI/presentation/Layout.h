#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace DearModdingUI
{
	struct InlineIconLayout
	{
		bool drawIcon{ false };
		float iconSize{ 0.0f };
		float textOffset{ 0.0f };
		float contentWidth{ 0.0f };
		float contentHeight{ 0.0f };
	};

	[[nodiscard]] constexpr InlineIconLayout DecideInlineIconLayout(
		bool a_hasIcon,
		float a_textWidth,
		float a_textHeight,
		float a_fontSize,
		float a_spacing) noexcept
	{
		const auto textWidth = a_textWidth > 0.0f ? a_textWidth : 0.0f;
		const auto textHeight = a_textHeight > 0.0f ? a_textHeight : 0.0f;
		const auto iconSize = a_hasIcon && a_fontSize > 0.0f ? a_fontSize : 0.0f;
		const auto spacing =
			iconSize > 0.0f && textWidth > 0.0f && a_spacing > 0.0f ? a_spacing : 0.0f;
		return {
			iconSize > 0.0f,
			iconSize,
			iconSize + spacing,
			textWidth + iconSize + spacing,
			textHeight > iconSize ? textHeight : iconSize
		};
	}

	struct GlyphDrawOrigin
	{
		float x{ 0.0f };
		float y{ 0.0f };

		constexpr bool operator==(const GlyphDrawOrigin&) const noexcept = default;
	};

	[[nodiscard]] constexpr GlyphDrawOrigin ResolveCenteredGlyphOrigin(
		float a_centerX,
		float a_centerY,
		float a_glyphMinX,
		float a_glyphMinY,
		float a_glyphMaxX,
		float a_glyphMaxY,
		float a_scale) noexcept
	{
		const auto scale = a_scale > 0.0f ? a_scale : 0.0f;
		return {
			a_centerX - (a_glyphMinX + a_glyphMaxX) * scale * 0.5f,
			a_centerY - (a_glyphMinY + a_glyphMaxY) * scale * 0.5f
		};
	}

	struct TrailingControlLayout
	{
		float adjacentMinX{ 0.0f };
		float adjacentMaxX{ 0.0f };
		float controlMinX{ 0.0f };
		float controlMaxX{ 0.0f };
	};

	[[nodiscard]] constexpr TrailingControlLayout ResolveTrailingControlLayout(
		float a_contentMinX,
		float a_contentMaxX,
		float a_controlExtent,
		float a_spacing) noexcept
	{
		const auto contentMax = a_contentMaxX > a_contentMinX ?
			a_contentMaxX :
			a_contentMinX;
		const auto extent = a_controlExtent > 0.0f ? a_controlExtent : 0.0f;
		const auto spacing = a_spacing > 0.0f ? a_spacing : 0.0f;
		const auto unboundedControlMin = contentMax - extent;
		const auto controlMin = unboundedControlMin > a_contentMinX ?
			unboundedControlMin :
			a_contentMinX;
		const auto unboundedAdjacentMax = controlMin - spacing;
		const auto adjacentMax = unboundedAdjacentMax > a_contentMinX ?
			unboundedAdjacentMax :
			a_contentMinX;
		return {
			a_contentMinX,
			adjacentMax,
			controlMin,
			contentMax
		};
	}

	[[nodiscard]] constexpr float ActionButtonWidth(
		bool a_hasIcon,
		float a_textWidth,
		float a_iconExtent,
		float a_horizontalPadding) noexcept
	{
		if (a_hasIcon)
			return a_iconExtent > 0.0f ? a_iconExtent : 0.0f;
		const auto textWidth = a_textWidth > 0.0f ? a_textWidth : 0.0f;
		const auto padding = a_horizontalPadding > 0.0f ? a_horizontalPadding : 0.0f;
		return textWidth + padding * 2.0f;
	}

	struct PageActionRowLayout
	{
		float titleMinX{ 0.0f };
		float titleMaxX{ 0.0f };
		float actionsMinX{ 0.0f };
		float actionsMaxX{ 0.0f };
		float reservedWidth{ 0.0f };
	};

	[[nodiscard]] constexpr PageActionRowLayout ResolvePageActionRowLayout(
		float a_contentMinX,
		float a_contentMaxX,
		float a_buttonWidthSum,
		size_t a_actionCount,
		float a_spacing) noexcept
	{
		const auto contentMax = a_contentMaxX > a_contentMinX ?
			a_contentMaxX :
			a_contentMinX;
		if (a_actionCount == 0)
		{
			return {
				a_contentMinX,
				contentMax,
				contentMax,
				contentMax,
				0.0f
			};
		}
		const auto spacing = a_spacing > 0.0f ? a_spacing : 0.0f;
		const auto buttonWidth = a_buttonWidthSum > 0.0f ? a_buttonWidthSum : 0.0f;
		const auto requestedWidth =
			buttonWidth + spacing * static_cast<float>(a_actionCount - 1);
		const auto actionsMin = contentMax - requestedWidth;
		const auto unboundedTitleMax = actionsMin - spacing;
		const auto titleMax = unboundedTitleMax > a_contentMinX ?
			unboundedTitleMax :
			a_contentMinX;
		return {
			a_contentMinX,
			titleMax,
			actionsMin,
			contentMax,
			requestedWidth
		};
	}
}
