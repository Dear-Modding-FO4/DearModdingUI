#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/presentation/ThemeDefaults.h>
#include <DearModdingUI/presentation/ThemeLayout.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI::Theme
{
	class FontGuard
	{
	public:
		explicit FontGuard(FontRole a_role, float a_scale = 1.0f) noexcept;
		~FontGuard() noexcept;

		FontGuard(const FontGuard&) = delete;
		FontGuard& operator=(const FontGuard&) = delete;

	private:
		bool m_pushed{ false };
	};

	namespace colors
	{
		inline constexpr float kMutedAccentOpacity{ 0.39f };

		[[nodiscard]] ImVec4 Accent() noexcept;
		[[nodiscard]] ImVec4 AccentMuted() noexcept;
	}

	[[nodiscard]] constexpr ImVec4 UnpackRGBA(uint32_t a_rgba) noexcept
	{
		constexpr float scale{ 1.0f / 255.0f };
		return {
			static_cast<float>((a_rgba >> 24u) & 0xFFu) * scale,
			static_cast<float>((a_rgba >> 16u) & 0xFFu) * scale,
			static_cast<float>((a_rgba >> 8u) & 0xFFu) * scale,
			static_cast<float>(a_rgba & 0xFFu) * scale
		};
	}

	[[nodiscard]] constexpr uint32_t PackRGBA(const ImVec4& a_color) noexcept
	{
		const auto channel = [](float a_value) constexpr noexcept {
			const auto clamped = a_value < 0.0f ? 0.0f : a_value > 1.0f ? 1.0f : a_value;
			return static_cast<uint32_t>(clamped * 255.0f + 0.5f);
		};
		return channel(a_color.x) << 24u | channel(a_color.y) << 16u |
			channel(a_color.z) << 8u | channel(a_color.w);
	}

	void Initialize(void* a_window) noexcept;
	[[nodiscard]] bool PrepareFrame(uint32_t a_backBufferHeight) noexcept;
	void ApplyStyle() noexcept;
	[[nodiscard]] bool FontsReady() noexcept;
	[[nodiscard]] float FontSize(FontRole a_role) noexcept;
	// Gives another role's font the size of body text.
	[[nodiscard]] inline float BodySizeScale(FontRole a_role) noexcept
	{
		return FontSize(FontRole::kBody) / FontSize(a_role);
	}
	// A style the family has no file for is drawn from the closest face.
	struct StyledFace
	{
		ImFont* font{};
		bool embolden{};
		bool slant{};
	};
	[[nodiscard]] StyledFace FindStyledFace(ImFont* a_font, bool a_bold, bool a_italic) noexcept;
	[[nodiscard]] bool PushFont(FontRole a_role, float a_scale = 1.0f) noexcept;
	void PopFont() noexcept;
	[[nodiscard]] float Scale() noexcept;
	[[nodiscard]] float SearchScale() noexcept;
	[[nodiscard]] ImVec4 IconTint() noexcept;
	// ApplyStyle sets it; drawing code reads it.
	void SetActiveLook(const Look& a_look) noexcept;
	[[nodiscard]] const Look& ActiveLook() noexcept;
	[[nodiscard]] ImVec4 Resolve(const LookColor& a_color) noexcept;
	// The look's own color, whatever a caller has pushed.
	[[nodiscard]] ImVec4 PaletteColor(ImGuiCol a_color) noexcept;
	// The text color as an accent fill covers it, from 0 to 1.
	[[nodiscard]] ImVec4 TextOnAccent(const ImVec4& a_text, float a_covered) noexcept;
	// Inside a fill of the accent, where the accent itself becomes the text color.
	void PushInverted() noexcept;
	void PopInverted() noexcept;
	void SetStatusColors(const StatusColors& a_colors) noexcept;
	// INHERIT and a tone this host does not know are the text color.
	[[nodiscard]] ImVec4 ToneColor(DMUI_Tone a_tone) noexcept;
	// False for INHERIT and a tone this host does not know.
	[[nodiscard]] constexpr bool HasOwnColor(DMUI_Tone a_tone) noexcept
	{
		return a_tone != DMUI_TONE_INHERIT && a_tone <= DMUI_TONE_DISABLED;
	}
	[[nodiscard]] constexpr bool IsFontRole(DMUI_FontRole a_role) noexcept
	{
		return a_role < static_cast<DMUI_FontRole>(FontRole::kCount);
	}
	[[nodiscard]] ImVec4 PanelColor() noexcept;
	// The nearly opaque fill of a part that floats over the page.
	[[nodiscard]] ImVec4 SurfaceColor() noexcept;
	[[nodiscard]] DMUI_ThemeTokens Tokens() noexcept;
	[[nodiscard]] ImVec4 StatusTextColor(DMUI_Severity a_severity) noexcept;
	[[nodiscard]] const std::vector<std::string>& AvailableBodyFontFamilies() noexcept;
	[[nodiscard]] std::string_view ResolveBodyFontFamily(
		std::string_view a_requested) noexcept;
	[[nodiscard]] std::string_view EffectiveBodyFontFamily() noexcept;
}
