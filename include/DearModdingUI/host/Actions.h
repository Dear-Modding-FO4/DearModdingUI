#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <Support/KeyCatalog.h>
#include <Support/Revision.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace DearModdingUI
{
	inline constexpr uint32_t kHotkeyModifierShift{ 1u << 0 };
	inline constexpr uint32_t kHotkeyModifierControl{ 1u << 1 };
	inline constexpr uint32_t kHotkeyModifierAlt{ 1u << 2 };

	[[nodiscard]] constexpr bool IsHostBindableKey(uint32_t a_keyCode) noexcept
	{
		if (!KeyCatalog::Find(a_keyCode))
			return false;
		// Escape drives dismissal; standalone modifiers only qualify chords.
		switch (a_keyCode)
		{
		case 0x01:
		case 0x1D:
		case 0x9D:
		case 0x2A:
		case 0x36:
		case 0x38:
		case 0xB8:
		case KeyCatalog::kMouseButtonOffset:
		case KeyCatalog::kMouseButtonOffset + 1:
			return false;
		default:
			return true;
		}
	}

	enum class HotkeySlot : size_t
	{
		kKeyboardMouse,
		kGamepad
	};

	inline constexpr std::array kHotkeySlots{
		HotkeySlot::kKeyboardMouse, HotkeySlot::kGamepad
	};

	[[nodiscard]] constexpr HotkeySlot HotkeySlotForKey(uint32_t a_code) noexcept
	{
		return a_code >= KeyCatalog::kGamepadButtonOffset ?
			HotkeySlot::kGamepad : HotkeySlot::kKeyboardMouse;
	}

	struct HotkeyChord
	{
		std::array<uint32_t, 3> keys{};
		uint32_t modifiers{ 0 };

		constexpr HotkeyChord() noexcept = default;
		constexpr HotkeyChord(uint32_t a_key, uint32_t a_modifiers) noexcept :
			keys{ a_key, 0, 0 }, modifiers(a_modifiers)
		{}
		constexpr HotkeyChord(std::array<uint32_t, 3> a_keys, uint32_t a_modifiers) noexcept :
			keys(a_keys), modifiers(a_modifiers)
		{}
		[[nodiscard]] constexpr bool operator==(const HotkeyChord&) const noexcept = default;
		[[nodiscard]] constexpr auto operator<=>(const HotkeyChord&) const noexcept = default;
		[[nodiscard]] constexpr bool IsNone() const noexcept
		{
			return keys[0] == 0;
		}
		[[nodiscard]] constexpr bool FitsSlot(HotkeySlot a_slot) const noexcept
		{
			return IsNone() || HotkeySlotForKey(keys[0]) == a_slot;
		}
	};

	struct ParsedHotkeyChord
	{
		HotkeyChord chord;
		bool recognized{ false };
	};

	enum class HostInputMode : uint32_t
	{
		kGameplay,
		kOverlayFocus,
		kShell
	};

	struct HotkeyContextState
	{
		HostInputMode inputMode{ HostInputMode::kGameplay };
		bool dialogVisible{};
		// True only when the platform can affirm that no engine menu mode is active.
		bool gameplaySafe{};
	};

	enum class HotkeyMessageResult : uint32_t
	{
		kPassThrough,
		kConsumed,
		kMenuToggle,
		kConsumedPairDropped
	};

	inline constexpr size_t kHotkeyEventQueueCapacity{ 512 };

	[[nodiscard]] bool ValidHotkeyActionId(std::string_view a_id) noexcept;
	[[nodiscard]] ParsedHotkeyChord ParseHotkeyChord(std::string_view a_value) noexcept;
	[[nodiscard]] std::string SerializeHotkeyChord(HotkeyChord a_chord);
	[[nodiscard]] const char* HotkeyNotSetText() noexcept;
	[[nodiscard]] std::string FormatHotkeyChord(std::string_view a_chord);

	struct HotkeyBindingSnapshot
	{
		std::string overrideChord;
		std::string effectiveChord;
		DMUI_ActionBindingState state{ DMUI_ACTION_BINDING_UNBOUND_NEVER_SET };
	};

	struct HotkeyActionSnapshot
	{
		std::string id;
		std::string displayName;
		std::string suggestedDefaultChord;
		std::array<HotkeyBindingSnapshot, 2> bindings;
		bool registered{ false };
	};

	// One action as the shell shows it; the host fills the display name and icon.
	struct RegisteredAction
	{
		DMUI_ActionHandle handle{ DMUI_INVALID_ACTION_HANDLE };
		DMUI_ClientHandle client{ DMUI_INVALID_CLIENT_HANDLE };
		std::string clientId;
		std::string clientDisplayName;
		std::string id;
		std::string displayLabel;
		std::string iconName;
		std::string tooltip;
		int32_t sortKey{ 0 };
		bool titleBar{};
		// The page whose title it sits beside; invalid for none.
		DMUI_PageHandle page{ DMUI_INVALID_PAGE_HANDLE };
		bool enabled{ true };
		bool callbackFailed{ false };
		IconSelection iconSelection;
	};

	// Told which client's action, by id, was turned off by a failed callback.
	using ActionFailureReport = void (*)(DMUI_ClientHandle, std::string_view, DMUI_Result) noexcept;

	// Every action a client registers: one id space, one callback, one queue.
	class ActionRegistry
	{
	public:
		void InitializeOverrides(std::map<std::string, std::string> a_overrides,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		void SetReservedChord(HotkeyChord a_chord,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] DMUI_Result Register(
			DMUI_ClientHandle a_client,
			const DMUI_ActionDescriptor& a_descriptor,
			DMUI_ActionHandle& a_action,
			std::string_view a_clientId = {}) noexcept;
		[[nodiscard]] DMUI_Result Query(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action,
			DMUI_ActionBindingInfo& a_binding) const noexcept;
		[[nodiscard]] DMUI_Result Unregister(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action) noexcept;
		[[nodiscard]] DMUI_Result SetEnabled(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action,
			bool a_enabled) noexcept;
		// A button or search activation: queues one PRESSED with no release.
		void Press(DMUI_ActionHandle a_action) noexcept;
		// Quarantines everything a client registered.
		void FailClient(DMUI_ClientHandle a_client) noexcept;
		[[nodiscard]] std::vector<RegisteredAction> Registered() const noexcept;
		void SetContext(HotkeyContextState a_context) noexcept;
		// Returns how many held keys were dropped.
		size_t ReleaseActiveKeys() noexcept;
		[[nodiscard]] bool IsToggleChordHeld() const noexcept;
		void Claim(uint32_t a_keyCode) noexcept;
		[[nodiscard]] bool OwnsKey(uint32_t a_keyCode) const noexcept;
		// Predicts HandleKey for a press the engine queue has not delivered yet.
		[[nodiscard]] bool WouldActOn(uint32_t a_keyCode, uint32_t a_modifiers) const noexcept;
		void BeginCapture(HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] bool CancelCapture() noexcept;
		[[nodiscard]] std::optional<HotkeyChord> TakeCapture() noexcept;
		[[nodiscard]] bool IsCapturing() const noexcept;
		[[nodiscard]] DMUI_Result SetOverride(
			std::string_view a_id,
			std::string_view a_chord,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] bool RemoveOverride(std::string_view a_id,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] HotkeyMessageResult HandleKey(
			uint32_t a_keyCode,
			uint32_t a_modifiers,
			bool a_pressed,
			bool a_repeat) noexcept;
		void DispatchQueued(ActionFailureReport a_report = nullptr) noexcept;
		[[nodiscard]] std::vector<HotkeyActionSnapshot> Snapshot() const noexcept;
		// Advances whenever Registered() or Snapshot() may change.
		[[nodiscard]] uint64_t Revision() const noexcept;
		[[nodiscard]] std::map<std::string, std::string> Overrides(
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) const noexcept;

	private:
		struct Binding
		{
			HotkeyChord effective;
			DMUI_ActionBindingState state{ DMUI_ACTION_BINDING_UNBOUND_NEVER_SET };
		};

		struct Action
		{
			DMUI_ActionHandle handle{ DMUI_INVALID_ACTION_HANDLE };
			DMUI_ClientHandle client{ DMUI_INVALID_CLIENT_HANDLE };
			std::string clientId;
			std::string id;
			std::string displayName;
			std::string icon;
			std::string tooltip;
			int32_t sortKey{};
			DMUI_ActionFlags flags{};
			DMUI_PageHandle page{ DMUI_INVALID_PAGE_HANDLE };
			HotkeyChord suggestedDefault;
			std::string suggestedDefaultChord;
			std::array<Binding, 2> bindings;
			DMUI_ActionCallback callback{ nullptr };
			void* userData{ nullptr };
			DMUI_ActionContextPolicy contextPolicy{ DMUI_ACTION_CONTEXT_ALWAYS };
			bool enabled{ true };
			bool callbackFailed{ false };
			// Erase invalidates references, so we do not erase action slots.
			bool live{ true };
		};

		struct Event
		{
			DMUI_ActionHandle action{ DMUI_INVALID_ACTION_HANDLE };
			bool pressed{ false };
			DMUI_ActionSource source{ DMUI_ACTION_SOURCE_KEY };
		};

		struct ActiveKey
		{
			DMUI_ActionHandle action{ DMUI_INVALID_ACTION_HANDLE };
			bool queued{ false };
			bool captured{ false };
			bool toggle{ false };
			bool claimed{ false };
			HotkeySlot slot{ HotkeySlot::kKeyboardMouse };

			[[nodiscard]] bool IsOwned() const noexcept
			{
				return action != DMUI_INVALID_ACTION_HANDLE || captured || toggle || claimed;
			}
		};

		void RecomputeBindingsLocked() noexcept;
		void ReleaseKeyLocked(ActiveKey& a_active) noexcept;
		[[nodiscard]] bool ToggleChordHeldLocked() const noexcept;
		[[nodiscard]] bool ChordMatchesLocked(
			HotkeyChord a_chord, uint32_t a_keyCode, uint32_t a_modifiers) const noexcept;
		[[nodiscard]] bool ActionActsLocked(
			const Action& a_action, size_t a_slot, uint32_t a_keyCode, uint32_t a_modifiers) const noexcept;
		[[nodiscard]] Action* FindActionLocked(DMUI_ActionHandle a_action) noexcept;
		[[nodiscard]] const Action* FindActionLocked(
			DMUI_ActionHandle a_action) const noexcept;

		// Held across a callback, so Unregister on another thread waits it out.
		std::recursive_mutex m_dispatching;
		mutable std::mutex m_mutex;
		Support::Revision m_revision;
		std::vector<Action> m_actions;
		std::array<std::map<std::string, std::string>, 2> m_overrides;
		std::array<Event, kHotkeyEventQueueCapacity> m_events{};
		std::array<ActiveKey, KeyCatalog::kMaximumMacroCode> m_activeKeys{};
		std::array<bool, KeyCatalog::kMaximumMacroCode> m_heldKeys{};
		size_t m_eventHead{ 0 };
		size_t m_eventCount{ 0 };
		size_t m_reservedReleaseCount{ 0 };
		DMUI_ActionHandle m_nextAction{ 1 };
		std::array<HotkeyChord, 2> m_reservedChords;
		std::array<HotkeyChord, 2> m_heldToggleChords;
		HotkeyContextState m_context;
		bool m_capturing{ false };
		HotkeySlot m_captureSlot{ HotkeySlot::kKeyboardMouse };
		HotkeyChord m_captureKeys;
		bool m_captureValid{ true };
		std::optional<HotkeyChord> m_capture;
	};

	namespace Actions
	{
		void InitializeOverrides(std::map<std::string, std::string> a_overrides,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		void SetReservedChord(HotkeyChord a_chord,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] DMUI_Result Register(
			DMUI_ClientHandle a_client,
			const DMUI_ActionDescriptor& a_descriptor,
			DMUI_ActionHandle& a_action,
			std::string_view a_clientId = {}) noexcept;
		[[nodiscard]] DMUI_Result Query(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action,
			DMUI_ActionBindingInfo& a_binding) noexcept;
		[[nodiscard]] DMUI_Result Unregister(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action) noexcept;
		[[nodiscard]] DMUI_Result SetEnabled(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action,
			bool a_enabled) noexcept;
		void Press(DMUI_ActionHandle a_action) noexcept;
		void FailClient(DMUI_ClientHandle a_client) noexcept;
		[[nodiscard]] std::vector<RegisteredAction> Registered() noexcept;
		void SetContext(HotkeyContextState a_context) noexcept;
		// Returns how many held keys were dropped.
		size_t ReleaseActiveKeys() noexcept;
		[[nodiscard]] bool IsToggleChordHeld() noexcept;
		void Claim(uint32_t a_keyCode) noexcept;
		[[nodiscard]] bool OwnsKey(uint32_t a_keyCode) noexcept;
		[[nodiscard]] bool WouldActOn(uint32_t a_keyCode, uint32_t a_modifiers) noexcept;
		void BeginCapture(HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] bool CancelCapture() noexcept;
		[[nodiscard]] std::optional<HotkeyChord> TakeCapture() noexcept;
		[[nodiscard]] bool IsCapturing() noexcept;
		[[nodiscard]] HotkeyMessageResult HandleKey(
			uint32_t a_keyCode,
			uint32_t a_modifiers,
			bool a_pressed,
			bool a_repeat) noexcept;
		void DispatchQueued(ActionFailureReport a_report = nullptr) noexcept;
		[[nodiscard]] std::vector<HotkeyActionSnapshot> Snapshot() noexcept;
		[[nodiscard]] uint64_t Revision() noexcept;
		[[nodiscard]] std::map<std::string, std::string> Overrides(
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] DMUI_Result SetOverride(
			std::string_view a_id,
			std::string_view a_chord,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
		[[nodiscard]] bool RemoveOverride(std::string_view a_id,
			HotkeySlot a_slot = HotkeySlot::kKeyboardMouse) noexcept;
	}
}
