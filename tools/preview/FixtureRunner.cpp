#include "FixtureRunner.h"
#include "PreviewOptions.h"
#include "Scenarios.h"

#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <Support/KeyCatalog.h>

#include <imgui/imgui.h>


// The kit's example plugin, registered the way a mod registers itself.
void InitializeDearModdingUI();
void RegisterPreviewCatalog();

namespace DearModdingUIPreview
{
	using namespace DearModdingUI;

	bool FixtureRunner::Register(
		const PreviewOptions& a_options,
		std::wstring& a_error) noexcept
	{
		try
		{
			InitializeDearModdingUI();
			RegisterPreviewCatalog();
			RegisterMCMPreview(a_options);
			if (a_options.navigationOverride)
				RegisterNavigationStress();
			if (a_options.syntheticHealth)
				RegisterSyntheticHealth();
			m_captureHotkey = a_options.hotkeyState == "capture";
			if (a_options.screenshot && a_options.hostPage == HostPageKind::kSettings)
			{
				// The conflicting chord is the menu toggle's default.
				Actions::InitializeOverrides({
					{ "demo_lighting.console",
						a_options.hotkeyState == "conflict" ? "PadBack+PadLB+PadRB" : "PadLB+PadX" }
				}, HotkeySlot::kGamepad);
			}
			return true;
		}
		catch (...)
		{
			a_error = L"The preview clients could not register.";
			return false;
		}
	}

	void FixtureRunner::PrepareInput(std::optional<uint32_t> a_frame) const
	{
		if (!m_captureHotkey)
			return;
		ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_HasGamepad;
		// Down stops at the last control, the console's controller cell.
		if (!a_frame || *a_frame == 0 || *a_frame > kHotkeyInputFrames)
			return;
		const auto press = (*a_frame - 1) / 2;
		const auto* button = press == 0 ? "PadRB" : press <= kDownPresses ? "PadDown" : "PadA";
		ControllerNavigation::QueueButton(*KeyCatalog::Parse(button), *a_frame % 2 ? 1.0f : 0.0f);
	}

	bool FixtureRunner::ValidateCapture(std::wstring& a_error) const
	{
		if (m_captureHotkey && !Actions::IsCapturing())
		{
			a_error = L"The controller input did not start a binding capture.";
			return false;
		}
		return true;
	}
}
