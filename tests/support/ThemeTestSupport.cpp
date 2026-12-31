#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/settings/HostSettings.h>

namespace DearModdingUI::Theme
{
	namespace
	{
		float g_bodyFontSize{ kBaselineFontSize };
	}

	FontGuard::FontGuard(FontRole, float) noexcept {}
	FontGuard::~FontGuard() noexcept = default;

	float Scale() noexcept
	{
		return 1.0f;
	}

	float SearchScale() noexcept
	{
		return kBaselineFontSize / kSearchBaselineFontSize;
	}

	ImVec4 IconTint() noexcept
	{
		return PaletteColor(ImGuiCol_Text);
	}

	bool FontsReady() noexcept
	{
		return false;
	}

	// Any resolution; the fonts themselves stay ImGui's default.
	bool PrepareFrame(uint32_t a_backBufferHeight) noexcept
	{
		g_bodyFontSize = kBaselineFontSize * static_cast<float>(a_backBufferHeight) / kDefaultScreenHeight;
		return true;
	}

	float FontSize(FontRole) noexcept
	{
		return g_bodyFontSize;
	}

	StyledFace FindStyledFace(ImFont* a_font, bool, bool) noexcept
	{
		return { a_font };
	}

	bool PushFont(FontRole, float) noexcept
	{
		return false;
	}

	void PopFont() noexcept {}

	void PushInverted() noexcept {}
	void PopInverted() noexcept {}

	namespace colors
	{
		ImVec4 Accent() noexcept
		{
			return HostAccentToImVec4(kDefaultHostAccentColor);
		}

		ImVec4 AccentMuted() noexcept
		{
			auto accent = Accent();
			accent.w = kMutedAccentOpacity;
			return accent;
		}
	}
}
