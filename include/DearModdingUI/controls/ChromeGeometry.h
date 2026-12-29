#pragma once

#include <DearModdingUI/presentation/VisualDecisions.h>

#include <algorithm>

namespace DearModdingUI
{
	[[nodiscard]] constexpr float ResolveTitleBarButtonPadding(
		float a_framePaddingY) noexcept
	{
		return (a_framePaddingY > 0.0f ? a_framePaddingY : 0.0f) * 0.5f;
	}

	[[nodiscard]] constexpr float TitleBarButtonExtent(
		float a_fontSize,
		float a_buttonPadding) noexcept
	{
		const auto fontSize = a_fontSize > 0.0f ? a_fontSize : 0.0f;
		const auto padding = a_buttonPadding > 0.0f ? a_buttonPadding : 0.0f;
		return fontSize + padding * 2.0f;
	}

	inline constexpr float kHostChromeIconScale{ 1.5f };

	[[nodiscard]] constexpr float HostChromeIconSize(float a_fontSize) noexcept
	{
		return (a_fontSize > 0.0f ? a_fontSize : 0.0f) * kHostChromeIconScale;
	}

	[[nodiscard]] constexpr float HostChromeButtonExtent(
		float a_fontSize,
		float a_buttonPadding) noexcept
	{
		return TitleBarButtonExtent(HostChromeIconSize(a_fontSize), a_buttonPadding);
	}

	enum class TitleRowButtonExtentPolicy : uint32_t
	{
		kTitleBar,
		kHostChrome
	};

	[[nodiscard]] constexpr float ResolveTitleRowButtonExtent(
		TitleRowButtonExtentPolicy a_policy,
		float a_fontSize,
		float a_buttonPadding) noexcept
	{
		return a_policy == TitleRowButtonExtentPolicy::kHostChrome ?
			HostChromeButtonExtent(a_fontSize, a_buttonPadding) :
			TitleBarButtonExtent(a_fontSize, a_buttonPadding);
	}

	[[nodiscard]] constexpr float RightTitleBarButtonOriginX(
		float a_windowMaxX,
		float a_windowBorder,
		float a_framePaddingX,
		float a_fontSize,
		float a_offset,
		float a_buttonPadding) noexcept
	{
		return a_windowMaxX - a_windowBorder - a_framePaddingX -
			a_fontSize - a_offset - a_buttonPadding;
	}

	[[nodiscard]] constexpr float RowContentY(
		float a_rowMinY,
		float a_rowHeight,
		float a_contentHeight) noexcept
	{
		const auto spare =
			(std::max)(a_rowHeight, 0.0f) - (std::max)(a_contentHeight, 0.0f);
		return a_rowMinY + (std::max)(spare * 0.5f, 0.0f);
	}
}
