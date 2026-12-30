#pragma once

#include <DearModdingUI/host/Actions.h>

#include <imgui/imgui.h>

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace DearModdingUI::EngineKeys
{
	inline constexpr uint32_t kVirtualKeyLeftShift = 0xA0;
	inline constexpr uint32_t kVirtualKeyRightMenu = 0xA5;

	[[nodiscard]] constexpr bool IsModifier(uint32_t a_virtualKey) noexcept
	{
		return a_virtualKey >= kVirtualKeyLeftShift && a_virtualKey <= kVirtualKeyRightMenu;
	}

	// Hotkey codes for one engine key; Enter maps to two.
	struct HotkeyCodes
	{
		std::array<uint32_t, 2> values{};
		size_t count{ 0 };

		[[nodiscard]] const uint32_t* begin() const noexcept { return values.data(); }
		[[nodiscard]] const uint32_t* end() const noexcept { return values.data() + count; }
	};

	// A null layout selects the calling thread's layout.
	[[nodiscard]] HotkeyCodes ToHotkeyCode(uint32_t a_virtualKey, void* a_layout = nullptr) noexcept;

	struct HotkeyOutcome
	{
		bool consumed{ false };
		bool toggle{ false };
		bool dropped{ false };
	};
	// Offers one key to the hotkeys; any of its codes can take it.
	[[nodiscard]] HotkeyOutcome RouteHotkeys(
		const HotkeyCodes& a_codes,
		uint32_t a_modifiers,
		bool a_pressed,
		bool a_repeat) noexcept;
	// A text field keeps these before any hotkey.
	[[nodiscard]] bool IsTextEditChord(uint32_t a_virtualKey, uint32_t a_modifiers) noexcept;
	[[nodiscard]] ImGuiKey ToImGuiKey(uint32_t a_virtualKey, void* a_layout = nullptr) noexcept;
	// The engine code a host hotkey code is reported as; zero for none.
	[[nodiscard]] uint32_t ToEngineCode(uint32_t a_hotkeyCode, void* a_layout = nullptr) noexcept;
	// Names an engine code: a virtual key, or a mouse or gamepad macro code.
	[[nodiscard]] std::string_view Label(uint32_t a_engineCode) noexcept;

	enum class Edge : uint8_t
	{
		kPress,
		kHold,
		kRelease
	};

	// Zero value releases; zero held time is the first press.
	[[nodiscard]] constexpr Edge ClassifyEdge(float a_value, float a_heldDownSecs) noexcept
	{
		if (a_value == 0.0F)
			return Edge::kRelease;
		return a_heldDownSecs == 0.0F ? Edge::kPress : Edge::kHold;
	}

	struct KeyEdge
	{
		uint32_t virtualKey;
		Edge edge;
	};

	// Modifier state from the engine queue, independent of any window message.
	class ModifierShadow
	{
	public:
		void Apply(uint32_t a_virtualKey, Edge a_edge) noexcept;
		// Poll sorts by key code, so modifiers must land first.
		void FoldBatch(std::span<const KeyEdge> a_batch) noexcept;
		void Reset() noexcept { m_down.reset(); }

		[[nodiscard]] uint32_t Mask() const noexcept;

	private:
		std::bitset<kVirtualKeyRightMenu - kVirtualKeyLeftShift + 1> m_down;
	};
}
