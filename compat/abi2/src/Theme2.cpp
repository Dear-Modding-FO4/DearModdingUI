#include "Theme2.h"

#include "Platform2.h"

#include <DearModdingUI/controls/FieldFeedback.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/settings/HostSettings.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

// Stands in for the 0.2 Theme.cpp: the ABI 3 host owns fonts, style and colors.
namespace DearModdingUI::Theme
{
	namespace
	{
		Abi2::Host3::Theme s_theme{};

		[[nodiscard]] const Abi2::Host3::RoleFont& Role(FontRole a_role) noexcept
		{
			return s_theme.roles[static_cast<size_t>(a_role)];
		}

		[[nodiscard]] ImVec4 Unpack(uint32_t a_rgba) noexcept
		{
			constexpr float scale{ 1.0f / 255.0f };
			return {
				static_cast<float>(a_rgba >> 24u) * scale,
				static_cast<float>((a_rgba >> 16u) & 0xFFu) * scale,
				static_cast<float>((a_rgba >> 8u) & 0xFFu) * scale,
				static_cast<float>(a_rgba & 0xFFu) * scale
			};
		}

		[[nodiscard]] uint32_t FeedbackColor(uint32_t a_rgba) noexcept
		{
			return FieldFeedback::PackColor(
				static_cast<uint8_t>(a_rgba >> 24u),
				static_cast<uint8_t>(a_rgba >> 16u),
				static_cast<uint8_t>(a_rgba >> 8u));
		}
	}

	namespace colors
	{
		ImVec4 Accent() noexcept { return Unpack(s_theme.accent); }

		ImVec4 AccentMuted() noexcept
		{
			auto accent = Accent();
			accent.w = kMutedAccentOpacity;
			return accent;
		}
	}

	bool FontsReady() noexcept { return Role(FontRole::kBody).font != nullptr; }

	float FontSize(FontRole a_role) noexcept
	{
		const auto size = Role(a_role).size;
		return size > 0.0f ? size : kBaselineFontSize;
	}

	bool PushFont(FontRole a_role, float a_scale) noexcept
	{
		if (!Role(a_role).font)
			return false;
		ImGui::PushFont(Role(a_role).font, FontSize(a_role) * a_scale);
		return true;
	}

	void PopFont() noexcept { ImGui::PopFont(); }
	float Scale() noexcept { return FontSize(FontRole::kBody) / kBaselineFontSize; }
	float SearchScale() noexcept { return FontSize(FontRole::kBody) / kSearchBaselineFontSize; }
	ImVec4 IconTint() noexcept { return Unpack(s_theme.icon); }
	DMUI_ThemeColors ColorSnapshot() noexcept { return MakeColorSnapshot(colors::Accent()); }

	FeatureHeadingDefaults LiveHeading() noexcept
	{
		FeatureHeadingDefaults heading;
		Abi2::Host().headingLook(
			heading.colorDefault, heading.colorHovered, heading.minimizedFactor);
		return heading;
	}

	FontGuard::FontGuard(FontRole a_role, float a_scale) noexcept :
		m_pushed(PushFont(a_role, a_scale))
	{}

	FontGuard::~FontGuard() noexcept
	{
		if (m_pushed)
			PopFont();
	}
}

namespace DearModdingUI::HostSettings
{
	// Settings and their live preview belong to the ABI 3 host.
	void SetPageActive(bool) noexcept {}
}

namespace Abi2
{
	void AdoptTheme(const Host3::Theme& a_theme) noexcept
	{
		using namespace DearModdingUI::Theme;
		s_theme = a_theme;
		DearModdingUI::FieldFeedback::SetAppearance({
			.infoColor = FeedbackColor(a_theme.info),
			.warningColor = FeedbackColor(a_theme.warning),
			.errorColor = FeedbackColor(a_theme.error) });
		const auto scale = ResolveStyleScale(FontSize(FontRole::kBody));
		const LayoutStyle defaults;
		Layout() = { ImTrunc(FontSize(FontRole::kBody)),
			{ ImTrunc(defaults.panelPadding.x * scale), ImTrunc(defaults.panelPadding.y * scale) } };
	}
}
