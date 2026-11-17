#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/settings/HostSettings.h>

namespace DearModdingUI::Theme
{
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
		return kFullPalette[ImGuiCol_Text];
	}

	bool FontsReady() noexcept
	{
		return false;
	}

	float FontSize(FontRole) noexcept
	{
		return kBaselineFontSize;
	}

	bool PushFont(FontRole, float) noexcept
	{
		return false;
	}

	void PopFont() noexcept {}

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
