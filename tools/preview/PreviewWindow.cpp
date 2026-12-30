#include "PreviewWindow.h"

#include "PreviewRenderer.h"

#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/host/Host.h>
#include <Platform/input/CursorLoader.h>
#include <Platform/input/EngineKeys.h>
#include <Platform/rendering/ImGuiPlatformTargets.h>
#include <Support/Runtime.h>

#include <imgui/backends/imgui_impl_win32.h>

#include <algorithm>
#include <filesystem>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
	HWND a_window,
	UINT a_message,
	WPARAM a_wparam,
	LPARAM a_lparam);

namespace DearModdingUIPreview
{
	using namespace DearModdingUI;

	namespace
	{
		inline constexpr wchar_t kWindowClassName[]{
			L"DearModdingUIPreviewWindow"
		};

		[[nodiscard]] std::wstring StateFile()
		{
			return (std::filesystem::path{ Support::GetRuntimeDirectory() } / L"dmui-preview.ini").wstring();
		}

		// Hotkeys take their keys before the menu does, as in the game.
		[[nodiscard]] bool HandleHotkey(uint32_t a_virtualKey, bool a_pressed, bool a_repeat) noexcept
		{
			const auto held = [](int a_key) { return GetKeyState(a_key) < 0; };
			const auto modifiers =
				(held(VK_SHIFT) ? kHotkeyModifierShift : 0u) |
				(held(VK_CONTROL) ? kHotkeyModifierControl : 0u) |
				(held(VK_MENU) ? kHotkeyModifierAlt : 0u);
			// A text field keeps its editing keys.
			if (a_pressed && ImGui::GetIO().WantTextInput && (modifiers & kHotkeyModifierControl))
				return false;
			Actions::SetContext({ CurrentInputMode(), PresentationServices::HasActiveDialog(), true });
			bool consumed{};
			for (const auto code : EngineKeys::ToHotkeyCode(a_virtualKey))
			{
				const auto result = Actions::HandleKey(code, modifiers, a_pressed, a_repeat);
				consumed |= result != HotkeyMessageResult::kPassThrough;
				if (result == HotkeyMessageResult::kMenuToggle)
					(void)SetMenuVisible(!IsMenuVisible());
			}
			return consumed;
		}
	}

	PreviewWindow::PreviewWindow(PreviewRenderer& a_renderer) noexcept :
		m_renderer(a_renderer)
	{}

	PreviewWindow::~PreviewWindow()
	{
		if (m_window)
			DestroyWindow(m_window);
		if (m_instance)
			UnregisterClassW(kWindowClassName, m_instance);
	}

