#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>

// Calls not built yet: as for a newer minor, nothing opens and no end follows.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		[[nodiscard]] DMUI_Result Unsupported(DMUI_ClientHandle a_client) noexcept
		{
			const auto call = Enter(a_client);
			return call.Refused() ? call.result : DMUI_RESULT_UNSUPPORTED_ABI;
		}
	}

	DMUI_Result DMUI_CALL Field(
		DMUI_ClientHandle a_client,
		const char*,
		void*,
		uint32_t,
		const DMUI_FieldOptions*,
		DMUI_FieldResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL Canvas(
		DMUI_ClientHandle a_client,
		const DMUI_CanvasDescriptor*,
		DMUI_CanvasResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL Draw(
		DMUI_ClientHandle a_client,
		DMUI_DrawTarget,
		const void*,
		size_t) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL AcquireImGui(
		DMUI_ClientHandle a_client,
		const DMUI_ImGuiRequest*,
		DMUI_ImGuiAccess*) noexcept
	{
		return Unsupported(a_client);
	}
}
