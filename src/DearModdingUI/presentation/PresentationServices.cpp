#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/presentation/Units.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/host/RenderExecution.h>
#include "PresentationServiceOwners.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>

namespace DearModdingUI::PresentationServices
{
	namespace
	{
		inline constexpr size_t kPlotSampleLimit{ 1'000'000 };
		inline constexpr float kDefaultPlotHeightUnits{ 5.0f };
	}

	void SetDevice(ID3D11Device* a_device) noexcept
	{
		ImageResources::SetDevice(a_device);
	}

	ID3D11Device* Device() noexcept
	{
		return ImageResources::Device();
	}

	void InvalidateDevice() noexcept
	{
		SetDevice(nullptr);
		Notifications::Clear();
	}

	void BeginFrame() noexcept
	{
		DiscardFrame();
		ImageResources::PublishCompletions();
	}

	void CompleteRenderSubmission() noexcept
	{
		ImageResources::ReleaseFrameLeases();
	}

	void DiscardFrame() noexcept
	{
		ImageResources::ReleaseFrameLeases();
	}

	uint64_t DeviceGeneration() noexcept
	{
		return ImageResources::DeviceGeneration();
	}

	DMUI_Result DrawAnnotatedPlot(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_PlotDescriptor& a_plot,
		std::span<const DMUI_PlotReferenceLine> a_referenceLines,
		const char* a_overlayText) noexcept
	{
		if (!a_id || !*a_id || a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		if (!RenderExecution::IsActiveClient(a_client, true))
			return DMUI_RESULT_WRONG_THREAD;
		if (a_plot.sampleCount > kPlotSampleLimit ||
			a_referenceLines.size() > kPlotReferenceLimit ||
			(a_plot.sampleCount && !a_plot.samples) ||
			!std::isfinite(a_plot.scaleMinimum) ||
			!std::isfinite(a_plot.scaleMaximum) ||
			a_plot.scaleMaximum <= a_plot.scaleMinimum ||
			!std::isfinite(a_plot.heightUnits) ||
			a_plot.heightUnits < 0.0f)
			return DMUI_RESULT_INVALID_ARGUMENT;
		for (size_t index = 0; index < a_plot.sampleCount; ++index)
			if (!std::isfinite(a_plot.samples[index]))
				return DMUI_RESULT_INVALID_ARGUMENT;
		for (const auto& line : a_referenceLines)
			if (!std::isfinite(line.value))
				return DMUI_RESULT_INVALID_ARGUMENT;

		const auto sampleCount = static_cast<int>(a_plot.sampleCount);
		const auto sampleOffset = sampleCount ?
			static_cast<int>(a_plot.sampleOffset % a_plot.sampleCount) :
			0;
		const ImVec2 frameSize{
			ImGui::GetContentRegionAvail().x,
			UnitsToPixels(a_plot.heightUnits > 0.0f ? a_plot.heightUnits : kDefaultPlotHeightUnits)
		};
		const auto itemMinimum = ImGui::GetCursorScreenPos();
		const auto padding = ImGui::GetStyle().FramePadding;
		const ImVec2 plotMinimum{
			itemMinimum.x + padding.x,
			itemMinimum.y + padding.y
		};
		const ImVec2 plotMaximum{
			itemMinimum.x + frameSize.x - padding.x,
			itemMinimum.y + frameSize.y - padding.y
		};
		auto* drawList = ImGui::GetWindowDrawList();
		const auto visible = !ImGui::GetCurrentWindow()->SkipItems && ImGui::IsRectVisible(frameSize);
		if (visible)
		{
			// Plots are display surfaces, not input fields, so they share the panel surface.
			ImGui::RenderFrame(itemMinimum,
				{ itemMinimum.x + frameSize.x, itemMinimum.y + frameSize.y },
				ImGui::GetColorU32(Theme::PanelColor()), true,
				ImGui::GetStyle().FrameRounding);
			drawList->PushClipRect(plotMinimum, plotMaximum, true);
			for (const auto& line : a_referenceLines)
			{
				if (line.value < a_plot.scaleMinimum || line.value > a_plot.scaleMaximum)
					continue;
				const auto ratio =
					(line.value - a_plot.scaleMinimum) /
					(a_plot.scaleMaximum - a_plot.scaleMinimum);
				const auto y =
					plotMaximum.y -
					ratio * (plotMaximum.y - plotMinimum.y);
				drawList->AddLineH(
					plotMinimum.x,
					plotMaximum.x,
					y,
					ImGui::GetColorU32(Theme::UnpackRGBA(line.color)));
			}
			drawList->PopClipRect();
		}

		// Keep ImGui's sampling, hover, and item behavior without repainting the frame.
		ImGui::PushID(a_id);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4{});
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
		const auto toned = a_plot.tone != DMUI_TONE_INHERIT && a_plot.tone < DMUI_TONE_COUNT;
		if (toned)
			ImGui::PushStyleColor(ImGuiCol_PlotLines, Theme::ToneColor(a_plot.tone));
		ImGui::PlotLines("##Plot", a_plot.samples, sampleCount, sampleOffset,
			nullptr, a_plot.scaleMinimum, a_plot.scaleMaximum, frameSize);
		if (toned)
			ImGui::PopStyleColor();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
		ImGui::PopID();
		if (visible && a_overlayText && *a_overlayText)
		{
			const auto wrapWidth = (std::max)(1.0f, plotMaximum.x - plotMinimum.x - padding.x * 2.0f);
			const auto textSize = ImGui::CalcTextSize(a_overlayText, nullptr, false, wrapWidth);
			const auto width = (std::min)(textSize.x, wrapWidth);
			const ImVec2 textMinimum{
				plotMinimum.x + (plotMaximum.x - plotMinimum.x - width) * 0.5f,
				plotMinimum.y + padding.y
			};
			const ImVec2 textMaximum{ textMinimum.x + width, textMinimum.y + textSize.y };
			drawList->PushClipRect(plotMinimum, plotMaximum, true);
			drawList->AddRectFilled(
				{ textMinimum.x - padding.x, textMinimum.y - padding.y },
				{ textMaximum.x + padding.x, textMaximum.y + padding.y },
				ImGui::GetColorU32(ImGuiCol_WindowBg), ImGui::GetStyle().FrameRounding);
			drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(), textMinimum,
				ImGui::GetColorU32(ImGuiCol_Text), a_overlayText, nullptr, wrapWidth);
			drawList->PopClipRect();
		}
		return DMUI_RESULT_OK;
	}

	bool HasFrameDemand() noexcept
	{
		if (!ImageResources::HasDevice())
			return false;
		return ImageResources::HasFrameDemand() || Notifications::HasFrameDemand() ||
			Dialogs::HasFrameDemand();
	}

}
