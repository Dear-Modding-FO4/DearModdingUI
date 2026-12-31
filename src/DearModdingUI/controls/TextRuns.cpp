#include <DearModdingUI/controls/TextRuns.h>

#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>

namespace DearModdingUI::TextRuns
{
	namespace
	{
		constexpr uint32_t kKnownFlags{
			DMUI_TEXT_SPAN_BOLD | DMUI_TEXT_SPAN_ITALIC |
			DMUI_TEXT_SPAN_UNDERLINE | DMUI_TEXT_SPAN_STRIKETHROUGH |
			DMUI_TEXT_SPAN_INTERACTIVE | DMUI_TEXT_SPAN_HAS_ROLE |
			DMUI_TEXT_SPAN_CUSTOM_FOREGROUND | DMUI_TEXT_SPAN_CUSTOM_BACKGROUND
		};
		// Tone backgrounds reuse text colors, so they tint rather than cover.
		constexpr float kToneBackgroundAlpha{ 0.35f };

		[[nodiscard]] constexpr uint32_t ForbiddenFlags(Consumer a_consumer) noexcept
		{
			switch (a_consumer)
			{
			case Consumer::kText:
				return DMUI_TEXT_SPAN_INTERACTIVE;
			case Consumer::kTextView:
				return DMUI_TEXT_SPAN_HAS_ROLE;
			default:
				return DMUI_TEXT_SPAN_INTERACTIVE | DMUI_TEXT_SPAN_HAS_ROLE;
			}
		}

		[[nodiscard]] ImU32 ToneColor(DMUI_Tone a_tone, float a_alpha) noexcept
		{
			auto color = Theme::ToneColor(a_tone);
			color.w *= a_alpha;
			return ImGui::GetColorU32(color);
		}

		[[nodiscard]] ImU32 Packed(uint32_t a_rgba) noexcept
		{
			return ImGui::GetColorU32(Theme::UnpackRGBA(a_rgba));
		}

		void FillRect(
			ImDrawList& a_drawList, const ImVec4& a_clip, float a_x0, float a_y0,
			float a_x1, float a_y1, ImU32 a_color) noexcept
		{
			const auto left = (std::max)(a_x0, a_clip.x);
			const auto top = (std::max)(a_y0, a_clip.y);
			const auto right = (std::min)(a_x1, a_clip.z);
			const auto bottom = (std::min)(a_y1, a_clip.w);
			if (left < right && top < bottom)
				a_drawList.AddRectFilled({ left, top }, { right, bottom }, a_color);
		}

		void DrawGlyphs(
			ImDrawList& a_drawList, const Run& a_run, ImVec2 a_position,
			const ImVec4& a_clip) noexcept
		{
			const auto& style = a_run.style;
			const auto first = a_drawList.VtxBuffer.Size;
			const auto draw = [&](float a_offset) {
				a_drawList.AddText(
					style.font, style.size, { a_position.x + a_offset, a_position.y },
					style.color, a_run.begin, a_run.end, 0.0f, &a_clip);
			};
			draw(0.0f);
			if (style.embolden)
				draw((std::max)(1.0f, std::round(style.size / 24.0f)));
			if (!style.slant)
				return;
			constexpr float kSlant{ 0.2f };
			const auto baseline =
				a_position.y + style.font->GetFontBaked(style.size)->Ascent;
			for (auto index = first; index < a_drawList.VtxBuffer.Size; ++index)
			{
				auto& position = a_drawList.VtxBuffer[index].pos;
				position.x += (baseline - position.y) * kSlant;
			}
		}
	}

	DMUI_Result Validate(
		Consumer a_consumer,
		std::string_view a_text,
		std::span<const DMUI_TextSpan> a_spans) noexcept
	{
		const auto forbidden = ForbiddenFlags(a_consumer);
		size_t previousEnd{};
		for (const auto& span : a_spans)
		{
			if ((span.flags & ~kKnownFlags) != 0 || (span.flags & forbidden) != 0 ||
				((span.flags & DMUI_TEXT_SPAN_HAS_ROLE) && !Theme::IsFontRole(span.role)) ||
				span.offset < previousEnd || span.offset > a_text.size() ||
				span.length > a_text.size() - span.offset ||
				!IsUtf8Boundary(a_text.data(), a_text.size(), span.offset) ||
				!IsUtf8Boundary(a_text.data(), a_text.size(), span.offset + span.length))
				return DMUI_RESULT_INVALID_ARGUMENT;
			previousEnd = span.offset + span.length;
		}
		return DMUI_RESULT_OK;
	}

