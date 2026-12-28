#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/ShortcutChord.h>
#include <DearModdingUI/host/PointerRouting.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/presentation/Units.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

// Questions answer in a hidden scope too, except hover and shortcuts.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		constexpr size_t kMaxChordBytes{ 31 };
	}

	DMUI_Result DMUI_CALL IsHovered(
		DMUI_ClientHandle a_client,
		const DMUI_HoverOptions* a_options,
		uint32_t* a_hovered) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (!Clear(a_hovered) || !ReadOptions(a_options))
			return DMUI_RESULT_INVALID_ARGUMENT;
		// A disabled piece still shows its tooltip, so it still reports hover.
		if (call.draw)
			*a_hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) ? 1u : 0u;
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL SetDefaultFocus(DMUI_ClientHandle a_client) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (call.draw)
			ImGui::SetItemDefaultFocus();
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL Shortcut(
		DMUI_ClientHandle a_client,
		const char* a_chord,
		DMUI_UIShortcutFlags a_flags,
		uint32_t* a_pressed) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (!Clear(a_pressed) || (a_flags & ~DMUI_UI_SHORTCUT_FLAGS_REPEAT) != 0)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto text = ReadString(a_chord, kMaxChordBytes, false);
		if (!text)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		const auto chord = ParseShortcutChord(*text);
		if (!chord)
			return DMUI_RESULT_UNKNOWN_CHORD;
		if (call.draw)
			*a_pressed = ShortcutPressed(
							 *chord,
							 (a_flags & DMUI_UI_SHORTCUT_FLAGS_REPEAT) != 0 ?
								 ImGuiInputFlags_Repeat :
								 ImGuiInputFlags_None) ?
				1u :
				0u;
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL GetStyleMetrics(
		DMUI_ClientHandle a_client,
		DMUI_StyleMetrics* a_metrics) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto metrics = Support::MakeSized<DMUI_StyleMetrics>();
		metrics.fontSize = ImGui::GetFontSize();
		metrics.frameHeight = ImGui::GetFrameHeight();
		metrics.unit = UnitsToPixels(1.0f);
		metrics.alpha = ImGui::GetStyle().Alpha;
		metrics.frameRounding = ImGui::GetStyle().FrameRounding;
		return Support::WriteSized(a_metrics, metrics) ?
			DMUI_RESULT_OK :
			DMUI_RESULT_INVALID_ARGUMENT;
	}

	DMUI_Result DMUI_CALL GetThemeTokens(
		DMUI_ClientHandle a_client,
		DMUI_ThemeTokens* a_tokens) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		return Support::WriteSized(a_tokens, Theme::Tokens()) ?
			DMUI_RESULT_OK :
			DMUI_RESULT_INVALID_ARGUMENT;
	}

	DMUI_Result DMUI_CALL GetPointerState(
		DMUI_ClientHandle a_client,
		DMUI_PointerState* a_state) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto state = Support::MakeSized<DMUI_PointerState>();
		if (const auto frame = PointerRouting::FrameFor(RenderExecution::ActivePage()))
		{
			const auto& io = ImGui::GetIO();
			state.active = 1u;
			state.captured = io.WantCaptureMouse ? 1u : 0u;
			state.down = frame->down;
			state.pressed = frame->pressed;
			state.released = frame->released;
			state.position = { io.MousePos.x, io.MousePos.y };
			state.viewport = { io.DisplaySize.x, io.DisplaySize.y };
			state.wheel = frame->wheel;
		}
		return Support::WriteSized(a_state, state) ?
			DMUI_RESULT_OK :
			DMUI_RESULT_INVALID_ARGUMENT;
	}

	DMUI_Result DMUI_CALL GetTime(
		DMUI_ClientHandle a_client,
		DMUI_TimeInfo* a_time) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto time = Support::MakeSized<DMUI_TimeInfo>();
		time.deltaSeconds = ImGui::GetIO().DeltaTime;
		time.seconds = ImGui::GetTime();
		return Support::WriteSized(a_time, time) ?
			DMUI_RESULT_OK :
			DMUI_RESULT_INVALID_ARGUMENT;
	}
}
