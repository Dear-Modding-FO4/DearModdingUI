#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/TextRuns.h>
#include <DearModdingUI/controls/TextSpans.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <string>

// Drawing, measuring, and copying text.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		constexpr uint32_t kKnownOptionFlags{ DMUI_TEXT_OPTION_WRAP | DMUI_TEXT_OPTION_BULLET };
		constexpr uint32_t kMaxSpans{ 4096 };
	}

	DMUI_Result DMUI_CALL Text(
		DMUI_ClientHandle a_client,
		const char* a_text,
		size_t a_textLength,
		const DMUI_TextSpan* a_spans,
		uint32_t a_spanCount,
		const DMUI_TextOptions* a_options) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto text = ReadText(a_text, a_textLength, kMaxTextBytes);
		if (!text)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		const auto options = ReadOptions(a_options);
		if (!options || (options->flags & ~kKnownOptionFlags) != 0 || a_spanCount > kMaxSpans)
			return DMUI_RESULT_INVALID_ARGUMENT;

		return Guarded([&] {
			const auto spans = TextRuns::SpanList::Read(a_spans, a_spanCount);
			if (!spans ||
				TextRuns::Validate(TextRuns::Consumer::kText, *text, spans->View()) !=
					DMUI_RESULT_OK)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!call.draw)
				return DMUI_RESULT_OK;
			const Translated translated{ *text };
			const auto styled = spans->View();
			if (!translated.Changed() || styled.empty())
				DrawTextSpans(translated.View(), styled, *options);
			else if (styled.size() == 1 && styled[0].length == text->size())
			{
				auto whole = styled[0];
				whole.length = translated.View().size();
				DrawTextSpans(translated.View(), { &whole, 1 }, *options);
			}
			else
				// Spans inside a key style no part of its translation.
				DrawTextSpans(translated.View(), {}, *options);
			return DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL MeasureText(
		DMUI_ClientHandle a_client,
		const char* a_text,
		size_t a_textLength,
		float a_wrapWidth,
		DMUI_Vec2* a_size) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (!a_size || !std::isfinite(a_wrapWidth))
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_size = {};
		const auto text = ReadText(a_text, a_textLength, kMaxTextBytes);
		if (!text)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		return Guarded([&] {
			const Translated translated{ *text };
			const auto view = translated.View();
			const auto size = ImGui::CalcTextSize(
				view.data(),
				view.data() + view.size(),
				false,
				a_wrapWidth > 0.0f ? a_wrapWidth : -1.0f);
			*a_size = { size.x, size.y };
			return DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL SetClipboardText(
		DMUI_ClientHandle a_client,
		const char* a_text,
		size_t a_textLength) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto text = ReadText(a_text, a_textLength, kMaxClipboardBytes);
		if (!text)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		// Copying is an effect of the page, so a hidden scope skips it.
		if (!call.draw)
			return DMUI_RESULT_OK;
		return Guarded([&] {
			ImGui::SetClipboardText(std::string{ *text }.c_str());
			return DMUI_RESULT_OK;
		});
	}
}