	Style Resolve(Consumer a_consumer, const DMUI_TextSpan* a_span) noexcept
	{
		Style style{
			ImGui::GetFont(), ImGui::GetFontSize(), ImGui::GetColorU32(ImGuiCol_Text)
		};
		if (!a_span)
			return style;
		const auto flags = a_span->flags;
		if (a_consumer == Consumer::kText && (flags & DMUI_TEXT_SPAN_HAS_ROLE) != 0)
		{
			const Theme::FontGuard face{ static_cast<Theme::FontRole>(a_span->role) };
			style.font = ImGui::GetFont();
			style.size = ImGui::GetFontSize();
		}
		const auto bold = (flags & DMUI_TEXT_SPAN_BOLD) != 0;
		const auto italic = (flags & DMUI_TEXT_SPAN_ITALIC) != 0;
		if (bold || italic)
		{
			const auto face = Theme::FindStyledFace(style.font, bold, italic);
			style.font = face.font;
			style.embolden = face.embolden;
			style.slant = face.slant;
		}
		if (flags & DMUI_TEXT_SPAN_CUSTOM_FOREGROUND)
			style.color = Packed(a_span->foregroundColor);
		else if (a_span->foreground != DMUI_TONE_INHERIT)
			style.color = ToneColor(a_span->foreground, 1.0f);
		if (flags & DMUI_TEXT_SPAN_CUSTOM_BACKGROUND)
			style.background = Packed(a_span->backgroundColor);
		else if (a_span->background != DMUI_TONE_INHERIT)
			style.background = ToneColor(a_span->background, kToneBackgroundAlpha);
		style.underline = (flags & DMUI_TEXT_SPAN_UNDERLINE) != 0;
		style.strikethrough = (flags & DMUI_TEXT_SPAN_STRIKETHROUGH) != 0;
		return style;
	}

	void AppendRuns(
		Consumer a_consumer,
		const char* a_text,
		std::span<const DMUI_TextSpan> a_spans,
		size_t a_begin,
		size_t a_end,
		float a_x,
		const Style& a_normal,
		std::vector<Run>& a_runs)
	{
		auto cursor = a_begin;
		auto x = a_x;
		const auto emit = [&](size_t a_from, size_t a_to, const DMUI_TextSpan* a_span) {
			const auto width = ImGui::CalcTextSize(a_text + a_from, a_text + a_to, false).x;
			a_runs.push_back({
				a_text + a_from, a_text + a_to, x, width, 0.0f,
				a_span ? Resolve(a_consumer, a_span) : a_normal });
			x += width;
			cursor = a_to;
		};
		// Spans are sorted, so the first one ending after the range starts it.
		auto index = static_cast<size_t>(std::partition_point(
			a_spans.begin(), a_spans.end(), [a_begin](const DMUI_TextSpan& a_span) {
				return a_span.offset + a_span.length <= a_begin;
			}) - a_spans.begin());
		for (; index < a_spans.size() && a_spans[index].offset < a_end; ++index)
		{
			const auto& span = a_spans[index];
			const auto from = (std::max)(span.offset, cursor);
			const auto to = (std::min)(span.offset + span.length, a_end);
			if (from > cursor)
				emit(cursor, from, nullptr);
			if (to > from)
				emit(from, to, &span);
		}
		if (cursor < a_end)
			emit(cursor, a_end, nullptr);
	}

	void Paint(
		ImDrawList& a_drawList,
		ImVec2 a_origin,
		float a_lineHeight,
		std::span<const Run> a_runs,
		std::span<const Fill> a_fills,
		const ImVec4& a_clip) noexcept
	{
		const auto bottom = a_origin.y + a_lineHeight;
		for (const auto& run : a_runs)
		{
			if (run.style.background != 0)
				FillRect(
					a_drawList, a_clip, a_origin.x + run.x, a_origin.y,
					a_origin.x + run.x + run.width, bottom, run.style.background);
		}
		for (const auto& fill : a_fills)
			FillRect(
				a_drawList, a_clip, a_origin.x + fill.x0, a_origin.y,
				a_origin.x + fill.x1, bottom, fill.color);
		for (const auto& run : a_runs)
		{
			if (run.begin == run.end)
				continue;
			DrawGlyphs(
				a_drawList, run,
				{ a_origin.x + run.x, a_origin.y + run.textY }, a_clip);
		}
		for (const auto& run : a_runs)
		{
			if (!run.style.underline && !run.style.strikethrough)
				continue;
			const auto size = run.style.size;
			const auto thickness = (std::max)(1.0f, std::round(size / 14.0f));
			const auto top = a_origin.y + run.textY;
			const auto ascent = run.style.font->GetFontBaked(size)->Ascent;
			const auto left = a_origin.x + run.x;
			const auto right = left + run.width;
			if (run.style.underline)
			{
				const auto y = std::round(top + ascent + thickness);
				FillRect(
					a_drawList, a_clip, left, y, right, y + thickness, run.style.color);
			}
			if (run.style.strikethrough)
			{
				const auto y = std::round(top + ascent * 0.62f);
				FillRect(
					a_drawList, a_clip, left, y, right, y + thickness, run.style.color);
			}
		}
	}
}
