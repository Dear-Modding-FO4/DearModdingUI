#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/controls/ChromeGeometry.h>
#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/presentation/IconGlyphs.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/presentation/VisualDecisions.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace DearModdingUI
{
	struct RowOptions
	{
		const char* id{ nullptr };
		const char* label{ nullptr };
		bool selected{ false };
		float height{ 0.0f };
		bool back{ false };
		// A disclosure row toggles this and is bright while it is open.
		bool* expanded{ nullptr };
		// For a bright row that is neither selected nor a disclosure.
		std::optional<bool> open;
		char32_t glyph{ 0 };
		std::optional<ImU32> disabledColor;
		float trailingWidth{ 0.0f };
		bool centerGlyph{ false };
	};

	enum class RuledHeadingStyle : uint32_t
	{
		// A short rule, the title, and a rule to the right edge.
		kSection,
		// The title and a fainter rule, for groups inside a section or a list.
		kSubordinate,
		// The title centered between two rules, for dividers in a list.
		kDivider
	};

	struct RuledHeadingOptions
	{
		const char* key{ nullptr };
		const char* text{ nullptr };
		char32_t glyph{ 0 };
		std::optional<size_t> count;
		// Muted text at the right end.
		const char* detail{ nullptr };
		bool* expanded{ nullptr };
		RuledHeadingStyle style{ RuledHeadingStyle::kSection };
	};

	struct TitleRowButton
	{
		const char* id;
		float width;
		char32_t glyph;
		const char* fallbackLabel;
		const char* tooltip;
		bool enabled{ true };
		bool active{ false };
	};

	struct TitleRowOptions
	{
		const char* title;
		Theme::FontRole titleFont{ Theme::FontRole::kTitle };
		float titleScale{ 1.0f };
		std::span<const TitleRowButton> buttons;
		TitleRowButtonExtentPolicy buttonExtentPolicy{
			TitleRowButtonExtentPolicy::kTitleBar
		};
		// Zero draws no rule.
		float ruleWeight{ Theme::kSeparatorThickness };
		const char* summary{};
		void (*drawLeadingMark)(ImDrawList*, ImVec2, float) noexcept{};
	};

	void PlaceRowContent(const ImVec2& a_position) noexcept;
	[[nodiscard]] bool HasIconGlyph(char32_t a_glyph) noexcept;
	// Disabled parts drop the accent so they do not look clickable.
	[[nodiscard]] bool IsDisabledScope() noexcept;
	[[nodiscard]] ImU32 IconColor(
		ImU32 a_textColor,
		float a_alpha = 1.0f) noexcept;
	void DrawCenteredIcon(
		ImDrawList* a_drawList,
		char32_t a_glyph,
		const ImRect& a_bounds,
		float a_size,
		ImU32 a_color,
		const ImVec4* a_clip = nullptr) noexcept;
	// Drawn as lines: the icon font only has a filled lens.
	void DrawSearchIcon(
		ImDrawList* a_drawList,
		const ImRect& a_bounds,
		float a_size,
		ImU32 a_color) noexcept;
	// The search icon over one line of text, centered under the cursor.
	void DrawNoResults(const char* a_text) noexcept;
	// Zero draws the icon in the theme's icon color.
	[[nodiscard]] float DrawIconText(
		const ImVec2& a_position,
		float a_height,
		char32_t a_glyph,
		const char* a_text,
		ImU32 a_color,
		const ImVec4* a_clip = nullptr,
		ImU32 a_iconColor = 0) noexcept;
	[[nodiscard]] float TitleBarButtonPadding() noexcept;
	[[nodiscard]] float SeparatorThickness(
		float a_weight = Theme::kSeparatorThickness) noexcept;

	// A solid arrow at the end of a value; a negative reach points it left.
	void DrawValueArrow(ImVec2 a_base, float a_half, float a_reach) noexcept;

	// The height a bottom bar takes from the content above it.
	[[nodiscard]] float BottomBarHeight(float a_rowHeight, float a_ruleWeight) noexcept;
	// Places the bar's row as far from its rule as from the window's edge.
	[[nodiscard]] ImRect PlaceBottomBar(float a_rowHeight, float a_ruleWeight) noexcept;
	// A popup without a title that fades in; true needs EndHostPopup.
	[[nodiscard]] bool BeginHostPopup(ImGuiID a_id) noexcept;
	// Ends that popup or the modal below.
	void EndHostPopup() noexcept;
	[[nodiscard]] bool BeginWithRoundedTitleBarButtons(
		const char* a_name,
		bool* a_open,
		ImGuiWindowFlags a_flags) noexcept;
	[[nodiscard]] bool BeginPopupModalWithRoundedTitleBarButtons(
		const char* a_name,
		bool* a_open,
		ImGuiWindowFlags a_flags) noexcept;
	void SetNextWrappedModalWidth() noexcept;
	// Paints a borderless button that lights up; the caller owns the item.
	void DrawChromeButtonFace(
		ImGuiID a_id,
		const ImRect& a_bounds,
		char32_t a_glyph,
		const char* a_text,
		ImU32 a_color,
		bool a_lit,
		bool a_held,
		float a_glyphSize = 0.0f) noexcept;

	[[nodiscard]] bool DrawCompactChromeButton(
		const char* a_id,
		const ImVec2& a_origin,
		const ImVec2& a_size,
		char32_t a_glyph,
		const char* a_text,
		const char* a_tooltip,
		ImU32 a_color,
		bool a_active = false,
		float a_glyphSize = 0.0f) noexcept;
	[[nodiscard]] RowResult DrawSelectableRow(
		const RowOptions& a_options) noexcept;
	void DrawRuledHeading(const RuledHeadingOptions& a_options) noexcept;
	[[nodiscard]] std::optional<size_t> DrawTitleRow(
		const TitleRowOptions& a_options) noexcept;

	inline constexpr char32_t kResetGlyph{ PhosphorGlyph::kArrowsClockwise };

	[[nodiscard]] float ResetButtonWidth(
		const char* a_label,
		float a_buttonExtent) noexcept;
	// Shows the label when the icon font has no reset glyph.
	[[nodiscard]] bool DrawResetButton(
		const char* a_id,
		const ImVec2& a_origin,
		const ImVec2& a_size,
		const char* a_label,
		const char* a_tooltip) noexcept;
	[[nodiscard]] DMUI_Result DrawSearchInput(
		const char* a_id,
		const char* a_hint,
		DMUI_TextBuffer& a_buffer,
		bool& a_changed) noexcept;
	[[nodiscard]] DMUI_Result DrawSearchInput(
		const char* a_id,
		const char* a_hint,
		std::string& a_search) noexcept;
	void DrawBulletText(const char* a_text) noexcept;
}
