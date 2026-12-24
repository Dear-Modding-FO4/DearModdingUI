#include <Platform/input/BindingCapture.h>
#include <Platform/input/EngineKeys.h>
#include <Support/KeyCatalog.h>

#include <Windows.h>

namespace DearModdingUI::EngineKeys
{
	namespace
	{
		int BindingCode(unsigned key) noexcept
		{
			switch (key)
			{
			case VK_MBUTTON: return KeyCatalog::kMouseButtonOffset + 2;
			case VK_XBUTTON1: return KeyCatalog::kMouseButtonOffset + 3;
			case VK_XBUTTON2: return KeyCatalog::kMouseButtonOffset + 4;
			case VK_SHIFT:
			case VK_CONTROL:
			case VK_MENU:
			case VK_LWIN:
			case VK_RWIN:
				return 0;
			}
			if (IsModifier(key))
				return 0;
			const auto codes = ToHotkeyCode(key);
			return codes.count && IsHostBindableKey(codes.values[0]) ?
				static_cast<int>(codes.values[0]) : 0;
		}
	}

	bool BindingKeys::EscapeDown() const noexcept
	{
		return down[VK_ESCAPE];
	}

	std::optional<BindingPress> BindingKeys::PressedSince(const BindingKeys& previous) const noexcept
	{
		const auto pressed = down & ~previous.down;
		const auto modifiers = static_cast<int>(
			(down[VK_SHIFT] ? kHotkeyModifierShift : 0) |
			(down[VK_CONTROL] ? kHotkeyModifierControl : 0) |
			(down[VK_MENU] ? kHotkeyModifierAlt : 0));
		for (unsigned key = 1; key < pressed.size(); ++key)
		{
			if (!pressed[key])
				continue;
			if (const auto code = BindingCode(key))
				return BindingPress{ code, modifiers };
		}
		return std::nullopt;
	}

	std::optional<BindingKeys> ReadBindingKeys() noexcept
	{
		DWORD process{};
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		if (process != GetCurrentProcessId())
			return std::nullopt;
		BindingKeys keys;
		for (int key = 1; key < 256; ++key)
			keys.down[key] = (GetAsyncKeyState(key) & 0x8000) != 0;
		return keys;
	}
}