	bool PreviewWindow::Create(
		std::optional<uint32_t> a_width,
		std::optional<uint32_t> a_height,
		bool a_headless,
		std::wstring& a_error)
	{
		m_rememberPlacement = !a_headless && !a_width && !a_height;
		m_instance = GetModuleHandleW(nullptr);
		WNDCLASSEXW windowClass{};
		windowClass.cbSize = sizeof(windowClass);
		windowClass.style = CS_CLASSDC;
		windowClass.lpfnWndProc = WindowProcedure;
		windowClass.hInstance = m_instance;
		windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
		windowClass.lpszClassName = kWindowClassName;
		if (!RegisterClassExW(&windowClass))
		{
			a_error = L"Could not register the preview window class.";
			return false;
		}

		const auto style = a_headless ?
			static_cast<DWORD>(WS_POPUP) :
			static_cast<DWORD>(WS_OVERLAPPEDWINDOW);
		MONITORINFO monitor{ .cbSize = sizeof(monitor) };
		GetMonitorInfoW(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), &monitor);
		const auto& screen = monitor.rcMonitor;
		RECT bounds{
			0,
			0,
			static_cast<LONG>(a_width.value_or(a_headless ? 3840 : (screen.right - screen.left) * 3 / 4)),
			static_cast<LONG>(a_height.value_or(a_headless ? 2160 : (screen.bottom - screen.top) * 3 / 4))
		};
		if (!a_headless && !AdjustWindowRectEx(&bounds, style, FALSE, 0))
		{
			a_error = L"Could not size the preview window.";
			return false;
		}
		const auto& area = monitor.rcWork;
		const auto width = bounds.right - bounds.left;
		const auto height = bounds.bottom - bounds.top;
		m_window = CreateWindowExW(
			0,
			kWindowClassName,
			L"DearModdingUI Preview",
			style,
			a_headless ? 0 : (std::max)((area.left + area.right - width) / 2, area.left),
			a_headless ? 0 : (std::max)((area.top + area.bottom - height) / 2, area.top),
			width,
			height,
			nullptr,
			nullptr,
			m_instance,
			this);
		if (!m_window)
		{
			a_error = L"Could not create the preview window.";
			return false;
		}
		WINDOWPLACEMENT placement{};
		if (m_rememberPlacement && GetPrivateProfileStructW(L"Window", L"Placement",
				&placement, sizeof(placement), StateFile().c_str()))
		{
			// Windows moves it back on screen if its monitor is gone.
			if (placement.showCmd == SW_SHOWMAXIMIZED)
				m_showCommand = SW_SHOWMAXIMIZED;
			placement.showCmd = SW_HIDE;
			SetWindowPlacement(m_window, &placement);
		}
		return true;
	}

	SIZE PreviewWindow::ClientSize() const noexcept
	{
		RECT client{};
		GetClientRect(m_window, &client);
		return { client.right, client.bottom };
	}

	void PreviewWindow::Show() noexcept
	{
		ShowWindow(m_window, m_showCommand);
		UpdateWindow(m_window);
	}

	void PreviewWindow::SetImguiBackendReady(bool a_ready) noexcept
	{
		m_imguiBackendReady = a_ready;
	}

	bool PreviewWindow::PumpMessages() noexcept
	{
		MSG message{};
		while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
		{
			if (message.message == WM_QUIT)
				return false;
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}
		return true;
	}

	HWND PreviewWindow::Handle() const noexcept
	{
		return m_window;
	}

	LRESULT CALLBACK PreviewWindow::WindowProcedure(
		HWND a_window,
		UINT a_message,
		WPARAM a_wparam,
		LPARAM a_lparam)
	{
		PreviewWindow* self{};
		if (a_message == WM_NCCREATE)
		{
			const auto* creation =
				reinterpret_cast<const CREATESTRUCTW*>(a_lparam);
			self = static_cast<PreviewWindow*>(creation->lpCreateParams);
			SetWindowLongPtrW(
				a_window,
				GWLP_USERDATA,
				reinterpret_cast<LONG_PTR>(self));
		}
		else
		{
			self = reinterpret_cast<PreviewWindow*>(
				GetWindowLongPtrW(a_window, GWLP_USERDATA));
		}
		return self ?
			self->HandleMessage(
				a_window,
				a_message,
				a_wparam,
				a_lparam) :
			DefWindowProcW(a_window, a_message, a_wparam, a_lparam);
	}

	LRESULT PreviewWindow::HandleMessage(
		HWND a_window,
		UINT a_message,
		WPARAM a_wparam,
		LPARAM a_lparam)
	{
		if (a_message == WM_KILLFOCUS || (a_message == WM_ACTIVATEAPP && !a_wparam))
		{
			ControllerNavigation::Reset();
			Actions::ReleaseActiveKeys();
		}
		if (a_message == WM_SETCURSOR &&
			CursorLoader::ApplySetCursor(a_window, LOWORD(a_lparam)))
			return 1;
		namespace Platform = DearModdingUI::PlatformImGui;
		const auto keyPressed = a_message == WM_KEYDOWN || a_message == WM_SYSKEYDOWN;
		const auto keyReleased = a_message == WM_KEYUP || a_message == WM_SYSKEYUP;
		const auto escapeDecision = a_wparam == Platform::kEscapeVirtualKey && (keyPressed || keyReleased) ?
			Platform::DecideEscapeEdge(
				keyPressed,
				// Bit 30 marks a repeat only on keydown.
				keyPressed && (a_lparam & (1LL << 30)) != 0,
				CurrentInputMode() != HostInputMode::kGameplay,
				Actions::OwnsKey(Platform::kEscapeKeyCode)) :
			Platform::EscapeDecision::kForward;
		if (escapeDecision == Platform::EscapeDecision::kCapture)
		{
			Actions::Claim(Platform::kEscapeKeyCode);
			CaptureMenuEscapePress(
				CurrentInputMode(),
				PresentationServices::HasActiveDialog(),
				PresentationServices::ActiveDialogPopupId());
		}
		else if (escapeDecision == Platform::EscapeDecision::kConsumeAndRelease ||
			escapeDecision == Platform::EscapeDecision::kReleaseAndForward)
			(void)Actions::HandleKey(Platform::kEscapeKeyCode, 0, false, false);

		if (m_imguiBackendReady && (keyPressed || keyReleased) &&
			a_wparam != Platform::kEscapeVirtualKey &&
			HandleHotkey(static_cast<uint32_t>(a_wparam), keyPressed,
				keyPressed && (a_lparam & (1LL << 30)) != 0))
			return 0;

		const auto imguiHandled =
			m_imguiBackendReady &&
			ImGui_ImplWin32_WndProcHandler(
				a_window,
				a_message,
				a_wparam,
				a_lparam);
		if (escapeDecision != Platform::EscapeDecision::kForward &&
			escapeDecision != Platform::EscapeDecision::kReleaseAndForward)
			return 1;
		if (imguiHandled)
			return 1;

		switch (a_message)
		{
		case WM_SIZE:
			if (a_wparam != SIZE_MINIMIZED)
			{
				m_renderer.RequestResize(
					static_cast<uint32_t>(LOWORD(a_lparam)),
					static_cast<uint32_t>(HIWORD(a_lparam)));
			}
			return 0;
		case WM_SYSCOMMAND:
			if ((a_wparam & 0xFFF0u) == SC_KEYMENU)
				return 0;
			break;
		case WM_CLOSE:
		{
			WINDOWPLACEMENT placement{ .length = sizeof(placement) };
			if (m_rememberPlacement && GetWindowPlacement(a_window, &placement))
				WritePrivateProfileStructW(L"Window", L"Placement",
					&placement, sizeof(placement), StateFile().c_str());
			break;
		}
		case WM_DESTROY:
			PostQuitMessage(0);
			return 0;
		default:
			break;
		}
		return DefWindowProcW(a_window, a_message, a_wparam, a_lparam);
	}
}
