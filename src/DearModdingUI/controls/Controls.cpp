#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Button.h>

#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/controls/TextInput.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <DearModdingUI/localization/Localization.h>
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
	namespace
	{
		inline constexpr ImVec4 kTransparentButtonChrome{ 0, 0, 0, 0 };
		inline constexpr float kCloseCrossDiagonalScale{
			0.5f / std::numbers::sqrt2_v<float>
		};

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
			DrawButtonFill(
				ImHashStr("Close", 0, a_window->ID),
				bounds,
				ResolveButtonColors(DMUI_BUTTON_STYLE_SUBTLE),
				hovered,
				held,
				a_window->DrawList);
			if (hovered)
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

	bool IsDisabledScope() noexcept
	{
		return (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
	}

	ImU32 IconColor(ImU32 a_textColor, float a_alpha) noexcept
	{
		const auto text = ImGui::ColorConvertU32ToFloat4(a_textColor);
		auto tint = IsDisabledScope() ?
			ImVec4{ text.x, text.y, text.z, 1.0f } : Theme::IconTint();
		tint.w *= text.w * a_alpha;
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

	void DrawSearchIcon(
		ImDrawList* a_drawList,
		const ImRect& a_bounds,
		float a_size,
		ImU32 a_color) noexcept
	{
		const auto center = a_bounds.GetCenter();
		const auto stroke = (std::max)(a_size * 0.095f, 1.0f);
		const auto radius = a_size * 0.29f;
		const ImVec2 lens{ center.x - a_size * 0.07f, center.y - a_size * 0.07f };
		const auto rim = radius * 0.7071f;
		const auto tip = a_size * 0.36f;
		a_drawList->AddCircle(lens, radius, a_color, 0, stroke);
		a_drawList->AddLine(
			{ lens.x + rim, lens.y + rim },
			{ center.x + tip, center.y + tip },
			a_color,
			stroke * 1.15f);
	}

	void DrawNoResults(const char* a_text) noexcept
	{
		const auto line = ImGui::GetTextLineHeight();
		const auto size = line * 2.4f;
		const auto origin = ImGui::GetCursorScreenPos();
		const auto width = ImGui::GetContentRegionAvail().x;
		DrawSearchIcon(
			ImGui::GetWindowDrawList(),
			{ origin, { origin.x + width, origin.y + size } },
			size,
			ImGui::GetColorU32(ImGuiCol_TextDisabled));
		ImGui::Dummy({ width, size });
		const auto indent = (width - ImGui::CalcTextSize(a_text).x) * 0.5f;
		ImGui::SetCursorPosX(
			ImGui::GetCursorPosX() + IM_TRUNC((std::max)(indent, 0.0f)));
		ImGui::TextUnformatted(a_text);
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

	float SeparatorThickness(float a_weight) noexcept
	{
		return ImMax(ImFloor(a_weight * Theme::Scale()), a_weight);
	}

	float BottomBarHeight(float a_rowHeight, float a_ruleWeight) noexcept
	{
		const auto& style = ImGui::GetStyle();
		return a_rowHeight + style.WindowPadding.y + SeparatorThickness(a_ruleWeight) +
			style.ItemSpacing.y;
	}

	ImRect PlaceBottomBar(float a_rowHeight, float a_ruleWeight) noexcept
	{
		const auto* window = ImGui::GetCurrentWindow();
		const auto gap = ImGui::GetStyle().WindowPadding.y;
		const auto thickness = SeparatorThickness(a_ruleWeight);
		const auto top = ImFloor(window->Rect().Max.y - gap - a_rowHeight);
		const ImRect row{
			{ window->WorkRect.Min.x, top },
			{ window->WorkRect.Max.x, top + a_rowHeight }
		};
		window->DrawList->AddRectFilled(
			{ row.Min.x, row.Min.y - gap - thickness },
			{ row.Max.x, row.Min.y - gap },
			ImGui::GetColorU32(ImGuiCol_Separator));
		PlaceRowContent(row.Min);
		return row;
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
		if ((a_flags & ImGuiWindowFlags_AlwaysAutoResize) != 0)
		{
			// Auto-sizing measures the content only and would cut a longer title.
			const auto& style = ImGui::GetStyle();
			const auto closeWidth = a_open ? ImGui::GetFontSize() + style.ItemInnerSpacing.x : 0.0f;
			const auto width = ImGui::CalcTextSize(a_name, nullptr, true).x +
				(style.FramePadding.x + closeWidth) * 2.0f;
			ImGui::SetNextWindowSizeConstraints(
				{ (std::min)(width, ImGui::GetMainViewport()->WorkSize.x * 0.9f), 0.0f },
				{ FLT_MAX, FLT_MAX });
		}
		const auto open = ImGui::IsPopupOpen(a_name);
		if (open)
			Motion::PushFade(ImGui::GetID(a_name), Motion::kPopupSeconds);
		bool visible{};
		{
			const NativeTitleButtonGuard guard;
			ImGui::PushStyleVar(
				ImGuiStyleVar_WindowBorderSize, ImGui::GetStyle().PopupBorderSize);
			visible = ImGui::BeginPopupModal(a_name, a_open, a_flags);
			ImGui::PopStyleVar();
		}
		if (visible)
			DrawRoundedCloseHighlight(ImGui::GetCurrentWindowRead());
		else if (open)
			Motion::PopFade();
		return visible;
	}

	bool BeginHostPopup(ImGuiID a_id) noexcept
	{
		const auto open = ImGui::IsPopupOpen(a_id, ImGuiPopupFlags_None);
		if (open)
			Motion::PushFade(a_id, Motion::kPopupSeconds);
		const auto visible = ImGui::BeginPopupEx(
			a_id,
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
				ImGuiWindowFlags_NoSavedSettings);
		if (open && !visible)
			Motion::PopFade();
		return visible;
	}

	void EndHostPopup() noexcept
	{
		ImGui::EndPopup();
		Motion::PopFade();
	}

	void DrawChromeButtonFace(
		ImGuiID a_id,
		const ImRect& a_bounds,
		char32_t a_glyph,
		const char* a_text,
		ImU32 a_color,
		bool a_lit,
		bool a_held,
		float a_glyphSize) noexcept
	{
		auto* drawList = ImGui::GetWindowDrawList();
		const auto lit = DrawButtonFill(
			a_id,
			a_bounds,
			ResolveButtonColors(DMUI_BUTTON_STYLE_SUBTLE),
			a_lit,
			a_held,
			drawList);
		if (IsDisabledScope())
			a_color = ImGui::GetColorU32(ImGuiCol_Text);
		a_color = ImGui::ColorConvertFloat4ToU32(Theme::WithOpacity(
			ImGui::ColorConvertU32ToFloat4(a_color),
			ImLerp(Theme::kIconRestOpacity, 1.0f, lit)));
		if (HasIconGlyph(a_glyph))
		{
			DrawCenteredIcon(
				drawList,
				a_glyph,
				a_bounds,
				a_glyphSize > 0.0f ? a_glyphSize : ImGui::GetFontSize(),
				a_color);
		}
		else if (a_text)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, a_color);
			ImGui::RenderTextClipped(
				a_bounds.Min,
				a_bounds.Max,
				a_text,
				nullptr,
				nullptr,
				{ 0.5f, 0.5f },
				&a_bounds);
			ImGui::PopStyleColor();
		}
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
		const auto hovered = ImGui::IsItemHovered();
		const ImRect bounds{
			a_origin,
			{ a_origin.x + a_size.x, a_origin.y + a_size.y }
		};
		const auto focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
		ShowPressCursor();
		DrawChromeButtonFace(
			ImGui::GetItemID(),
			bounds,
			a_glyph,
			a_text,
			a_color,
			hovered || a_active || focused,
			ImGui::IsItemActive(),
			a_glyphSize);
		if (a_tooltip && (focused || Tooltip::IsDueForLastItem()))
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
		const auto item = DrawRowItem(
			"##Row",
			a_options.selected,
			height,
			a_options.expanded ?
				ImGuiSelectableFlags_NoAutoClosePopups :
				ImGuiSelectableFlags_None);
		if (item.pressed && a_options.expanded)
			*a_options.expanded = !*a_options.expanded;
		ControllerNavigation::FocusSelectedItem(a_options.selected);
		const auto& rect = item.rect;
		auto* drawList = ImGui::GetWindowDrawList();

		const auto textColor = a_options.disabledColor.value_or(
			ImGui::ColorConvertFloat4ToU32(DisclosureColor(
				ImGui::ColorConvertU32ToFloat4(
					item.hovered ? a_options.hoveredTextColor : a_options.textColor),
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
		return item;
	}

	void DrawRuledHeading(const RuledHeadingOptions& a_options) noexcept
	{
		const auto& style = ImGui::GetStyle();
		const auto& look = Theme::kFeatureHeadingDefaults;
		const auto section = a_options.style == RuledHeadingStyle::kSection;
		const auto divider = a_options.style == RuledHeadingStyle::kDivider;
		const auto* text = a_options.text ? a_options.text : "";
		const auto origin = ImGui::GetCursorScreenPos();
		const auto maxX = origin.x + ImGui::GetContentRegionAvail().x;
		ImRect row;
		auto hovered = false;
		if (a_options.expanded)
		{
			ImGui::PushID(a_options.key);
			const auto item = DrawRowItem("##Heading", false, ImGui::GetFrameHeight(),
				ImGuiSelectableFlags_NoAutoClosePopups);
			ImGui::PopID();
			if (item.pressed)
				*a_options.expanded = !*a_options.expanded;
			hovered = item.hovered;
			row = item.rect;
		}
		else
		{
			// A divider is as tall as one that folds, so side by side they line up.
			ImGui::Dummy({ maxX - origin.x, divider ? ImGui::GetFrameHeight() :
				ImGui::GetTextLineHeight() + style.SeparatorTextPadding.y * 2.0f });
			row = { ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
		}

		const auto open = !a_options.expanded || *a_options.expanded;
		const auto color = DisclosureColor(hovered ? look.colorHovered : look.colorDefault, open);
		const auto ruleColor = ImGui::GetColorU32(ImGuiCol_Separator, section || divider ? 1.0f : 0.5f);
		const auto rule = [&](float a_minX, float a_maxX) {
			if (a_maxX > a_minX)
				ImGui::GetWindowDrawList()->AddLineH(
					a_minX, a_maxX, row.GetCenter().y, ruleColor, SeparatorThickness());
		};
		const auto gap = style.ItemSpacing.x;
		const auto textSize = ImGui::CalcTextSize(text);
		const auto titleWidth = DecideInlineIconLayout(
			HasIconGlyph(a_options.glyph), textSize.x, textSize.y, ImGui::GetFontSize(), gap)
									.contentWidth;
		char count[24]{};
		auto width = titleWidth;
		if (a_options.count)
		{
			std::snprintf(count, sizeof(count), "%zu", *a_options.count);
			width += gap + ImGui::CalcTextSize(count).x;
		}
		auto inset = section ? style.SeparatorTextPadding.x : style.FramePadding.x;
		if (divider)
			inset = (std::max)(inset, ImFloor((row.GetWidth() - width) * 0.5f));
		const auto x = row.Min.x + inset;
		if (section || divider)
			rule(row.Min.x, x - gap);
		const ImVec4 clip{ row.Min.x, row.Min.y, row.Max.x, row.Max.y };
		(void)DrawIconText(
			{ x, row.Min.y }, row.GetHeight(), a_options.glyph, text,
			ImGui::GetColorU32(color), &clip);
		if (a_options.count)
			(void)DrawIconText(
				{ x + titleWidth + gap, row.Min.y }, row.GetHeight(), {}, count,
				ImGui::GetColorU32(Theme::WithOpacity(color, look.countFactor)), &clip);
		rule(x + width + gap, row.Max.x);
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
		ImGui::SetCursorScreenPos({
			start.x,
			contentBottom + ImGui::GetStyle().ItemSpacing.y
		});
		ImGui::SeparatorEx(
			ImGuiSeparatorFlags_Horizontal,
			SeparatorThickness(a_options.ruleWeight));
		Theme::SectionSpacing();
		return pressed;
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
		const auto result = DrawSearchField(
			"##search", a_hint, a_buffer, a_changed, a_maximumBytes);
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

	float ResetButtonWidth(
		const char* a_label,
		float a_buttonExtent) noexcept
	{
		return ActionButtonWidth(
			HasIconGlyph(kResetGlyph),
			ImGui::CalcTextSize(a_label).x,
			a_buttonExtent,
			ImGui::GetStyle().FramePadding.x);
	}

	bool DrawResetButton(
		const char* a_id,
		const ImVec2& a_origin,
		const ImVec2& a_size,
		const char* a_label,
		const char* a_tooltip) noexcept
	{
		const auto hasGlyph = HasIconGlyph(kResetGlyph);
		const auto color = ImGui::GetColorU32(ImGuiCol_Text);
		return DrawCompactChromeButton(
			a_id,
			a_origin,
			a_size,
			hasGlyph ? kResetGlyph : char32_t{},
			hasGlyph ? nullptr : a_label,
			a_tooltip,
			hasGlyph ? IconColor(color) : color);
	}

	void DrawBulletText(const char* a_text) noexcept
	{
		ImGui::Bullet();
		ImGui::TextWrapped("%s", a_text ? a_text : "");
	}
}
