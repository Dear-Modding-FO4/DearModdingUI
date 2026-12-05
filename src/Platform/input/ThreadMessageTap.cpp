#include <Platform/input/ThreadMessageTap.h>

#include <Windows.h>

#include <utility>

namespace DearModdingUI::ThreadMessageTap
{
	namespace
	{
		// Written at install, read only on the tapped thread afterwards.
		Sink s_sink{};
		HHOOK s_getMessage{ nullptr };
		HHOOK s_callWndProcRet{ nullptr };
		// Pairs a char with the key press that produced it.
		bool s_claimNextChar{ false };

		void TapChar(MSG& a_message) noexcept
		{
			const auto claimed = std::exchange(s_claimNextChar, false);
			if (!s_sink.text)
				return;
			// A Unicode WH_GETMESSAGE hook always receives UTF-16, even on ANSI windows.
			const auto unit = a_message.wParam < 0x10000 ?
				static_cast<char16_t>(a_message.wParam) :
				char16_t{ 0 };
			if (unit && s_sink.text(unit, claimed))
				a_message.message = WM_NULL;
		}

		LRESULT CALLBACK GetMessageProc(int a_code, WPARAM a_wparam, LPARAM a_lparam) noexcept
		{
			// A peek would be seen again when the message is removed.
			if (a_code == HC_ACTION && a_wparam == PM_REMOVE && a_lparam)
			{
				auto& message = *reinterpret_cast<MSG*>(a_lparam);
				switch (message.message)
				{
				case WM_KEYDOWN:
				case WM_SYSKEYDOWN:
					s_claimNextChar = s_sink.keyDown &&
						s_sink.keyDown(static_cast<uint32_t>(message.wParam));
					break;
				case WM_CHAR:
				case WM_SYSCHAR:
					TapChar(message);
					break;
				default:
					break;
				}
			}
			return CallNextHookEx(nullptr, a_code, a_wparam, a_lparam);
		}

		LRESULT CALLBACK CallWndProcRet(int a_code, WPARAM a_wparam, LPARAM a_lparam) noexcept
		{
			if (a_code == HC_ACTION && a_lparam)
			{
				const auto& message = *reinterpret_cast<const CWPRETSTRUCT*>(a_lparam);
				if (message.message == WM_SETCURSOR && s_sink.setCursor)
					s_sink.setCursor(message.hwnd, LOWORD(message.lParam));
			}
			return CallNextHookEx(nullptr, a_code, a_wparam, a_lparam);
		}
	}

	bool Install(const Sink& a_sink) noexcept
	{
		if (s_getMessage)
			return false;
		const auto thread = GetCurrentThreadId();

		// A thread hook needs the module that holds its procedure.
		HMODULE module{ nullptr };
		if (!GetModuleHandleExW(
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
					GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCWSTR>(&GetMessageProc),
				&module))
			return false;

		s_sink = a_sink;
		s_claimNextChar = false;
		s_getMessage = SetWindowsHookExW(WH_GETMESSAGE, &GetMessageProc, module, thread);
		s_callWndProcRet = SetWindowsHookExW(WH_CALLWNDPROCRET, &CallWndProcRet, module, thread);
		if (s_getMessage && s_callWndProcRet)
			return true;
		Uninstall();
		return false;
	}

	void Uninstall() noexcept
	{
		if (s_getMessage)
			UnhookWindowsHookEx(s_getMessage);
		if (s_callWndProcRet)
			UnhookWindowsHookEx(s_callWndProcRet);
		s_getMessage = nullptr;
		s_callWndProcRet = nullptr;
		s_sink = {};
	}
}
