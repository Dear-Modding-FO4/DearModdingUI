#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>

#include <limits>

// Scopes with no content of their own, the tooltip, and the end call.
namespace DearModdingUI::UI::Bindings
{
	DMUI_Result DMUI_CALL BeginDisabled(
		DMUI_ClientHandle a_client,
		uint32_t a_disabled) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		// A filtered page still opens it, for the rows inside.
		if (!call.draw && !call.probe)
			return OpenHiddenScope(Scope::kDisabled);
		ImGui::BeginDisabled(a_disabled != 0);
		return OpenScope(Scope::kDisabled, [](uint64_t) noexcept { ImGui::EndDisabled(); });
	}

	DMUI_Result DMUI_CALL PushID(
		DMUI_ClientHandle a_client,
		const void* a_bytes,
		size_t a_length) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if ((!a_bytes && a_length != 0) ||
			a_length > static_cast<size_t>((std::numeric_limits<ptrdiff_t>::max)()))
			return OpenHiddenScope(Scope::kID, DMUI_RESULT_INVALID_ARGUMENT);
		if (!call.draw && !call.probe)
			return OpenHiddenScope(Scope::kID);
		const auto* bytes = static_cast<const char*>(a_bytes);
		ImGui::PushID(bytes, bytes + a_length);
		return OpenScope(Scope::kID, [](uint64_t) noexcept { ImGui::PopID(); });
	}

	DMUI_Result DMUI_CALL PushFont(
		DMUI_ClientHandle a_client,
		DMUI_FontRole a_role) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (a_role >= DMUI_FONT_ROLE_COUNT)
			return OpenHiddenScope(Scope::kFont, DMUI_RESULT_INVALID_ARGUMENT);
		if (!call.draw && !call.probe)
			return OpenHiddenScope(Scope::kFont);
		// A font that is not ready yet leaves the current one in place.
		if (!Theme::PushFont(static_cast<Theme::FontRole>(a_role)))
			return OpenScope(Scope::kFont);
		return OpenScope(Scope::kFont, [](uint64_t) noexcept { Theme::PopFont(); });
	}

	DMUI_Result DMUI_CALL BeginTooltip(
		DMUI_ClientHandle a_client,
		const DMUI_TooltipOptions* a_options,
		uint32_t* a_visible) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto hasVisible = Clear(a_visible);
		const auto options = ReadOptions(a_options);
		if (!hasVisible || !options ||
			(options->placement &&
				(!IsFinite(options->placement->position) || !IsFinite(options->placement->pivot))))
			return OpenHiddenScope(Scope::kTooltip, DMUI_RESULT_INVALID_ARGUMENT);
		if (!call.draw)
			return OpenHiddenScope(Scope::kTooltip);
		if (const auto* placement = options->placement)
		{
			ImGui::SetNextWindowPos(
				{ placement->position.x, placement->position.y },
				ImGuiCond_Always,
				{ placement->pivot.x, placement->pivot.y });
		}
		else if (!Tooltip::IsDueForLastItem())
			return OpenHiddenScope(Scope::kTooltip);
		if (!ImGui::BeginTooltip())
			return OpenHiddenScope(Scope::kTooltip);
		const auto opened =
			OpenScope(Scope::kTooltip, [](uint64_t) noexcept { ImGui::EndTooltip(); });
		*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
		return opened;
	}

	DMUI_Result DMUI_CALL End(
		DMUI_ClientHandle a_client,
		DMUI_UIScopeKind a_kind) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (a_kind < DMUI_UI_SCOPE_KIND_SECTION || a_kind > DMUI_UI_SCOPE_KIND_TOOLTIP)
			return DMUI_RESULT_INVALID_ARGUMENT;
		return CloseInnermostScope(static_cast<Scope>(a_kind));
	}
}
