#include <DearModdingUI/controls/Controls.h>

#include <DearModdingUI/controls/TextInput.h>
#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/controls/SettingsTable.h>
#include <DearModdingUI/presentation/VisualDecisions.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <Support/SizedStruct.h>

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <numbers>
#include <vector>

namespace DearModdingUI
{
	std::optional<HotkeyChord> DrawKeyCapture(
		const char* a_id,
		const char* a_binding,
		float a_width, HotkeySlot a_slot, bool a_allowClear, const char* a_details,
		bool a_captureEnabled, const char* a_warning) noexcept
	{
		static ImGuiID captureTarget{};
		const auto id = ImGui::GetID(a_id);
		std::optional<HotkeyChord> captured;
		if (captureTarget == id)
		{
			captured = Actions::TakeCapture();
			if (captured || !Actions::IsCapturing())
				captureTarget = 0;
		}
		ImGui::PushID(a_id);
		const auto capturing = captureTarget == id;
		const auto bound = a_binding && *a_binding &&
			!EqualsIgnoringCase(a_binding, "none") &&
			std::string_view{ a_binding } != "Not set";
		const auto width = a_width > 0.0f ? a_width : ImGui::GetContentRegionAvail().x;
		const auto height = ImGui::GetFrameHeight();
		const auto clearWidth = height;
		const auto origin = ImGui::GetCursorScreenPos();
		const auto display = FormatHotkeyChord(a_binding ? a_binding : "");
		const auto text = capturing ?
			(a_slot == HotkeySlot::kGamepad ?
					Localization::Text("$DMUI_Controls_PressButtons", "Press buttons...") :
					Localization::Text("$DMUI_Controls_PressKeys", "Press keys...")) :
			(bound ? display.c_str() :
					a_warning ?
				Localization::Text("$DMUI_Controls_CheckBinding", "Check binding") :
				HotkeyNotSetText());
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
		ImGui::PushStyleColor(ImGuiCol_Text, a_warning && !capturing ?
			Theme::StatusTextColor(DMUI_SEVERITY_WARNING) : ImGui::GetStyleColorVec4(
			bound || capturing ? ImGuiCol_Text : ImGuiCol_TextDisabled));
		ImGui::BeginDisabled(!a_captureEnabled);
		if (ImGui::Button((std::string{ text } + "###Capture").c_str(),
				{ (std::max)(width - clearWidth, 1.0f), height }))
		{
			Actions::BeginCapture(a_slot);
			captureTarget = id;
		}
		ImGui::EndDisabled();
		ImGui::PopStyleColor(2);
		if (capturing)
		{
			auto color = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
			color.w *= 0.65f + 0.25f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f);
			ImGui::GetWindowDrawList()->AddRect(
				origin, ImGui::GetItemRectMax(), ImGui::GetColorU32(color),
				ImGui::GetStyle().FrameRounding, 1.5f);
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused())
			ImGui::SetTooltip("%s%s%s%s%s%s%s",
				a_details ? a_details : "", a_details ? "\n" : "", text,
				a_warning ? "\n" : "", a_warning ? a_warning : "",
				a_captureEnabled ? "\n" : "",
				a_captureEnabled ?
					Localization::Text(
						"$DMUI_Controls_ReleaseToBind",
						"Release to bind. Esc / B cancels.") :
					"");
		if (bound && a_allowClear && !capturing)
		{
			ImGui::SameLine(0.0f, 0.0f);
			if (DrawCompactChromeButton("##Clear",
					{ origin.x + width - clearWidth, origin.y }, { clearWidth, height },
					PhosphorGlyph::kX, "x",
					Localization::Text("$DMUI_Controls_Unbind", "Unbind"),
					ImGui::GetColorU32(ImGuiCol_TextDisabled)))
			{
				(void)Actions::CancelCapture();
				captureTarget = 0;
				captured = HotkeyChord{};
			}
		}
		ImGui::SetCursorScreenPos(origin);
		ImGui::Dummy({ width, height });
		ImGui::PopID();
		return captured;
	}

	namespace
	{
		inline constexpr ImVec4 kTransparentButtonChrome{ 0, 0, 0, 0 };
		inline constexpr float kCloseCrossDiagonalScale{
			0.5f / std::numbers::sqrt2_v<float>
		};

		[[nodiscard]] bool DrawRowInteraction(
			const char* a_id,
			const ImVec2& a_size,
			RowHighlightStyle a_highlight,
			bool a_selected,
			bool* a_expanded) noexcept
		{
			const auto pressed = a_highlight == RowHighlightStyle::kSelectable ?
				ImGui::Selectable(
					a_id,
					a_selected,
					a_expanded ?
						ImGuiSelectableFlags_NoAutoClosePopups :
						ImGuiSelectableFlags_None,
					a_size) :
				ImGui::InvisibleButton(a_id, a_size, ImGuiButtonFlags_EnableNav);
			if (pressed && a_expanded)
				*a_expanded = !*a_expanded;
			return pressed;
		}

		void DrawIcon(
			ImDrawList* a_drawList,
			char32_t a_glyph,
			const ImVec2& a_position,
			float a_size,
			ImU32 a_color,
			const ImVec4* a_clip) noexcept
		{
			auto* font = ImGui::GetFont();
			if (!font || !HasIconGlyph(a_glyph) || a_size <= 0.0f)
				return;
			font->RenderChar(
				a_drawList,
				a_size,
				a_position,
				a_color,
				static_cast<ImWchar>(a_glyph),
				a_clip);
		}

		[[nodiscard]] float PillRounding(
			const ImVec2& a_min,
			const ImVec2& a_max) noexcept
		{
			return ImMin(a_max.x - a_min.x, a_max.y - a_min.y) * 0.5f;
		}

		[[nodiscard]] bool DrawRoundedHighlight(
			const ImVec2& a_min,
			const ImVec2& a_max,
			bool a_hovered,
			bool a_active,
			ImDrawList* a_drawList) noexcept
		{
			if (!a_hovered && !a_active)
				return false;
			const auto rounding = ImMin(
				ImMax(ImGui::GetStyle().FrameRounding, 0.0f),
				PillRounding(a_min, a_max));
			a_drawList->AddRectFilled(
				a_min,
				a_max,
				ImGui::GetColorU32(
					a_active ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered),
				rounding);
			return true;
		}

		[[nodiscard]] ImRect RightTitleButtonRect(
			ImGuiWindow* a_window,
			float a_fontSize) noexcept
		{
			const auto padding = TitleBarButtonPadding();
			const auto extent = a_fontSize + padding * 2.0f;
			const auto& style = ImGui::GetStyle();
			const ImVec2 minimum{
				RightTitleBarButtonOriginX(
					a_window->Rect().Max.x,
					a_window->WindowBorderSize,
					style.FramePadding.x,
					a_fontSize,
					0.0f,
					padding),
				a_window->Rect().Min.y + style.FramePadding.y - padding
			};
			return { minimum, { minimum.x + extent, minimum.y + extent } };
		}

		class NativeTitleButtonGuard
		{
		public:
			NativeTitleButtonGuard() noexcept
			{
				ImGui::PushStyleColor(
					ImGuiCol_ButtonHovered, kTransparentButtonChrome);
				ImGui::PushStyleColor(
					ImGuiCol_ButtonActive, kTransparentButtonChrome);
			}

			~NativeTitleButtonGuard()
			{
				ImGui::PopStyleColor(2);
			}

			NativeTitleButtonGuard(const NativeTitleButtonGuard&) = delete;
			NativeTitleButtonGuard& operator=(
				const NativeTitleButtonGuard&) = delete;
		};

		void DrawRoundedCloseHighlight(ImGuiWindow* a_window) noexcept
		{
			if (!a_window || (a_window->Flags & ImGuiWindowFlags_NoTitleBar))
				return;
			const auto bounds =
				RightTitleButtonRect(a_window, ImGui::GetFontSize());
			auto& context = *ImGui::GetCurrentContext();
			const auto hovered =
				context.HoveredWindow == a_window &&
				ImGui::IsMouseHoveringRect(bounds.Min, bounds.Max, false);
			const auto held =
				hovered && ImGui::IsMouseDown(ImGuiMouseButton_Left);
			a_window->DrawList->PushClipRect(
				a_window->Rect().Min,
				a_window->Rect().Max);
			if (DrawRoundedHighlight(
					bounds.Min,
					bounds.Max,
					hovered,
					held,
					a_window->DrawList))
			{
				const auto center = bounds.GetCenter();
				const auto diagonal =
					ImGui::GetFontSize() * kCloseCrossDiagonalScale -
					Theme::Scale();
				const auto color = ImGui::GetColorU32(ImGuiCol_Text);
				a_window->DrawList->AddLine(
					{ center.x - diagonal, center.y - diagonal },
					{ center.x + diagonal, center.y + diagonal },
					color);
				a_window->DrawList->AddLine(
					{ center.x + diagonal, center.y - diagonal },
					{ center.x - diagonal, center.y + diagonal },
					color);
			}
			a_window->DrawList->PopClipRect();
		}

		// Disclosures show state by brightness; closed ones dim.
		[[nodiscard]] ImVec4 DisclosureColor(ImVec4 a_color, bool a_open) noexcept
		{
			if (!a_open)
				a_color.w *= Theme::kFeatureHeadingDefaults.minimizedFactor;
			return a_color;
		}

		template <class Draw>
		[[nodiscard]] bool DrawEnabled(bool a_enabled, Draw a_draw) noexcept
		{
			ImGui::BeginDisabled(!a_enabled);
			const auto pressed = a_draw();
			ImGui::EndDisabled();
			return pressed && a_enabled;
		}

		void DrawRuledHeadingRules(
			const RuledHeadingRuleExtents& a_extents,
			float a_y,
			ImVec4 a_color,
			RuledHeadingRuleStyle a_style) noexcept
		{
			auto thickness = 0.0f;
			if (a_style == RuledHeadingRuleStyle::kSubordinate)
			{
				a_color.w *= Theme::kFeatureHeadingDefaults.minimizedFactor;
				thickness =
					SeparatorThickness() *
					(1.0f - Theme::kFeatureHeadingDefaults.minimizedFactor);
			}
			const auto packed = ImGui::GetColorU32(a_color);
			const auto draw = [&](const HorizontalRuleSegment& a_segment) {
				if (a_segment.maxX <= a_segment.minX)
					return;
				ImGui::GetWindowDrawList()->AddLineH(
					a_segment.minX,
					a_segment.maxX,
					a_y,
					packed,
					thickness > 0.0f ? thickness : 1.0f);
			};
			draw(a_extents.left);
			draw(a_extents.right);
		}
	}

	void PlaceRowContent(const ImVec2& a_position) noexcept
	{
		ImGui::SetCursorScreenPos(a_position);
		// The caller's y already aligns this content; a sibling frame's baseline would shift it again.
		ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0.0f;
	}

	bool HasIconGlyph(char32_t a_glyph) noexcept
	{
		if (!IsRepresentableIconGlyph<ImWchar>(a_glyph))
			return false;
		auto* font = ImGui::GetFont();
		return font && font->IsGlyphInFont(static_cast<ImWchar>(a_glyph));
	}

	ImU32 IconColor(ImU32 a_textColor, float a_alpha) noexcept
	{
		auto tint = Theme::IconTint();
		tint.w *= ImGui::ColorConvertU32ToFloat4(a_textColor).w * a_alpha;
		return ImGui::ColorConvertFloat4ToU32(tint);
	}

	void DrawCenteredIcon(
		ImDrawList* a_drawList,
		char32_t a_glyph,
		const ImRect& a_bounds,
		float a_size,
		ImU32 a_color,
		const ImVec4* a_clip) noexcept
	{
		auto* font = ImGui::GetFont();
		if (!font || !HasIconGlyph(a_glyph) || a_size <= 0.0f)
			return;
		const auto center = a_bounds.GetCenter();
		ImVec2 position{
			center.x - a_size * 0.5f,
			center.y - a_size * 0.5f
		};
		if (auto* baked = font->GetFontBaked(a_size);
			baked && baked->Size > 0.0f)
		{
			if (const auto* glyph = baked->FindGlyphNoFallback(
					static_cast<ImWchar>(a_glyph)))
			{
				// Icons align within their fixed advance cell, not their padded glyph box.
				const auto origin = ResolveCenteredGlyphOrigin(
					center.x,
					center.y,
					0.0f,
					glyph->Y0,
					glyph->AdvanceX,
					glyph->Y1,
					a_size / baked->Size);
				position = { origin.x, origin.y };
			}
		}
		DrawIcon(
			a_drawList,
			a_glyph,
			position,
			a_size,
			a_color,
			a_clip);
	}

	float DrawIconText(
		const ImVec2& a_position,
		float a_height,
		char32_t a_glyph,
		const char* a_text,
		ImU32 a_color,
		const ImVec4* a_clip) noexcept
	{
		a_text = a_text ? a_text : "";
		const auto textSize = ImGui::CalcTextSize(a_text);
		const auto layout = DecideInlineIconLayout(
			HasIconGlyph(a_glyph),
			textSize.x,
			textSize.y,
			ImGui::GetFontSize(),
			ImGui::GetStyle().ItemSpacing.x);
		const auto contentY =
			RowContentY(a_position.y, a_height, layout.contentHeight);
		const auto textY =
			RowContentY(contentY, layout.contentHeight, textSize.y);
		if (layout.drawIcon)
		{
			DrawCenteredIcon(
				ImGui::GetWindowDrawList(),
				a_glyph,
				{
					{ a_position.x, contentY },
					{ a_position.x + layout.iconSize,
						contentY + layout.contentHeight }
				},
				layout.iconSize,
				IconColor(a_color),
				a_clip);
		}
		ImGui::GetWindowDrawList()->AddText(
			ImGui::GetFont(),
			ImGui::GetFontSize(),
			{ a_position.x + layout.textOffset, textY },
			a_color,
			a_text,
			nullptr,
			0.0f,
			a_clip);
		return contentY + layout.contentHeight * 0.5f;
	}

	float TitleBarButtonPadding() noexcept
	{
		return ResolveTitleBarButtonPadding(
			ImGui::GetStyle().FramePadding.y);
	}

	float SeparatorThickness() noexcept
	{
		return Theme::kSeparatorThickness * Theme::Scale();
	}

	bool BeginWithRoundedTitleBarButtons(
		const char* a_name,
		bool* a_open,
		ImGuiWindowFlags a_flags) noexcept
	{
		bool visible{};
		{
			const NativeTitleButtonGuard guard;
			visible = ImGui::Begin(a_name, a_open, a_flags);
		}
		DrawRoundedCloseHighlight(ImGui::GetCurrentWindowRead());
		return visible;
	}

	void SetNextWrappedModalWidth() noexcept
	{
		// Auto-fit wrapped text needs a width basis or it collapses.
		const auto* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowSize(
			{ (std::min)(620.0f * Theme::Scale(), viewport->WorkSize.x * 0.9f), 0.0f },
			ImGuiCond_Appearing);
	}

	bool BeginPopupModalWithRoundedTitleBarButtons(
		const char* a_name,
		bool* a_open,
		ImGuiWindowFlags a_flags) noexcept
	{
		bool visible{};
		{
			const NativeTitleButtonGuard guard;
			visible = ImGui::BeginPopupModal(a_name, a_open, a_flags);
		}
		if (visible)
			DrawRoundedCloseHighlight(ImGui::GetCurrentWindowRead());
		return visible;
	}

	bool DrawCompactChromeButton(
		const char* a_id,
		const ImVec2& a_origin,
		const ImVec2& a_size,
		char32_t a_glyph,
		const char* a_text,
		const char* a_tooltip,
		ImU32 a_color,
		bool a_active,
		float a_glyphSize) noexcept
	{
		auto* window = ImGui::GetCurrentWindow();
		if (!window)
			return false;
		const auto restore = ImGui::GetCursorScreenPos();
		ImGui::SetCursorScreenPos(a_origin);
		const auto pressed = ImGui::InvisibleButton(a_id, a_size, ImGuiButtonFlags_EnableNav);
		const auto hovered = ImGui::IsItemHovered(
			ImGuiHoveredFlags_AllowWhenDisabled);
		const ImRect bounds{
			a_origin,
			{ a_origin.x + a_size.x, a_origin.y + a_size.y }
		};
		(void)DrawRoundedHighlight(
			bounds.Min,
			bounds.Max,
			hovered || a_active || ImGui::IsItemFocused(),
			ImGui::IsItemActive(),
			window->DrawList);
		if (a_glyph)
		{
			DrawCenteredIcon(
				window->DrawList,
				a_glyph,
				bounds,
				a_glyphSize > 0.0f ? a_glyphSize : ImGui::GetFontSize(),
				a_color);
		}
		else if (a_text)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, a_color);
			ImGui::RenderTextClipped(
				bounds.Min,
				bounds.Max,
				a_text,
				nullptr,
				nullptr,
				{ 0.5f, 0.5f },
				&bounds);
			ImGui::PopStyleColor();
		}
		if ((hovered || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)) && a_tooltip)
			ImGui::SetTooltip("%s", a_tooltip);
		ImGui::SetCursorScreenPos(restore);
		ImGui::Dummy({ 0.0f, 0.0f });
		return pressed;
	}

	RowResult DrawSelectableRow(const RowOptions& a_options) noexcept
	{
		auto* window = ImGui::GetCurrentWindow();
		if (!window || window->SkipItems || !a_options.id || !a_options.label)
			return {};
		const auto height =
			a_options.height > 0.0f ? a_options.height : ImGui::GetFrameHeight();
		ImGui::PushID(a_options.id);
		if (a_options.flushHorizontalHighlight)
		{
			ImGui::PushStyleVar(
				ImGuiStyleVar_ItemSpacing,
				{ 0.0f, ImGui::GetStyle().ItemSpacing.y });
		}
		const ImVec2 size{
			(std::max)(ImGui::GetContentRegionAvail().x, 0.0f),
			height
		};
		const auto pressed = DrawRowInteraction(
			"##Row",
			size,
			a_options.highlightStyle,
			a_options.selected,
			a_options.expanded);
		const auto hovered = ImGui::IsItemHovered();
		ControllerNavigation::FocusSelectedItem(a_options.selected);
		if (a_options.flushHorizontalHighlight)
			ImGui::PopStyleVar();
		const ImRect rect{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
		auto* drawList = ImGui::GetWindowDrawList();
		if (a_options.highlightStyle == RowHighlightStyle::kRoundedFill &&
			(hovered || a_options.selected))
		{
			drawList->AddRectFilled(
				rect.Min,
				rect.Max,
				ImGui::GetColorU32(
					hovered ? ImGuiCol_HeaderHovered : ImGuiCol_Header),
				ImGui::GetStyle().FrameRounding);
		}

		const auto textColor = a_options.disabledColor.value_or(
			ImGui::ColorConvertFloat4ToU32(DisclosureColor(
				ImGui::ColorConvertU32ToFloat4(
					hovered ? a_options.hoveredTextColor : a_options.textColor),
				a_options.open.value_or(!a_options.expanded || *a_options.expanded))));
		const auto fontSize = ImGui::GetFontSize();
		auto cursorX = rect.Min.x + ImGui::GetStyle().FramePadding.x;
		if (a_options.back)
		{
			ImGui::RenderArrow(
				drawList,
				{ cursorX, RowContentY(rect.Min.y, rect.GetHeight(), fontSize) },
				textColor,
				ImGuiDir_Left);
			cursorX += fontSize + ImGui::GetStyle().ItemInnerSpacing.x;
		}
		if (HasIconGlyph(a_options.glyph))
		{
			const ImRect iconBounds = a_options.centerGlyph ?
				rect :
				ImRect{
					{ cursorX, rect.Min.y },
					{ cursorX + fontSize, rect.Max.y }
				};
			DrawCenteredIcon(
				drawList,
				a_options.glyph,
				iconBounds,
				fontSize,
				IconColor(textColor));
			if (!a_options.centerGlyph)
				cursorX += fontSize + ImGui::GetStyle().ItemInnerSpacing.x;
		}
		if (!a_options.centerGlyph)
		{
			const auto clipMax =
				rect.Max.x - ImGui::GetStyle().FramePadding.x -
				a_options.trailingWidth;
			const ImVec4 clip{ rect.Min.x, rect.Min.y, clipMax, rect.Max.y };
			drawList->AddText(
				ImGui::GetFont(),
				fontSize,
				{
					cursorX,
					RowContentY(
						rect.Min.y,
						rect.GetHeight(),
						ImGui::CalcTextSize(a_options.label).y)
				},
				textColor,
				a_options.label,
				ImGui::FindRenderedTextEnd(a_options.label),
				0.0f,
				&clip);
		}
		ImGui::PopID();
		return { pressed, rect };
	}

	void DrawRuledHeading(const RuledHeadingOptions& a_options) noexcept
	{
		char countedText[256]{};
		const auto* text = a_options.text ? a_options.text : "";
		if (a_options.count)
		{
			std::snprintf(
				countedText,
				sizeof(countedText),
				"%s (%zu)",
				text,
				*a_options.count);
			text = countedText;
		}
		const auto defaultColor = Theme::kFeatureHeadingDefaults.colorDefault;
		const auto defaultHoveredColor = Theme::kFeatureHeadingDefaults.colorHovered;
		const auto open = !a_options.expanded || *a_options.expanded;
		auto color = DisclosureColor(defaultColor, open);
		const auto hoveredColor = DisclosureColor(defaultHoveredColor, open);
		if (a_options.layout == RuledHeadingLayout::kLeadingRow)
		{
			const auto row = DrawSelectableRow({
				.id = a_options.key,
				.label = text,
				.expanded = a_options.expanded,
				.glyph = a_options.glyph,
				.textColor = ImGui::GetColorU32(defaultColor),
				.hoveredTextColor = ImGui::GetColorU32(defaultHoveredColor),
				.highlightStyle = RowHighlightStyle::kRoundedFill
			});
			const auto textMin =
				row.rect.Min.x + ImGui::GetStyle().FramePadding.x +
				(HasIconGlyph(a_options.glyph) ?
						ImGui::GetFontSize() + ImGui::GetStyle().ItemInnerSpacing.x :
						0.0f);
			const auto textMax = (std::min)(
				textMin + ImGui::CalcTextSize(text).x,
				row.rect.Max.x);
			DrawRuledHeadingRules(
				ResolveRuledHeadingRuleExtents(
					row.rect.Min.x,
					row.rect.Max.x,
					row.rect.Min.x + ImGui::GetStyle().FramePadding.x,
					textMax,
					ImGui::GetStyle().ItemSpacing.x),
				row.rect.GetCenter().y,
				ImGui::IsItemHovered() ? hoveredColor : color,
				a_options.ruleStyle);
			return;
		}

		const auto position = ImGui::GetCursorScreenPos();
		const auto width = ImGui::GetContentRegionAvail().x;
		const auto textSize = ImGui::CalcTextSize(text);
		const auto layout = DecideInlineIconLayout(
			HasIconGlyph(a_options.glyph),
			textSize.x,
			textSize.y,
			ImGui::GetFontSize(),
			ImGui::GetStyle().ItemSpacing.x);
		const auto gap = ImGui::GetStyle().ItemSpacing.x;
		const auto lineLength =
			(std::max)((width - layout.contentWidth - gap * 2.0f) * 0.5f, 0.0f);
		auto hovered = false;
		if (a_options.expanded)
		{
			ImGui::PushID(a_options.key);
			(void)DrawRowInteraction(
				"##DearModdingUI.RuledHeading",
				{ width, layout.contentHeight },
				RowHighlightStyle::kRoundedFill,
				false,
				a_options.expanded);
			hovered = ImGui::IsItemHovered();
		}
		else
			ImGui::Dummy({ width, layout.contentHeight });
		if (hovered)
			color = hoveredColor;
		const auto contentMinX = position.x + lineLength + gap;
		const auto lineY = DrawIconText(
			{ contentMinX, position.y },
			layout.contentHeight,
			a_options.glyph,
			text,
			ImGui::GetColorU32(color));
		DrawRuledHeadingRules(
			ResolveRuledHeadingRuleExtents(
				position.x,
				position.x + width,
				contentMinX,
				contentMinX + layout.contentWidth,
				gap),
			lineY,
			color,
			a_options.ruleStyle);
		if (a_options.expanded)
		{
			ImGui::PopID();
		}
	}

	std::optional<size_t> DrawTitleRow(
		const TitleRowOptions& a_options) noexcept
	{
		const auto start = ImGui::GetCursorScreenPos();
		const auto maxX = start.x + ImGui::GetContentRegionAvail().x;
		const auto bodyFontSize = ImGui::GetFontSize();
		const auto buttonExtent = ResolveTitleRowButtonExtent(
			a_options.buttonExtentPolicy,
			bodyFontSize,
			TitleBarButtonPadding());
		const auto glyphSize =
			a_options.buttonExtentPolicy ==
					TitleRowButtonExtentPolicy::kHostChrome ?
				HostChromeIconSize(bodyFontSize) :
				bodyFontSize;
		float totalWidth{};
		for (const auto& button : a_options.buttons)
			totalWidth += (std::max)(button.width, 0.0f);
		const auto layout = ResolvePageActionRowLayout(
			start.x,
			maxX,
			totalWidth,
			a_options.buttons.size(),
			ImGui::GetStyle().ItemSpacing.x);
		ImVec2 titleSize{};
		{
			const Theme::FontGuard font{
				a_options.titleFont,
				a_options.titleScale
			};
			titleSize = ImGui::CalcTextSize(a_options.title);
			const auto rowHeight = (std::max)(
				titleSize.y,
				a_options.buttons.empty() ? 0.0f : buttonExtent);
			ImVec2 titlePosition{
				start.x,
				RowContentY(start.y, rowHeight, titleSize.y)
			};
			if (a_options.drawLeadingMark)
			{
				auto* drawList = ImGui::GetWindowDrawList();
				drawList->PushClipRect(
					start, { layout.titleMaxX, start.y + rowHeight }, true);
				a_options.drawLeadingMark(
					drawList,
					{ titlePosition.x + titleSize.y * 0.5f,
						titlePosition.y + titleSize.y * 0.5f },
					titleSize.y * 0.5f);
				drawList->PopClipRect();
				titlePosition.x += titleSize.y + ImGui::GetStyle().ItemInnerSpacing.x;
			}
			ImGui::RenderTextEllipsis(
				ImGui::GetWindowDrawList(),
				titlePosition,
				{ layout.titleMaxX, start.y + rowHeight },
				layout.titleMaxX,
				a_options.title,
				nullptr,
				&titleSize);
			ImGui::Dummy({ maxX - start.x, rowHeight });
		}
		const auto rowBottom = ImGui::GetItemRectMax().y;
		std::optional<size_t> pressed;
		auto positionX = layout.actionsMinX;
		for (size_t index = 0; index < a_options.buttons.size(); ++index)
		{
			const auto& button = a_options.buttons[index];
			ImGui::PushID(button.id);
			if (DrawEnabled(
					button.enabled,
					[&]() noexcept {
						return DrawCompactChromeButton(
							"##DearModdingUI.TitleRowButton",
							{
								positionX,
								RowContentY(
									start.y,
									rowBottom - start.y,
									buttonExtent)
							},
							{ button.width, buttonExtent },
							button.glyph,
							button.glyph ? nullptr : button.fallbackLabel,
							button.tooltip,
							button.glyph ?
								IconColor(ImGui::GetColorU32(ImGuiCol_Text)) :
								ImGui::GetColorU32(ImGuiCol_Text),
							button.active,
							glyphSize);
					}))
				pressed = index;
			ImGui::PopID();
			positionX += button.width + ImGui::GetStyle().ItemSpacing.x;
		}
		auto contentBottom = rowBottom;
		if (a_options.summary && *a_options.summary)
		{
			PlaceRowContent({
				start.x,
				contentBottom + ImGui::GetStyle().ItemInnerSpacing.y
			});
			auto color = Theme::kFullPalette[ImGuiCol_Text];
			color.w *= Theme::kVersionTextOpacity;
			const Theme::FontGuard font{ Theme::FontRole::kSubtext };
			ImGui::PushStyleColor(ImGuiCol_Text, color);
			ImGui::TextWrapped("%s", a_options.summary);
			ImGui::PopStyleColor();
			contentBottom = ImGui::GetItemRectMax().y;
		}
		if (a_options.drawSeparator)
		{
			ImGui::SetCursorScreenPos({
				start.x,
				contentBottom + ImGui::GetStyle().ItemSpacing.y
			});
			ImGui::SeparatorEx(
				ImGuiSeparatorFlags_Horizontal,
				SeparatorThickness());
			Theme::SectionSpacing();
		}
		return pressed;
	}

	float SettingsActionButtonExtent() noexcept
	{
		return TitleBarButtonExtent(
			ImGui::GetFontSize(),
			TitleBarButtonPadding());
	}

	namespace
	{
		// A std::string lent as a growable text buffer that stays within a limit.
		class StringBuffer
		{
		public:
			StringBuffer(const std::string& a_text, std::optional<size_t> a_maximumBytes) :
				m_limit(a_maximumBytes.value_or(kCapacityLimit - 1))
			{
				// ImGui indexes the buffer with int, and the terminator takes a byte.
				if (m_limit >= kCapacityLimit ||
					a_text.size() > m_limit ||
					a_text.find('\0') != std::string::npos)
				{
					m_result = DMUI_RESULT_INVALID_ARGUMENT;
					return;
				}
				m_storage = a_text;
				m_storage.resize((std::min)(a_text.size() + kSlack, m_limit) + 1);
				m_native = Support::MakeSized<DMUI_TextBuffer>();
				m_native.data = m_storage.data();
				m_native.capacity = m_storage.size();
				m_native.resize = &Resize;
				m_native.userData = this;
			}

			StringBuffer(const StringBuffer&) = delete;
			StringBuffer& operator=(const StringBuffer&) = delete;

			[[nodiscard]] DMUI_Result Result() const noexcept { return m_result; }
			[[nodiscard]] DMUI_TextBuffer& Native() noexcept { return m_native; }
			[[nodiscard]] size_t Limit() const noexcept { return m_limit; }
			[[nodiscard]] std::string Text() const { return m_storage.c_str(); }

		private:
			static constexpr size_t kCapacityLimit{ INT_MAX };
			static constexpr size_t kSlack{ 63 };

			static DMUI_Result DMUI_CALL Resize(
				void* a_userData,
				size_t a_minimumCapacity,
				char** a_data,
				size_t* a_capacity) noexcept
			{
				auto& self = *static_cast<StringBuffer*>(a_userData);
				if (a_minimumCapacity > self.m_limit + 1)
					return DMUI_RESULT_BUFFER_TOO_SMALL;
				try
				{
					if (a_minimumCapacity > self.m_storage.size())
						self.m_storage.resize((std::min)(
							(std::max)(a_minimumCapacity, self.m_storage.size() * 2),
							self.m_limit + 1));
				}
				catch (...)
				{
					return DMUI_RESULT_RESOURCE_EXHAUSTED;
				}
				*a_data = self.m_storage.data();
				*a_capacity = self.m_storage.size();
				return DMUI_RESULT_OK;
			}

			std::string m_storage;
			DMUI_TextBuffer m_native{};
			size_t m_limit;
			DMUI_Result m_result{ DMUI_RESULT_OK };
		};
	}

	bool DrawSearchInput(
		const char* a_id,
		const char* a_hint,
		char* a_buffer,
		size_t a_capacity) noexcept
	{
		auto buffer = Support::MakeSized<DMUI_TextBuffer>();
		buffer.data = a_buffer;
		buffer.capacity = a_capacity;
		bool changed{};
		return DrawSearchInput(
				   a_id,
				   a_hint,
				   buffer,
				   changed) == DMUI_RESULT_OK &&
			changed;
	}

	DMUI_Result DrawSearchInput(
		const char* a_id,
		const char* a_hint,
		DMUI_TextBuffer& a_buffer,
		bool& a_changed,
		size_t a_maximumBytes) noexcept
	{
		a_changed = false;
		if (!a_id || !a_hint)
			return DMUI_RESULT_INVALID_ARGUMENT;

		ImGui::PushID(a_id);
		DMUI_Result result{};
		{
			const SearchFrame frame;
			result = DrawTextInput(
				"##search", a_hint, a_buffer, a_changed, a_maximumBytes);
		}
		ImGui::PopID();
		return result;
	}

	DMUI_Result DrawSearchInput(
		const char* a_id,
		const char* a_hint,
		std::string& a_search,
		std::optional<size_t> a_maximumBytes) noexcept
	{
		if (!a_id || !a_hint)
			return DMUI_RESULT_INVALID_ARGUMENT;

		try
		{
			StringBuffer candidate{ a_search, a_maximumBytes };
			if (candidate.Result() != DMUI_RESULT_OK)
				return candidate.Result();

			bool changed{};
			const auto result = DrawSearchInput(
				a_id, a_hint, candidate.Native(), changed, candidate.Limit());
			if (result != DMUI_RESULT_OK || !changed)
				return result;
			a_search = candidate.Text();
			return DMUI_RESULT_OK;
		}
		catch (const std::bad_alloc&)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	float SettingsActionButtonWidth(
		SettingsAction a_action,
		const char* a_fallbackLabel,
		float a_buttonExtent) noexcept
	{
		const auto presentation = ResolveSettingsActionButtonPresentation(
			a_action,
			HasIconGlyph(SettingsActionGlyph(a_action)));
		const auto labelWidth = a_fallbackLabel ?
			ImGui::CalcTextSize(a_fallbackLabel).x :
			0.0f;
		return a_action == SettingsAction::kReset ?
			SettingsTable::ResolveResetColumnWidth(
				!presentation.useTextFallback,
				labelWidth,
				a_buttonExtent,
				ImGui::GetStyle().FramePadding.x) :
			ActionButtonWidth(
				!presentation.useTextFallback,
				labelWidth,
				a_buttonExtent,
				ImGui::GetStyle().FramePadding.x);
	}

	bool DrawSettingsActionButton(
		const char* a_id,
		const ImVec2& a_origin,
		const ImVec2& a_size,
		SettingsAction a_action,
		const char* a_fallbackLabel,
		const char* a_tooltip,
		bool a_enabled) noexcept
	{
		const auto presentation = ResolveSettingsActionButtonPresentation(
			a_action,
			HasIconGlyph(SettingsActionGlyph(a_action)));
		return DrawEnabled(
			a_enabled,
			[&]() noexcept {
				return DrawCompactChromeButton(
					a_id,
					a_origin,
					a_size,
					presentation.glyph,
					presentation.useTextFallback ? a_fallbackLabel : nullptr,
					a_tooltip,
					presentation.useTextFallback ?
						ImGui::GetColorU32(ImGuiCol_Text) :
						IconColor(ImGui::GetColorU32(ImGuiCol_Text)));
			});
	}

	void DrawCollapsingSectionHeader(
		const char* a_key,
		const char* a_text,
		char32_t a_glyph,
		bool& a_expanded,
		size_t a_count) noexcept
	{
		DrawRuledHeading({
			.key = a_key,
			.text = a_text,
			.glyph = a_glyph,
			.count = a_count,
			.expanded = &a_expanded
		});
	}

	void DrawBulletText(const char* a_text) noexcept
	{
		ImGui::Bullet();
		ImGui::TextWrapped("%s", a_text ? a_text : "");
	}

	void DrawSectionHeader(std::string_view a_key, const char* a_english) noexcept
	{
		DrawSectionHeader(
			Localization::Text(a_key, a_english),
			ResolveIconGlyph(IconKind::kCategory, {}, a_english));
	}

	void DrawSectionHeader(const char* a_text, char32_t a_glyph) noexcept
	{
		DrawRuledHeading({
			.text = a_text,
			.glyph = a_glyph
		});
	}
}
