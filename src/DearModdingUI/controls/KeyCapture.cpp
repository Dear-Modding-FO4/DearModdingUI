#include <DearModdingUI/controls/KeyCapture.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/IconGlyphs.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/KeyCatalog.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>

namespace DearModdingUI
{
	namespace
	{
		constexpr DMUI_KeyCaptureFlags kKnownFlags{
			DMUI_KEY_CAPTURE_ALLOW_CLEAR | DMUI_KEY_CAPTURE_READ_ONLY
		};

		[[nodiscard]] bool Present(const char* a_text) noexcept
		{
			return a_text && a_text[0] != '\0';
		}

		[[nodiscard]] bool IsBound(const char* a_binding) noexcept
		{
			return Present(a_binding) && !EqualsIgnoringCase(a_binding, "none");
		}
	}

	std::optional<HotkeyChord> DrawKeyCapture(const KeyCaptureSpec& a_capture) noexcept
	{
		// One capture runs at a time, owned by the control that started it.
		static ImGuiID captureTarget{};
		const auto id = ImGui::GetID(a_capture.id);
		std::optional<HotkeyChord> captured;
		if (captureTarget == id)
		{
			captured = Actions::TakeCapture();
			if (captured || !Actions::IsCapturing())
				captureTarget = 0;
		}
		ImGui::PushID(a_capture.id);
		const auto capturing = captureTarget == id;
		const auto hasDisplay = Present(a_capture.displayText);
		const auto bound = hasDisplay || IsBound(a_capture.binding);
		const auto warning = Present(a_capture.warning) ? a_capture.warning : nullptr;
		const auto width = ImGui::GetContentRegionAvail().x;
		const auto height = ImGui::GetFrameHeight();
		const auto clearable = bound && a_capture.allowClear && !capturing;
		const auto clearWidth = clearable ? height : 0.0f;
		const auto origin = ImGui::GetCursorScreenPos();
		const auto display = hasDisplay || !IsBound(a_capture.binding) ?
			std::string{} :
			FormatHotkeyChord(a_capture.binding);
		const auto* text = capturing ?
			(a_capture.slot == HotkeySlot::kGamepad ?
					Localization::Text("$DMUI_Controls_PressButtons", "Press buttons...") :
					Localization::Text("$DMUI_Controls_PressKeys", "Press keys...")) :
			hasDisplay ? a_capture.displayText :
			bound ? display.c_str() :
			warning ? Localization::Text("$DMUI_Controls_CheckBinding", "Check binding") :
					  HotkeyNotSetText();
		ImGui::PushStyleColor(ImGuiCol_Text, warning && !capturing ?
			Theme::StatusTextColor(DMUI_SEVERITY_WARNING) : ImGui::GetStyleColorVec4(
			bound || capturing ? ImGuiCol_Text : ImGuiCol_TextDisabled));
		ImGui::BeginDisabled(!a_capture.captureEnabled);
		// Unbind sits inside the field, so the field gives up its hover there.
		if (clearable)
			ImGui::SetNextItemAllowOverlap();
		if (DrawButtonFrame("##Capture",
				{ (std::max)(width, 1.0f), height },
				{ ImGui::GetStyleColorVec4(ImGuiCol_FrameBg),
					ImGui::GetStyleColorVec4(ImGuiCol_FrameBgHovered),
					ImGui::GetStyleColorVec4(ImGuiCol_FrameBgActive) }))
		{
			Actions::BeginCapture(a_capture.slot);
			captureTarget = id;
		}
		const ImRect bounds{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
		const ImRect textClip{ bounds.Min, { bounds.Max.x - clearWidth, bounds.Max.y } };
		ImGui::RenderTextClipped(
			bounds.Min, bounds.Max, text, text + std::strlen(text), nullptr,
			{ 0.5f, 0.5f }, &textClip);
		ImGui::EndDisabled();
		ImGui::PopStyleColor();
		if (capturing)
		{
			auto color = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
			color.w *= 0.65f + 0.25f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f);
			ImGui::GetWindowDrawList()->AddRect(
				origin, ImGui::GetItemRectMax(), ImGui::GetColorU32(color),
				ImGui::GetStyle().FrameRounding, 1.5f);
		}
		if (capturing || Tooltip::IsDueOrNavigated())
		{
			std::string lines;
			const auto add = [&lines](const char* a_line) {
				if (!Present(a_line))
					return;
				if (!lines.empty())
					lines += '\n';
				lines += a_line;
			};
			add(a_capture.tooltip);
			if (ImGui::CalcTextSize(text).x > textClip.GetWidth())
				add(text);
			add(warning);
			if (capturing)
				add(Localization::Text(
					"$DMUI_Controls_ReleaseToBind",
					"Release to bind. Esc / B cancels."));
			if (!lines.empty())
				ImGui::SetTooltip("%s", lines.c_str());
		}
		if (clearable)
		{
			ImGui::SameLine(0.0f, 0.0f);
			if (DrawCompactChromeButton("##Clear",
					{ origin.x + width - clearWidth, origin.y }, { clearWidth, height },
					PhosphorGlyph::kXCircle, "x",
					Localization::Text("$DMUI_Controls_Unbind", "Unbind"),
					ImGui::GetColorU32(ImGuiCol_Text)))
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

	DMUI_Result ValidateKeyCapture(const DMUI_KeyCaptureDescriptor& a_capture) noexcept
	{
		return (a_capture.flags & ~kKnownFlags) != 0 ||
				a_capture.slot > DMUI_KEY_CAPTURE_SLOT_GAMEPAD ?
			DMUI_RESULT_INVALID_ARGUMENT :
			DMUI_RESULT_OK;
	}

	DMUI_KeyCaptureResult DrawKeyCapture(const DMUI_KeyCaptureDescriptor& a_capture)
	{
		const auto readOnly = (a_capture.flags & DMUI_KEY_CAPTURE_READ_ONLY) != 0;
		const auto captured = DrawKeyCapture(KeyCaptureSpec{
			.id = a_capture.id,
			.binding = a_capture.binding,
			.displayText = a_capture.displayText,
			.tooltip = a_capture.tooltip,
			.warning = a_capture.warning,
			.slot = a_capture.slot == DMUI_KEY_CAPTURE_SLOT_GAMEPAD ?
				HotkeySlot::kGamepad :
				HotkeySlot::kKeyboardMouse,
			.allowClear = (a_capture.flags & DMUI_KEY_CAPTURE_ALLOW_CLEAR) != 0 && !readOnly,
			.captureEnabled = !readOnly
		});

		auto result = Support::MakeSized<DMUI_KeyCaptureResult>();
		if (!captured)
			return result;
		// Shown text stands for a binding the host cannot compare, so it counts.
		const auto input = ParseHotkeyChord(a_capture.binding ? a_capture.binding : "");
		result.changed = Present(a_capture.displayText) || !input.recognized ||
				input.chord != *captured ?
			1u :
			0u;
		result.completed = 1u;
		if (result.changed != 0)
		{
			const auto chord = SerializeHotkeyChord(*captured);
			std::memcpy(
				result.chord,
				chord.c_str(),
				(std::min)(chord.size(), sizeof(result.chord) - 1));
		}
		return result;
	}
}
