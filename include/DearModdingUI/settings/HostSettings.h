#pragma once

#include <DearModdingUI/host/MenuToggleChord.h>
#include <DearModdingUI/controls/FieldFeedback.h>
#include <DearModdingUI/navigation/Sidebar.h>
#include <DearModdingUI/presentation/ThemeDefaults.h>
#include <Support/Message.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace DearModdingUI
{
	enum class LogoColorMode
	{
		kOriginal,
		kAccent
	};

	[[nodiscard]] constexpr std::optional<LogoColorMode> ParseLogoColorMode(
		std::string_view a_value) noexcept
	{
		if (a_value == "original")
			return LogoColorMode::kOriginal;
		if (a_value == "accent")
			return LogoColorMode::kAccent;
		return std::nullopt;
	}

	[[nodiscard]] constexpr std::string_view LogoColorModeName(
		LogoColorMode a_mode) noexcept
	{
		return a_mode == LogoColorMode::kAccent ? "accent" : "original";
	}

	enum class StartMenu : uint32_t
	{
		kPause,
		kMain
	};

	enum class PauseMenuEntryMode
	{
		kAdd,
		kReplace,
		kOff
	};

	[[nodiscard]] constexpr std::optional<PauseMenuEntryMode> ParsePauseMenuEntryMode(
		std::string_view a_value) noexcept
	{
		if (a_value == "add")
			return PauseMenuEntryMode::kAdd;
		if (a_value == "replace")
			return PauseMenuEntryMode::kReplace;
		if (a_value == "off")
			return PauseMenuEntryMode::kOff;
		return std::nullopt;
	}

	[[nodiscard]] constexpr std::string_view PauseMenuEntryModeName(
		PauseMenuEntryMode a_mode) noexcept
	{
		switch (a_mode)
		{
		case PauseMenuEntryMode::kReplace:
			return "replace";
		case PauseMenuEntryMode::kOff:
			return "off";
		default:
			return "add";
		}
	}

	struct HostAccentColor
	{
		uint8_t red{ 0x42 };
		uint8_t green{ 0xFA };
		uint8_t blue{ 0x60 };

		[[nodiscard]] constexpr bool operator==(
			const HostAccentColor&) const noexcept = default;
	};

	using HostPaletteColor = HostAccentColor;

	[[nodiscard]] inline std::string EncodeHostAccentColor(HostAccentColor a_color);

	[[nodiscard]] constexpr HostPaletteColor ToHostPaletteColor(
		uint32_t a_color) noexcept
	{
		return {
			static_cast<uint8_t>(a_color & 0xFFu),
			static_cast<uint8_t>((a_color >> 8u) & 0xFFu),
			static_cast<uint8_t>((a_color >> 16u) & 0xFFu)
		};
	}

	[[nodiscard]] constexpr uint32_t ToFieldFeedbackColor(
		HostPaletteColor a_color) noexcept
	{
		return FieldFeedback::PackColor(
			a_color.red,
			a_color.green,
			a_color.blue);
	}

	inline constexpr HostAccentColor kDefaultHostAccentColor{};
	inline constexpr HostPaletteColor kDefaultFeedbackInfoColor =
		ToHostPaletteColor(FieldFeedback::kDefaultInfoColor);
	inline constexpr HostPaletteColor kDefaultFeedbackWarningColor =
		ToHostPaletteColor(FieldFeedback::kDefaultWarningColor);
	inline constexpr HostPaletteColor kDefaultFeedbackErrorColor =
		ToHostPaletteColor(FieldFeedback::kDefaultErrorColor);
	inline constexpr HostPaletteColor kDefaultPaletteBackgroundColor{
		0x20, 0x20, 0x20
	};
	inline constexpr int32_t kDefaultMenuEntryPosition{ 1 };
	inline constexpr int32_t kMaxMenuEntryPosition{ 16 };
	inline constexpr float kDefaultWindowBackgroundOpacity{ 0.75f };
	inline constexpr float kMinWindowBackgroundOpacity{ 0.20f };
	inline constexpr float kMaxWindowBackgroundOpacity{ 1.0f };
	inline constexpr float kDefaultPaletteBackgroundOpacity{ 0.97f };
	inline constexpr float kMinPaletteBackgroundOpacity{ 0.20f };
	inline constexpr float kMaxPaletteBackgroundOpacity{ 1.0f };
	inline constexpr float kDefaultBackgroundBlurStrength{ 0.50f };
	inline constexpr float kMinBackgroundBlurStrength{ 0.10f };
	inline constexpr float kMaxBackgroundBlurStrength{ 1.0f };
	inline constexpr std::string_view kDefaultBodyFontFamily{ "Jost" };

	struct HostInterfaceSettings
	{
		Theme::IconColorMode iconColorMode{ Theme::IconColorMode::kColored };
		SidebarLayoutKind sidebarLayout{ DEFAULT_SIDEBAR_LAYOUT };
		HostAccentColor accentColor{};
		float windowBackgroundOpacity{ kDefaultWindowBackgroundOpacity };
		HostPaletteColor paletteBackgroundColor{
			kDefaultPaletteBackgroundColor
		};
		float paletteBackgroundOpacity{ kDefaultPaletteBackgroundOpacity };
		bool backgroundBlur{ true };
		float backgroundBlurStrength{ kDefaultBackgroundBlurStrength };
		bool reduceAnimations{ false };
		float uiScale{ Theme::kDefaultUserScale };
		std::string bodyFontFamily{ kDefaultBodyFontFamily };
		std::string menuToggleKey{ SerializeHotkeyChord(kMenuDefaultToggleChord) };
		std::string menuToggleGamepad{ SerializeHotkeyChord(kMenuDefaultGamepadToggleChord) };
		FieldFeedbackPlacement feedbackPlacement{
			DEFAULT_FIELD_FEEDBACK_LAYOUT
		};
		HostPaletteColor feedbackInfoColor{
			kDefaultFeedbackInfoColor
		};
		HostPaletteColor feedbackWarningColor{
			kDefaultFeedbackWarningColor
		};
		HostPaletteColor feedbackErrorColor{
			kDefaultFeedbackErrorColor
		};
		bool fallSoulsMode{ false };
		LogoColorMode logoColors{ LogoColorMode::kOriginal };
		PauseMenuEntryMode pauseMenuEntry{ PauseMenuEntryMode::kOff };
		int32_t pauseMenuEntryPosition{ kDefaultMenuEntryPosition };
		bool mainMenuEntry{ false };
		int32_t mainMenuEntryPosition{ kDefaultMenuEntryPosition };
		bool settingsMenuEntry{ true };

		[[nodiscard]] bool operator==(
			const HostInterfaceSettings&) const noexcept = default;
	};

	struct HostInterfacePreviewSettings
	{
		Theme::IconColorMode iconColorMode{ Theme::IconColorMode::kColored };
		SidebarLayoutKind sidebarLayout{ DEFAULT_SIDEBAR_LAYOUT };
		HostAccentColor accentColor{};
		float windowBackgroundOpacity{ kDefaultWindowBackgroundOpacity };
		HostPaletteColor paletteBackgroundColor{
			kDefaultPaletteBackgroundColor
		};
		float paletteBackgroundOpacity{ kDefaultPaletteBackgroundOpacity };
		bool backgroundBlur{ true };
		float backgroundBlurStrength{ kDefaultBackgroundBlurStrength };
		bool reduceAnimations{ false };
		FieldFeedbackPlacement feedbackPlacement{
			DEFAULT_FIELD_FEEDBACK_LAYOUT
		};
		HostPaletteColor feedbackInfoColor{
			kDefaultFeedbackInfoColor
		};
		HostPaletteColor feedbackWarningColor{
			kDefaultFeedbackWarningColor
		};
		HostPaletteColor feedbackErrorColor{
			kDefaultFeedbackErrorColor
		};
		LogoColorMode logoColors{ LogoColorMode::kOriginal };

		[[nodiscard]] bool operator==(
			const HostInterfacePreviewSettings&) const noexcept = default;
	};

	struct PersistedHostInterfaceSettings
	{
		bool monochromeIcons{ false };
		std::string sidebarLayout{
			SidebarLayoutKindName(DEFAULT_SIDEBAR_LAYOUT)
		};
		std::string accentColor{ EncodeHostAccentColor(kDefaultHostAccentColor) };
		float windowBackgroundOpacity{ kDefaultWindowBackgroundOpacity };
		std::string paletteBackgroundColor{
			EncodeHostAccentColor(kDefaultPaletteBackgroundColor)
		};
		float paletteBackgroundOpacity{ kDefaultPaletteBackgroundOpacity };
		bool backgroundBlur{ true };
		float backgroundBlurStrength{ kDefaultBackgroundBlurStrength };
		bool reduceAnimations{ false };
		float uiScale{ Theme::kDefaultUserScale };
		std::string bodyFontFamily{ kDefaultBodyFontFamily };
		std::string menuToggleKey{ SerializeHotkeyChord(kMenuDefaultToggleChord) };
		std::string menuToggleGamepad{ SerializeHotkeyChord(kMenuDefaultGamepadToggleChord) };
		std::map<std::string, std::string> hotkeys;
		std::map<std::string, std::string> gamepadHotkeys;
		std::string feedbackPlacement{
			FieldFeedbackLayoutName(DEFAULT_FIELD_FEEDBACK_LAYOUT)
		};
		std::string feedbackInfoColor{ EncodeHostAccentColor(kDefaultFeedbackInfoColor) };
		std::string feedbackWarningColor{ EncodeHostAccentColor(kDefaultFeedbackWarningColor) };
		std::string feedbackErrorColor{ EncodeHostAccentColor(kDefaultFeedbackErrorColor) };
		bool fallSoulsMode{ false };
		std::string logoColors{ "original" };
		std::string pauseMenuEntry{ "off" };
		int32_t pauseMenuEntryPosition{ kDefaultMenuEntryPosition };
		bool mainMenuEntry{ false };
		int32_t mainMenuEntryPosition{ kDefaultMenuEntryPosition };
		bool settingsMenuEntry{ true };
		// Host state, not a preference; the Settings page never edits it.
		bool toggleHintShown{ false };

		[[nodiscard]] bool operator==(
			const PersistedHostInterfaceSettings&) const noexcept = default;
	};

	[[nodiscard]] inline float ClampHostSetting(
		float a_value,
		float a_minimum,
		float a_maximum,
		float a_default) noexcept
	{
		return std::isfinite(a_value) ?
			std::clamp(a_value, a_minimum, a_maximum) :
			a_default;
	}

	[[nodiscard]] constexpr int HexDigitValue(char a_value) noexcept
	{
		if (a_value >= '0' && a_value <= '9')
			return a_value - '0';
		if (a_value >= 'a' && a_value <= 'f')
			return a_value - 'a' + 10;
		if (a_value >= 'A' && a_value <= 'F')
			return a_value - 'A' + 10;
		return -1;
	}

	[[nodiscard]] constexpr std::optional<HostAccentColor> TryDecodeHostColor(
		std::string_view a_value) noexcept
	{
		if (a_value.size() == 7 && a_value.front() == '#')
			a_value.remove_prefix(1);
		if (a_value.size() != 6)
			return std::nullopt;

		const auto component = [a_value](size_t a_offset) {
			const auto high = HexDigitValue(a_value[a_offset]);
			const auto low = HexDigitValue(a_value[a_offset + 1]);
			return high < 0 || low < 0 ? -1 : high * 16 + low;
		};
		const auto red = component(0);
		const auto green = component(2);
		const auto blue = component(4);
		if (red < 0 || green < 0 || blue < 0)
			return std::nullopt;
		return HostAccentColor{
			static_cast<uint8_t>(red),
			static_cast<uint8_t>(green),
			static_cast<uint8_t>(blue)
		};
	}

	[[nodiscard]] constexpr HostAccentColor DecodeHostColor(
		std::string_view a_value,
		HostAccentColor a_fallback) noexcept
	{
		const auto decoded = TryDecodeHostColor(a_value);
		return decoded ? *decoded : a_fallback;
	}

	[[nodiscard]] constexpr HostAccentColor DecodeHostAccentColor(
		std::string_view a_value) noexcept
	{
		return DecodeHostColor(a_value, kDefaultHostAccentColor);
	}

	[[nodiscard]] inline std::string EncodeHostAccentColor(
		HostAccentColor a_color)
	{
		constexpr std::string_view digits{ "0123456789ABCDEF" };
		std::string result(7, '#');
		result[1] = digits[a_color.red >> 4];
		result[2] = digits[a_color.red & 0x0F];
		result[3] = digits[a_color.green >> 4];
		result[4] = digits[a_color.green & 0x0F];
		result[5] = digits[a_color.blue >> 4];
		result[6] = digits[a_color.blue & 0x0F];
		return result;
	}

	[[nodiscard]] constexpr ImVec4 HostAccentToImVec4(
		HostAccentColor a_color) noexcept
	{
		constexpr auto inverseByte = 1.0f / 255.0f;
		return {
			static_cast<float>(a_color.red) * inverseByte,
			static_cast<float>(a_color.green) * inverseByte,
			static_cast<float>(a_color.blue) * inverseByte,
			1.0f
		};
	}

	[[nodiscard]] inline HostAccentColor HostAccentFromImVec4(
		const ImVec4& a_color) noexcept
	{
		const auto component = [](float a_value) {
			const auto normalized = std::isfinite(a_value) ?
				std::clamp(a_value, 0.0f, 1.0f) :
				0.0f;
			return static_cast<uint8_t>(std::lround(normalized * 255.0f));
		};
		return {
			component(a_color.x),
			component(a_color.y),
			component(a_color.z)
		};
	}

	[[nodiscard]] constexpr bool IsValidBodyFontFamily(
		std::string_view a_value) noexcept
	{
		if (a_value.empty() || a_value.size() > 128 ||
			a_value == "." || a_value == "..")
			return false;
		for (const auto character : a_value)
		{
			const auto byte = static_cast<unsigned char>(character);
			if (byte < 0x20 || character == '/' || character == '\\' ||
				character == ':' || character == '*' || character == '?' ||
				character == '"' || character == '<' || character == '>' ||
				character == '|')
				return false;
		}
		return true;
	}

	[[nodiscard]] inline std::string DecodeBodyFontFamily(
		std::string_view a_value)
	{
		return IsValidBodyFontFamily(a_value) ?
			std::string{ a_value } :
			std::string{ kDefaultBodyFontFamily };
	}

	[[nodiscard]] inline HostInterfaceSettings NormalizeHostInterfaceSettings(
		HostInterfaceSettings a_settings)
	{
		if (a_settings.iconColorMode != Theme::IconColorMode::kMonochrome)
			a_settings.iconColorMode = Theme::IconColorMode::kColored;
		if (a_settings.logoColors != LogoColorMode::kAccent)
			a_settings.logoColors = LogoColorMode::kOriginal;
		if (a_settings.pauseMenuEntry != PauseMenuEntryMode::kAdd &&
			a_settings.pauseMenuEntry != PauseMenuEntryMode::kReplace)
			a_settings.pauseMenuEntry = PauseMenuEntryMode::kOff;
		a_settings.pauseMenuEntryPosition = std::clamp(
			a_settings.pauseMenuEntryPosition,
			int32_t{ 1 },
			kMaxMenuEntryPosition);
		a_settings.mainMenuEntryPosition = std::clamp(
			a_settings.mainMenuEntryPosition,
			int32_t{ 1 },
			kMaxMenuEntryPosition);
		a_settings.sidebarLayout =
			NormalizeUserSidebarLayout(a_settings.sidebarLayout);
		a_settings.feedbackPlacement =
			NormalizeFieldFeedbackLayout(a_settings.feedbackPlacement);
		a_settings.windowBackgroundOpacity = ClampHostSetting(
			a_settings.windowBackgroundOpacity,
			kMinWindowBackgroundOpacity,
			kMaxWindowBackgroundOpacity,
			kDefaultWindowBackgroundOpacity);
		a_settings.paletteBackgroundOpacity = ClampHostSetting(
			a_settings.paletteBackgroundOpacity,
			kMinPaletteBackgroundOpacity,
			kMaxPaletteBackgroundOpacity,
			kDefaultPaletteBackgroundOpacity);
		a_settings.backgroundBlurStrength = ClampHostSetting(
			a_settings.backgroundBlurStrength,
			kMinBackgroundBlurStrength,
			kMaxBackgroundBlurStrength,
			kDefaultBackgroundBlurStrength);
		a_settings.uiScale = ClampHostSetting(
			a_settings.uiScale,
			Theme::kMinUserScale,
			Theme::kMaxUserScale,
			Theme::kDefaultUserScale);
		a_settings.bodyFontFamily =
			DecodeBodyFontFamily(a_settings.bodyFontFamily);
		a_settings.menuToggleKey = SerializeHotkeyChord(
			ParseMenuToggleChord(a_settings.menuToggleKey).chord);
		a_settings.menuToggleGamepad = SerializeHotkeyChord(
			ParseMenuToggleChord(a_settings.menuToggleGamepad, HotkeySlot::kGamepad).chord);
		return a_settings;
	}

	[[nodiscard]] inline HostInterfaceSettings DecodeHostInterfaceSettings(
		const PersistedHostInterfaceSettings& a_settings)
	{
		return NormalizeHostInterfaceSettings({
			a_settings.monochromeIcons ?
				Theme::IconColorMode::kMonochrome :
				Theme::IconColorMode::kColored,
			DecodeUserSidebarLayout(a_settings.sidebarLayout),
			DecodeHostAccentColor(a_settings.accentColor),
			a_settings.windowBackgroundOpacity,
			DecodeHostColor(
				a_settings.paletteBackgroundColor,
				kDefaultPaletteBackgroundColor),
			a_settings.paletteBackgroundOpacity,
			a_settings.backgroundBlur,
			a_settings.backgroundBlurStrength,
			a_settings.reduceAnimations,
			a_settings.uiScale,
			a_settings.bodyFontFamily,
			a_settings.menuToggleKey,
			a_settings.menuToggleGamepad,
			ParseFieldFeedbackLayout(
				a_settings.feedbackPlacement).value_or(
					DEFAULT_FIELD_FEEDBACK_LAYOUT),
			DecodeHostColor(
				a_settings.feedbackInfoColor,
				kDefaultFeedbackInfoColor),
			DecodeHostColor(
				a_settings.feedbackWarningColor,
				kDefaultFeedbackWarningColor),
			DecodeHostColor(
				a_settings.feedbackErrorColor,
				kDefaultFeedbackErrorColor),
			a_settings.fallSoulsMode,
			ParseLogoColorMode(a_settings.logoColors).value_or(LogoColorMode::kOriginal),
			ParsePauseMenuEntryMode(a_settings.pauseMenuEntry).value_or(PauseMenuEntryMode::kOff),
			a_settings.pauseMenuEntryPosition,
			a_settings.mainMenuEntry,
			a_settings.mainMenuEntryPosition,
			a_settings.settingsMenuEntry
		});
	}

	[[nodiscard]] inline PersistedHostInterfaceSettings
	EncodeNormalizedHostInterfaceSettings(
		const HostInterfaceSettings& a_settings)
	{
		return {
			a_settings.iconColorMode == Theme::IconColorMode::kMonochrome,
			std::string{ SidebarLayoutKindName(a_settings.sidebarLayout) },
			EncodeHostAccentColor(a_settings.accentColor),
			a_settings.windowBackgroundOpacity,
			EncodeHostAccentColor(a_settings.paletteBackgroundColor),
			a_settings.paletteBackgroundOpacity,
			a_settings.backgroundBlur,
			a_settings.backgroundBlurStrength,
			a_settings.reduceAnimations,
			a_settings.uiScale,
			a_settings.bodyFontFamily,
			a_settings.menuToggleKey,
			a_settings.menuToggleGamepad,
			{},
			{},
			std::string{ FieldFeedbackLayoutName(
				a_settings.feedbackPlacement) },
			EncodeHostAccentColor(a_settings.feedbackInfoColor),
			EncodeHostAccentColor(a_settings.feedbackWarningColor),
			EncodeHostAccentColor(a_settings.feedbackErrorColor),
			a_settings.fallSoulsMode,
			std::string{ LogoColorModeName(a_settings.logoColors) },
			std::string{ PauseMenuEntryModeName(a_settings.pauseMenuEntry) },
			a_settings.pauseMenuEntryPosition,
			a_settings.mainMenuEntry,
			a_settings.mainMenuEntryPosition,
			a_settings.settingsMenuEntry
		};
	}

	[[nodiscard]] inline PersistedHostInterfaceSettings EncodeHostInterfaceSettings(
		const HostInterfaceSettings& a_settings)
	{
		return EncodeNormalizedHostInterfaceSettings(
			NormalizeHostInterfaceSettings(a_settings));
	}

	[[nodiscard]] inline HostInterfaceSettings DefaultHostInterfaceSettings()
	{
		return {};
	}

	[[nodiscard]] constexpr HostInterfacePreviewSettings PreviewHostInterfaceSettings(
		const HostInterfaceSettings& a_settings) noexcept
	{
		return {
			a_settings.iconColorMode,
			a_settings.sidebarLayout,
			a_settings.accentColor,
			a_settings.windowBackgroundOpacity,
			a_settings.paletteBackgroundColor,
			a_settings.paletteBackgroundOpacity,
			a_settings.backgroundBlur,
			a_settings.backgroundBlurStrength,
			a_settings.reduceAnimations,
			a_settings.feedbackPlacement,
			a_settings.feedbackInfoColor,
			a_settings.feedbackWarningColor,
			a_settings.feedbackErrorColor,
			a_settings.logoColors
		};
	}

	namespace HostSettings
	{
		void Initialize() noexcept;
		// Advances whenever Current() or EffectivePreview() may change.
		[[nodiscard]] uint64_t Revision() noexcept;
		// Valid on the calling thread until its next call.
		[[nodiscard]] const HostInterfaceSettings& Current() noexcept;
		[[nodiscard]] HostInterfacePreviewSettings EffectivePreview() noexcept;
		[[nodiscard]] bool Apply(HostInterfaceSettings a_settings) noexcept;
		void SetPreview(
			HostInterfacePreviewSettings a_settings,
			uint64_t a_pageRevision) noexcept;
		// Saved if the page closes before the edit finishes; empty when none is open.
		void HoldEdit(
			std::optional<HostInterfaceSettings> a_settings,
			uint64_t a_pageRevision) noexcept;
		void SetPageActive(bool a_active) noexcept;
		[[nodiscard]] uint64_t PageRevision() noexcept;
		// True once per install: the caller shows the toggle hint, now saved.
		[[nodiscard]] bool ClaimToggleHint() noexcept;
		// The 1-based entry position directly above that menu's Settings row.
		void ReportRowAboveSettings(StartMenu a_menu, uint32_t a_row) noexcept;
		// Empty until that menu has opened this session.
		[[nodiscard]] std::optional<uint32_t> RowAboveSettings(StartMenu a_menu) noexcept;
		[[nodiscard]] bool SetHotkeyOverride(
			std::string_view a_id,
			std::string_view a_chord,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] bool RemoveHotkeyOverride(std::string_view a_id,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
	}
}
