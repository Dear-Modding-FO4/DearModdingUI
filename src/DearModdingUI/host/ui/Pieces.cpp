#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/SizedList.h>
#include <DearModdingUI/controls/Spinner.h>
#include <DearModdingUI/controls/Units.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <cfloat>

// Single pieces: buttons, rows, bars, spinners, rules, images, and plots.
namespace DearModdingUI::UI::Bindings
{
	DMUI_Result DMUI_CALL Button(
		DMUI_ClientHandle a_client,
		const DMUI_ButtonDescriptor* a_button,
		uint32_t* a_pressed) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (!Clear(a_pressed))
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto button = Support::ReadSized(a_button);
		if (!button)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(button->id, kMaxIdBytes, true);
		const auto label = ReadString(button->label, kMaxLabelBytes, true);
		const auto icon = ReadString(button->icon, kMaxIconBytes, true);
		const auto tooltip = ReadString(button->tooltip, kMaxLabelBytes, true);
		if (!id || !label || !icon || !tooltip || (id->empty() && label->empty()))
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (!call.draw)
			return DMUI_RESULT_OK;

		return Guarded([&] {
			const Translated labelText{ *label };
			const Translated tooltipText{ *tooltip };
			ButtonSpec spec;
			// The label as passed keeps the item the same in every language.
			spec.id = id->empty() ? label->data() : id->data();
			spec.label = labelText.CStr();
			spec.glyph = ResolveIcon(*icon, labelText.IconTitle());
			spec.tooltip = tooltip->empty() ? nullptr : tooltipText.CStr();
			spec.enabled = button->enabled != 0;
			spec.style = button->style;
			*a_pressed = DrawButton(spec) ? 1u : 0u;
			return DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL Selectable(
		DMUI_ClientHandle a_client,
		const char* a_label,
		uint32_t a_selected,
		const DMUI_SelectableOptions* a_options,
		uint32_t* a_pressed) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (!Clear(a_pressed) || !ReadOptions(a_options))
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto label = ReadString(a_label, kMaxLabelBytes, false);
		if (!label)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (!call.draw)
			return DMUI_RESULT_OK;

		return Guarded([&] {
			const Translated labelText{ *label };
			const auto text = ImGui::GetColorU32(ImGuiCol_Text);
			const auto row = DrawSelectableRow({
				.id = label->data(),
				.label = labelText.CStr(),
				.selected = a_selected != 0,
				.textColor = text,
				.hoveredTextColor = text
			});
			*a_pressed = row.pressed ? 1u : 0u;
			return DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL ProgressBar(
		DMUI_ClientHandle a_client,
		float a_fraction,
		const DMUI_ProgressBarOptions* a_options) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto options = ReadOptions(a_options);
		if (!options || !std::isfinite(a_fraction))
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto overlay = ReadString(options->overlayText, kMaxLabelBytes, true);
		if (!overlay)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (!call.draw)
			return DMUI_RESULT_OK;

		return Guarded([&] {
			const Translated overlayText{ *overlay };
			const auto toned = options->tone != DMUI_TONE_INHERIT && options->tone < DMUI_TONE_COUNT;
			if (toned)
				ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Theme::ToneColor(options->tone));
			// An empty overlay keeps ImGui from writing the percentage.
			ImGui::ProgressBar(
				std::clamp(a_fraction, 0.0f, 1.0f), { -FLT_MIN, 0.0f }, overlayText.CStr());
			if (toned)
				ImGui::PopStyleColor();
			return DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL Spinner(
		DMUI_ClientHandle a_client,
		const DMUI_SpinnerDescriptor* a_spinner) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto spinner = Support::ReadSized(a_spinner);
		if (!spinner || !std::isfinite(spinner->sizeUnits) || spinner->sizeUnits < 0.0f)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(spinner->id, kMaxIdBytes, false);
		if (!id)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (call.draw)
			DrawSpinner(id->data(), UnitsToPixels(spinner->sizeUnits));
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL Separator(DMUI_ClientHandle a_client) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (call.draw)
			ImGui::Separator();
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL Spacing(DMUI_ClientHandle a_client) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (call.draw)
			ImGui::Spacing();
		return DMUI_RESULT_OK;
	}

	DMUI_Result DMUI_CALL Image(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image,
		const DMUI_ImageDrawOptions* a_options,
		uint32_t* a_drawn) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		if (!Clear(a_drawn) || a_image == DMUI_INVALID_IMAGE_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto options = ReadOptions(a_options);
		if (!options)
			return DMUI_RESULT_INVALID_ARGUMENT;
		if (!call.draw)
			return DMUI_RESULT_OK;
		return PresentationServices::DrawImage(a_client, a_image, &*options, a_drawn);
	}

	DMUI_Result DMUI_CALL Plot(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_PlotDescriptor* a_plot) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto plot = Support::ReadSized(a_plot);
		if (!plot)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(a_id, kMaxIdBytes, false);
		const auto overlay = ReadString(plot->overlayText, kMaxLabelBytes, true);
		if (!id || !overlay)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (!call.draw)
			return DMUI_RESULT_OK;

		if (plot->referenceLineCount > PresentationServices::kPlotReferenceLimit)
			return DMUI_RESULT_INVALID_ARGUMENT;

		return Guarded([&] {
			const auto lines = SizedList<DMUI_PlotReferenceLine>::Read(
				plot->referenceLines, plot->referenceLineCount);
			if (!lines)
				return DMUI_RESULT_INVALID_ARGUMENT;
			const Translated overlayText{ *overlay };
			return PresentationServices::DrawAnnotatedPlot(
				a_client,
				id->data(),
				*plot,
				lines->View(),
				overlay->empty() ? nullptr : overlayText.CStr());
		});
	}
}
