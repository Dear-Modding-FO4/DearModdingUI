#pragma once

#include "ImGuiTestContext.h"

#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/host/UIAdapter.h>

#include <DearModdingUI/Client.h>

#include <imgui/imgui.h>

namespace vmm_tests::support::presentation
{
	class ImGuiFrame
	{
	public:
		ImGuiFrame();
		~ImGuiFrame();

		ImGuiFrame(const ImGuiFrame&) = delete;
		ImGuiFrame& operator=(const ImGuiFrame&) = delete;

	private:
		DearModdingUI::RenderExecution::Guard m_execution{
			DearModdingUI::RenderExecution::Phase::kFrameDraw
		};
		DearModdingUI::RenderExecution::ClientGuard m_client{ 1u, true };
		dmui::ui::detail::ScopedContext m_uiContext{
			&DearModdingUI::UI::API(),
			1u
		};
		ImGuiTestContext m_imgui{
			{ .disableErrorRecovery = true }
		};
	};

	class InteractiveImGui
	{
	public:
		InteractiveImGui();
		~InteractiveImGui();

		InteractiveImGui(const InteractiveImGui&) = delete;
		InteractiveImGui& operator=(const InteractiveImGui&) = delete;

		void Begin(
			ImVec2 a_mouse,
			bool a_mouseDown,
			const char* a_input = nullptr);
		void End();

	private:
		DearModdingUI::RenderExecution::Guard m_execution{
			DearModdingUI::RenderExecution::Phase::kFrameDraw
		};
		DearModdingUI::RenderExecution::ClientGuard m_client{ 1u, true };
		dmui::ui::detail::ScopedContext m_uiContext{
			&DearModdingUI::UI::API(),
			1u
		};
		ImGuiTestContext m_imgui{
			{
				.displaySize = { 640.0f, 480.0f },
				.disableInputTrickle = true,
				.disableErrorRecovery = true
			}
		};
	};
}
