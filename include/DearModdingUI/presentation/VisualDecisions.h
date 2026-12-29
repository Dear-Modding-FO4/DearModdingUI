#pragma once

#include <DearModdingUI/presentation/Layout.h>

#include <cstdint>

namespace DearModdingUI
{
	struct CursorPresentation
	{
		bool hideOperatingSystemCursor{ false };
		bool drawSoftwareCursor{ false };
	};

	[[nodiscard]] constexpr CursorPresentation DecideCursorPresentation(
		bool a_modalVisible) noexcept
	{
		return { a_modalVisible, a_modalVisible };
	}

	enum class CursorOwnershipTransition : uint32_t
	{
		kNone,
		kAcquire,
		kRelease
	};

	[[nodiscard]] constexpr CursorOwnershipTransition DecideCursorTransition(
		bool a_owned,
		bool a_modalVisible) noexcept
	{
		if (a_owned == a_modalVisible)
			return CursorOwnershipTransition::kNone;
		return a_modalVisible ?
			CursorOwnershipTransition::kAcquire :
			CursorOwnershipTransition::kRelease;
	}

	[[nodiscard]] constexpr bool ShouldDrawHeaderClose(
		bool a_docked,
		bool a_noTitleBar) noexcept
	{
		return !a_docked && a_noTitleBar;
	}

	struct FooterControlsLayout
	{
		float runMaxX{ 0.0f };
		float dismissMinX{ 0.0f };
		float dismissMaxX{ 0.0f };
		float settingsMinX{ 0.0f };
		float settingsMaxX{ 0.0f };

		constexpr bool operator==(const FooterControlsLayout&) const noexcept = default;
	};

	[[nodiscard]] constexpr FooterControlsLayout ResolveFooterControlsLayout(
		float a_contentMinX,
		float a_contentMaxX,
		float a_settingsWidth,
		float a_dismissWidth,
		float a_horizontalSpacing) noexcept
	{
		const auto settings = ResolveTrailingControlLayout(
			a_contentMinX,
			a_contentMaxX,
			a_settingsWidth,
			a_horizontalSpacing);
		const auto dismiss = ResolveTrailingControlLayout(
			a_contentMinX,
			settings.adjacentMaxX,
			a_dismissWidth,
			a_dismissWidth > 0.0f ? a_horizontalSpacing : 0.0f);
		return {
			dismiss.adjacentMaxX,
			dismiss.controlMinX,
			dismiss.controlMaxX,
			settings.controlMinX,
			settings.controlMaxX
		};
	}
}
