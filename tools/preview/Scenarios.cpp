#include "Scenarios.h"

#include "Catalog.h"
#include "PreviewOptions.h"

#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <Support/KeyCatalog.h>

#include <imgui/imgui.h>

#include <Windows.h>

#include <algorithm>

// The kit's example plugin, registered the way a mod registers itself.
void InitializeDearModdingUI();

namespace DearModdingUIPreview
{
	using namespace DearModdingUI;

	bool Scenarios::Register(
		const PreviewOptions& a_options,
		std::wstring& a_error) noexcept
	{
		try
		{
			if (a_options.abi2Mod)
			{
				const auto mod = LoadLibraryW(a_options.abi2Mod->c_str());
				const auto load = mod ?
					reinterpret_cast<void (*)()>(GetProcAddress(mod, "LoadMod")) : nullptr;
				if (!load)
				{
					a_error = L"The ABI 2 mod could not load.";
					return false;
				}
				load();
			}
			else
				InitializeDearModdingUI();
			RegisterPreviewCatalog();
			RegisterMCM(a_options);
			if (a_options.navigationOverride)
				RegisterNavigationStress();
			if (a_options.syntheticHealth)
				RegisterSyntheticHealth();
			m_pressedActions = a_options.pressedActions;
			m_captureHotkey = a_options.hotkeyState == "capture";
			if (a_options.hotkeyState)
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

	void Scenarios::PrepareInput(std::optional<uint32_t> a_frame) const
	{
		if (a_frame == 5u)
			for (const auto& action : Actions::Registered())
				if (std::ranges::contains(m_pressedActions, action.id))
					Actions::Press(action.handle);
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

	bool Scenarios::ValidateCapture(std::wstring& a_error) const
	{
		if (m_captureHotkey && !Actions::IsCapturing())
		{
			a_error = L"The controller input did not start a binding capture.";
			return false;
		}
		return true;
	}
}
