#include <DearModdingUI/presentation/Theme.h>
#include <Support/SizedStruct.h>

#include <algorithm>
#include <atomic>

namespace DearModdingUI::Theme
{
	namespace
	{
		std::atomic<StatusColors> s_statusColors{ StatusColors{} };
	}

	void SetStatusColors(const StatusColors& a_colors) noexcept
	{
		s_statusColors.store(a_colors);
	}

	ImVec4 ToneColor(DMUI_Tone a_tone) noexcept
	{
		switch (a_tone)
		{
		case DMUI_TONE_MUTED:
		case DMUI_TONE_DISABLED:
			return kStatusPaletteDefaults.disable;
		case DMUI_TONE_ACCENT:
			return colors::Accent();
		case DMUI_TONE_ACCENT_MUTED:
			return colors::AccentMuted();
		case DMUI_TONE_INFO:
			return ImGui::ColorConvertU32ToFloat4(s_statusColors.load().info);
		case DMUI_TONE_SUCCESS:
			return kStatusPaletteDefaults.success;
		case DMUI_TONE_WARNING:
			return ImGui::ColorConvertU32ToFloat4(s_statusColors.load().warning);
		case DMUI_TONE_ERROR:
			return ImGui::ColorConvertU32ToFloat4(s_statusColors.load().error);
		default:
			return kFullPalette[ImGuiCol_Text];
		}
	}

	ImVec4 PanelColor() noexcept
	{
		return kFullPalette[ImGuiCol_TableRowBgAlt];
	}

	ImVec4 SurfaceColor() noexcept
	{
		auto color = TowardColor(
			ImGui::GetStyleColorVec4(ImGuiCol_WindowBg),
			{ 1.0f, 1.0f, 1.0f, 1.0f },
			kSurfaceDefaults.lift);
		color.w = (std::max)(color.w, kSurfaceDefaults.minimumOpacity);
		return color;
	}

	DMUI_ThemeTokens Tokens() noexcept
	{
		auto tokens = Support::MakeSized<DMUI_ThemeTokens>();
		tokens.text = PackRGBA(ToneColor(DMUI_TONE_INHERIT));
		tokens.muted = PackRGBA(ToneColor(DMUI_TONE_MUTED));
		tokens.accent = PackRGBA(ToneColor(DMUI_TONE_ACCENT));
		tokens.accentMuted = PackRGBA(ToneColor(DMUI_TONE_ACCENT_MUTED));
		tokens.info = PackRGBA(ToneColor(DMUI_TONE_INFO));
		tokens.success = PackRGBA(ToneColor(DMUI_TONE_SUCCESS));
		tokens.warning = PackRGBA(ToneColor(DMUI_TONE_WARNING));
		tokens.error = PackRGBA(ToneColor(DMUI_TONE_ERROR));
		tokens.disabled = PackRGBA(ToneColor(DMUI_TONE_DISABLED));
		tokens.rowAlt = PackRGBA(PanelColor());
		tokens.windowBackground = PackRGBA(kFullPalette[ImGuiCol_WindowBg]);
		tokens.icon = PackRGBA(IconTint());
		return tokens;
	}

	ImVec4 StatusTextColor(DMUI_Severity a_severity) noexcept
	{
		switch (a_severity)
		{
		case DMUI_SEVERITY_SUCCESS:
			return ToneColor(DMUI_TONE_SUCCESS);
		case DMUI_SEVERITY_WARNING:
			return ToneColor(DMUI_TONE_WARNING);
		case DMUI_SEVERITY_ERROR:
			return ToneColor(DMUI_TONE_ERROR);
		default:
			return ToneColor(DMUI_TONE_INFO);
		}
	}
}
