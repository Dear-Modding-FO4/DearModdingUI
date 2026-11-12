#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <Support/SizedStruct.h>

// Calls not built yet. UNSUPPORTED_ABI means what it means for a newer minor:
// nothing was drawn and no scope was opened, so the client sends no end.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		[[nodiscard]] DMUI_Result Unsupported(DMUI_ClientHandle a_client) noexcept
		{
			const auto call = Enter(a_client);
			return call.Refused() ? call.result : DMUI_RESULT_UNSUPPORTED_ABI;
		}

		[[nodiscard]] DMUI_Result UnsupportedBegin(
			DMUI_ClientHandle a_client,
			uint32_t* a_visible) noexcept
		{
			if (a_visible)
				*a_visible = 0;
			return Unsupported(a_client);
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

	DMUI_Result DMUI_CALL BeginSection(
		DMUI_ClientHandle a_client,
		const DMUI_SectionDescriptor*,
		uint32_t* a_visible) noexcept
	{
		return UnsupportedBegin(a_client, a_visible);
	}

	DMUI_Result DMUI_CALL Toggle(
		DMUI_ClientHandle a_client,
		const DMUI_ToggleDescriptor*,
		DMUI_ToggleResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL Numeric(
		DMUI_ClientHandle a_client,
		const DMUI_NumericDescriptor*,
		DMUI_NumericResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL Choice(
		DMUI_ClientHandle a_client,
		const DMUI_ChoiceDescriptor*,
		DMUI_ChoiceResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL ColorEdit(
		DMUI_ClientHandle a_client,
		const DMUI_ColorEditDescriptor*,
		DMUI_ColorEditResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL KeyCapture(
		DMUI_ClientHandle a_client,
		const DMUI_KeyCaptureDescriptor*,
		DMUI_KeyCaptureResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL Vector(
		DMUI_ClientHandle a_client,
		const DMUI_VectorDescriptor*,
		DMUI_VectorResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL StringList(
		DMUI_ClientHandle a_client,
		const DMUI_StringListDescriptor*,
		DMUI_StringListResult*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL BeginPanel(
		DMUI_ClientHandle a_client,
		const DMUI_PanelDescriptor*,
		uint32_t* a_visible) noexcept
	{
		return UnsupportedBegin(a_client, a_visible);
	}

	DMUI_Result DMUI_CALL BeginLayout(
		DMUI_ClientHandle a_client,
		const DMUI_LayoutDescriptor*,
		uint32_t* a_visible) noexcept
	{
		return UnsupportedBegin(a_client, a_visible);
	}

	DMUI_Result DMUI_CALL BeginTable(
		DMUI_ClientHandle a_client,
		const DMUI_TableDescriptor*,
		DMUI_TableResult* a_result,
		uint32_t* a_visible) noexcept
	{
		auto unsorted = Support::MakeSized<DMUI_TableResult>();
		unsorted.sortColumn = DMUI_TABLE_NO_SORT;
		(void)Support::WriteSized(a_result, unsorted);
		return UnsupportedBegin(a_client, a_visible);
	}

	DMUI_Result DMUI_CALL NextCell(
		DMUI_ClientHandle a_client,
		const DMUI_CellOptions*) noexcept
	{
		return Unsupported(a_client);
	}

	DMUI_Result DMUI_CALL BeginPopup(
		DMUI_ClientHandle a_client,
		const DMUI_PopupDescriptor*,
		uint32_t*,
		uint32_t* a_visible) noexcept
	{
		return UnsupportedBegin(a_client, a_visible);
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
