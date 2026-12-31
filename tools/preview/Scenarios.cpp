#include "Scenarios.h"

#include "Catalog.h"
#include "PreviewOptions.h"

#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <Support/KeyCatalog.h>

#include <imgui/imgui.h>

#include <Windows.h>

#include <algorithm>

// The kit's example plugin, registered the way a mod registers itself.
void InitializeDearModdingUI();

namespace DearModdingUIPreview
{
	using namespace DearModdingUI;

	namespace
	{
		// Calls the DLL's export where F4SE would send kPostPostLoad.
		[[nodiscard]] bool LoadMenu(const std::filesystem::path& a_file, std::wstring& a_error)
		{
			// Finds the DLL's own dependencies beside it.
			const auto library = LoadLibraryExW(a_file.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
			if (!library)
			{
				a_error = a_file.wstring() + L" did not load (error " +
					std::to_wstring(GetLastError()) + L").";
				return false;
			}
			const auto load = reinterpret_cast<void (*)()>(GetProcAddress(library, "DMUI_LoadPreview"));
			if (!load)
			{
				a_error = a_file.wstring() + L" does not export DMUI_LoadPreview.";
				return false;
			}
			load();
			if (!RegisteredClients().empty())
				return true;
			a_error = a_file.wstring() + L" did not connect. This preview has ABI " +
				std::to_wstring(DMUI_ABI_MAJOR) + L"." + std::to_wstring(DMUI_ABI_MINOR) + L".";
			return false;
		}
	}

	bool Scenarios::Register(
		const PreviewOptions& a_options,
		std::wstring& a_error) noexcept
	{
		try
		{
			if (a_options.menu)
			{
				if (!LoadMenu(*a_options.menu, a_error))
					return false;
			}
			else
			{
				InitializeDearModdingUI();
				RegisterPreviewCatalog();
				RegisterMCM(a_options);
			}
			if (a_options.navigationStress)
				RegisterNavigationStress();
			if (a_options.syntheticHealth)
				RegisterSyntheticHealth();
			m_pressedActions = a_options.pressedActions;
			m_inputs = a_options.inputs;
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

	void Scenarios::PlayInputs(uint32_t a_frame) const
	{
		auto& io = ImGui::GetIO();
		for (size_t index = 0; index < m_inputs.size(); ++index)
		{
			const auto& input = m_inputs[index];
			const auto start = static_cast<uint32_t>(index + 1) * kFramesPerInput;
			const auto down = a_frame == start + 2;
			const auto edge = down || a_frame == start + 4;
			switch (input.kind)
			{
			case PreviewInput::Kind::kType:
				if (a_frame == start)
					io.AddInputCharactersUTF8(input.text.c_str());
				break;
			case PreviewInput::Kind::kKey:
				// The window procedure captures Escape for a real key press.
				if (down && input.text == ImGui::GetKeyName(ImGuiKey_Escape))
					CaptureMenuEscapePress(
						CurrentInputMode(),
						PresentationServices::HasActiveDialog(),
						PresentationServices::ActiveDialogPopupId());
				if (edge)
				{
					std::string_view name{ input.text };
					if (name.starts_with("Ctrl+"))
					{
						name.remove_prefix(5);
						io.AddKeyEvent(ImGuiMod_Ctrl, down);
					}
					for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; ++key)
						if (name == ImGui::GetKeyName(static_cast<ImGuiKey>(key)))
							io.AddKeyEvent(static_cast<ImGuiKey>(key), down);
				}
				break;
			default:
				// Repeated every frame, because the platform reports the real pointer.
				if (a_frame >= start)
					io.AddMousePosEvent(input.x, input.y);
				if (edge && input.kind == PreviewInput::Kind::kClick)
					io.AddMouseButtonEvent(ImGuiMouseButton_Left, down);
			}
		}
	}

	void Scenarios::PrepareInput(std::optional<uint32_t> a_frame) const
	{
		if (a_frame == kActionFrame)
			for (const auto& action : Actions::Registered())
				if (std::ranges::contains(m_pressedActions, action.id))
					Actions::Press(action.handle);
		if (a_frame)
			PlayInputs(*a_frame);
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
