#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/Canvas.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/presentation/Units.h>
#include <Support/SizedStruct.h>

// What a page draws for itself: a reserved box and the shapes inside it.
namespace DearModdingUI::UI::Bindings
{
	DMUI_Result DMUI_CALL Canvas(
		DMUI_ClientHandle a_client,
		const DMUI_CanvasDescriptor* a_canvas,
		DMUI_CanvasResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto result = Support::MakeSized<DMUI_CanvasResult>();
		if (!Support::WriteSized(a_result, result))
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto canvas = Support::ReadSized(a_canvas);
		if (!canvas || !std::isfinite(canvas->heightUnits) || canvas->heightUnits <= 0.0f ||
			(canvas->flags & ~DMUI_CANVAS_FOCUSABLE) != 0)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(canvas->id, kMaxIdBytes, false);
		if (!id)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (!call.draw)
			return DMUI_RESULT_OK;

		const auto state = DrawCanvas({
			.id = id->data(),
			.height = UnitsToPixels(canvas->heightUnits),
			.focusable = (canvas->flags & DMUI_CANVAS_FOCUSABLE) != 0
		});
		result.hovered = state.hovered ? 1u : 0u;
		result.pressed = state.pressed ? 1u : 0u;
		result.held = state.held ? 1u : 0u;
		result.focused = state.focused ? 1u : 0u;
		result.min = state.min;
		result.max = state.max;
		result.pointer = state.pointer;
		(void)Support::WriteSized(a_result, result);
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL Draw(
		DMUI_ClientHandle a_client,
		DMUI_DrawTarget a_target,
		const void* a_commands,
		size_t a_byteCount) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (!a_commands && a_byteCount != 0)
			return DMUI_RESULT_INVALID_ARGUMENT;
		return Guarded([&] {
			return PresentationServices::DrawShapes(
				a_client,
				PageClientId(),
				a_target,
				{ static_cast<const std::byte*>(a_commands), a_byteCount },
				call.draw);
		});
	}
}
