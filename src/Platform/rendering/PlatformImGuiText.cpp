// CommonLib declarations must precede the Windows SDK macros.
#include <REX/REX.h>

#include "PlatformImGuiInternal.h"

#include <Platform/input/CursorLoader.h>
#include <Platform/input/EngineFocus.h>
#include <Platform/input/EngineKeys.h>
#include <Platform/input/GameInput.h>
#include <Platform/input/ThreadMessageTap.h>
#include <DearModdingUI/host/Actions.h>

#include <imgui/imgui.h>

#include <array>
#include <atomic>
#include <mutex>

namespace DearModdingUI::PlatformImGuiDetail
{
	using namespace std::literals;

	namespace
	{
		constexpr size_t kTextCapacity = 64;

		// The tap fills this on the window thread; the frame drains it.
		struct TextQueue
		{
			std::mutex mutex;
			std::array<char16_t, kTextCapacity> units{};
			size_t count{ 0 };
		};

		TextQueue s_text;
		std::atomic<bool> s_wantsText{ false };
		std::atomic<bool> s_editingText{ false };

		void Enqueue(char16_t a_unit) noexcept
		{
			const std::scoped_lock lock{ s_text.mutex };
			if (s_text.count < s_text.units.size())
				s_text.units[s_text.count++] = a_unit;
		}

		bool ClaimsKeyDown(uint32_t a_virtualKey) noexcept
		{
			if (!EngineFocus::Active())
				return false;
			RefreshHotkeyContext();
			const auto modifiers = GameInput::HeldModifiers();
			if (IsTextEditKey(a_virtualKey, modifiers))
				return false;
			for (const auto code : EngineKeys::ToHotkeyCode(a_virtualKey))
			{
				if (Actions::WouldActOn(code, modifiers))
					return true;
			}
			return false;
		}

		// A hotkey's own character never reaches the menu or the game.
		bool RouteText(char16_t a_unit, bool a_claimed) noexcept
		{
			if (a_claimed)
				return true;
			if (!Context().drawingEnabled.load(std::memory_order_acquire))
				return false;
			Enqueue(a_unit);
			return s_wantsText.load(std::memory_order_acquire);
		}

		void ApplySetCursor(void* a_window, uint32_t a_hitTest) noexcept
		{
			const ContextLock lock;
			(void)DearModdingUI::CursorLoader::ApplySetCursor(a_window, a_hitTest);
		}
	}

	void DrainTextInputLocked() noexcept
	{
		std::array<char16_t, kTextCapacity> units;
		size_t count;
		{
			const std::scoped_lock lock{ s_text.mutex };
			units = s_text.units;
			count = std::exchange(s_text.count, size_t{ 0 });
		}
		if (!count || !ImGui::GetCurrentContext())
			return;
		auto& io = ImGui::GetIO();
		for (size_t index = 0; index < count; ++index)
			io.AddInputCharacterUTF16(units[index]);
	}

	void ClearTextInput() noexcept
	{
		const std::scoped_lock lock{ s_text.mutex };
		s_text.count = 0;
	}

	void PublishTextCapture(bool a_wantsText, bool a_editingText) noexcept
	{
		s_wantsText.store(a_wantsText, std::memory_order_release);
		s_editingText.store(a_editingText, std::memory_order_release);
	}

	bool IsTextEditKey(uint32_t a_virtualKey, uint32_t a_modifiers) noexcept
	{
		if (!Context().drawingEnabled.load(std::memory_order_acquire) ||
			!s_editingText.load(std::memory_order_acquire))
			return false;
		if (a_modifiers == (kHotkeyModifierControl | kHotkeyModifierShift))
			return a_virtualKey == 'Z';
		return a_modifiers == kHotkeyModifierControl &&
			"ACVXYZ"sv.contains(static_cast<char>(a_virtualKey));
	}
}

namespace DearModdingUI::PlatformImGui
{
	void InstallThreadTap() noexcept
	{
		using namespace PlatformImGuiDetail;
		static std::atomic<bool> s_attempted{ false };
		if (s_attempted.load(std::memory_order_acquire) || !EngineFocus::OnUiThread() ||
			s_attempted.exchange(true, std::memory_order_acq_rel))
			return;

		const auto thread = GetCurrentThreadId();
		const auto installed = ThreadMessageTap::Install(
			{ &ClaimsKeyDown, &RouteText, &ApplySetCursor });
		if (installed)
			REX::INFO("DearModdingUI: message tap installed on window thread {}"sv, thread);
		else
			REX::ERROR("DearModdingUI: message tap unavailable on window thread {}"sv, thread);
		GameInput::PublishThreadTapHealth(thread, installed);
	}
}
