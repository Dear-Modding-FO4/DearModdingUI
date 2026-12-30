#include <DearModdingUI/host/Actions.h>

#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/localization/Localization.h>
#include <Support/BoundedString.h>
#include <Support/SizedStruct.h>

#include <Abi2Host.h>

#include <algorithm>
#include <cstring>
#include <new>
#include <set>

namespace DearModdingUI
{
	namespace
	{
		inline constexpr size_t kActionIdCapacity{ 128 };
		inline constexpr size_t kDisplayNameCapacity{ 256 };
		inline constexpr size_t kIconNameCapacity{ 128 };
		inline constexpr size_t kTooltipCapacity{ 1024 };
		inline constexpr DMUI_ActionFlags kKnownActionFlags{
			DMUI_ACTION_TITLE_BAR | DMUI_ACTION_BINDABLE | Abi2::kToolbarAction
		};
		inline constexpr size_t kChordCapacity{ sizeof(DMUI_ActionBindingInfo::chord) - 1 };

		[[nodiscard]] size_t ChordLength(HotkeyChord a_chord) noexcept
		{
			size_t length = 0;
			if (a_chord.modifiers & kHotkeyModifierControl)
				length += 5;
			if (a_chord.modifiers & kHotkeyModifierAlt)
				length += 4;
			if (a_chord.modifiers & kHotkeyModifierShift)
				length += 6;
			for (const auto key : a_chord.keys)
			{
				if (key)
					length += KeyCatalog::Token(key).size() + 1;
			}
			return length ? length - 1 : 4;
		}

		[[nodiscard]] bool ValidDisplayName(std::string_view a_value) noexcept
		{
			if (a_value.empty())
				return false;
			return std::ranges::none_of(a_value, [](char a_character) {
				return static_cast<unsigned char>(a_character) < 0x20u &&
					a_character != '\t';
			});
		}

		[[nodiscard]] DMUI_Result InvokeActionCpp(
			DMUI_ActionCallback a_callback,
			const DMUI_ActionEvent* a_event,
			void* a_userData) noexcept
		{
			try
			{
				return a_callback(a_event, a_userData);
			}
			catch (...)
			{
				return DMUI_RESULT_CALLBACK_FAILED;
			}
		}

		[[nodiscard]] DMUI_Result InvokeAction(
			DMUI_ActionCallback a_callback,
			const DMUI_ActionEvent* a_event,
			void* a_userData) noexcept
		{
#if defined(_MSC_VER)
			__try
			{
				return InvokeActionCpp(a_callback, a_event, a_userData);
			}
			__except (1)
			{
				return DMUI_RESULT_CALLBACK_FAILED;
			}
#else
			return InvokeActionCpp(a_callback, a_event, a_userData);
#endif
		}

		[[nodiscard]] ActionRegistry& RegistryInstance() noexcept
		{
			static ActionRegistry registry;
			return registry;
		}
	}

	bool ValidHotkeyActionId(std::string_view a_id) noexcept
	{
		if (a_id.empty() || a_id.size() > kActionIdCapacity ||
			a_id.front() == '.' || a_id.back() == '.')
			return false;
		bool namespaced = false;
		bool segmentStart = true;
		for (const auto character : a_id)
		{
			if (character == '.')
			{
				if (segmentStart)
					return false;
				namespaced = true;
				segmentStart = true;
				continue;
			}
			const auto alpha =
				(character >= 'a' && character <= 'z') ||
				(character >= 'A' && character <= 'Z');
			const auto digit = character >= '0' && character <= '9';
			if (segmentStart)
			{
				if (!alpha)
					return false;
				segmentStart = false;
			}
			else if (!alpha && !digit && character != '_' && character != '-')
				return false;
		}
		return namespaced && !segmentStart;
	}

	ParsedHotkeyChord ParseHotkeyChord(std::string_view a_value) noexcept
	{
		if (a_value.size() > kChordCapacity)
			return {};
		if (EqualsIgnoringCase(a_value, "none"))
			return { {}, true };

		HotkeyChord chord;
		size_t keyCount = 0;
		size_t start = 0;
		while (start < a_value.size())
		{
			const auto end = a_value.find('+', start);
			const auto token = a_value.substr(
				start,
				end == std::string_view::npos ? a_value.size() - start : end - start);
			if (token.empty())
				return {};
			if (EqualsIgnoringCase(token, "Shift"))
			{
				if (keyCount || (chord.modifiers & kHotkeyModifierShift))
					return {};
				chord.modifiers |= kHotkeyModifierShift;
			}
			else if (EqualsIgnoringCase(token, "Ctrl"))
			{
				if (keyCount || (chord.modifiers & kHotkeyModifierControl))
					return {};
				chord.modifiers |= kHotkeyModifierControl;
			}
			else if (EqualsIgnoringCase(token, "Alt"))
			{
				if (keyCount || (chord.modifiers & kHotkeyModifierAlt))
					return {};
				chord.modifiers |= kHotkeyModifierAlt;
			}
			else
			{
				if (keyCount == chord.keys.size())
					return {};
				const auto code = KeyCatalog::Parse(token);
				if (!code || !IsHostBindableKey(*code))
					return {};
				if (std::ranges::find(chord.keys, *code) != chord.keys.end() ||
					(keyCount && HotkeySlotForKey(*code) != HotkeySlotForKey(chord.keys[0])))
					return {};
				chord.keys[keyCount++] = *code;
			}
			if (end == std::string_view::npos)
				break;
			start = end + 1;
			if (start == a_value.size())
				return {};
		}
		if (!keyCount || (chord.modifiers && chord.FitsSlot(HotkeySlot::kGamepad)))
			return {};
		std::sort(chord.keys.begin(), chord.keys.begin() + keyCount);
		return { chord, ChordLength(chord) <= kChordCapacity };
	}

	std::string SerializeHotkeyChord(HotkeyChord a_chord)
	{
		if (a_chord.IsNone())
			return "none";
		std::string value;
		if (a_chord.modifiers & kHotkeyModifierControl)
			value += "Ctrl+";
		if (a_chord.modifiers & kHotkeyModifierAlt)
			value += "Alt+";
		if (a_chord.modifiers & kHotkeyModifierShift)
			value += "Shift+";
		for (const auto key : a_chord.keys)
		{
			if (!key)
				break;
			value += KeyCatalog::Token(key);
			value += '+';
		}
		value.pop_back();
		return value;
	}

	const char* HotkeyNotSetText() noexcept
	{
		return Localization::Text("$DMUI_Hotkeys_NotSet", "Not set");
	}

	std::string FormatHotkeyChord(std::string_view a_chord)
	{
		if (a_chord.empty())
			return HotkeyNotSetText();
		auto parsed = ParseHotkeyChord(a_chord);
		if (!parsed.recognized)
			return Localization::Text("$DMUI_Hotkeys_InvalidBinding", "Invalid binding");
		if (parsed.chord.IsNone())
			return HotkeyNotSetText();
		std::string value;
		const auto append = [&](std::string_view a_label) {
			if (!value.empty())
				value += " + ";
			value += a_label;
		};
		if (parsed.chord.modifiers & kHotkeyModifierControl)
			append("Ctrl");
		if (parsed.chord.modifiers & kHotkeyModifierAlt)
			append("Alt");
		if (parsed.chord.modifiers & kHotkeyModifierShift)
			append("Shift");
		const auto end = std::find(parsed.chord.keys.begin(), parsed.chord.keys.end(), 0u);
		std::sort(parsed.chord.keys.begin(), end, [](uint32_t a_left, uint32_t a_right) {
			const auto* left = KeyCatalog::Find(a_left);
			const auto* right = KeyCatalog::Find(a_right);
			return (left->displayOrder ? left->displayOrder : left->code) <
				(right->displayOrder ? right->displayOrder : right->code);
		});
		for (auto key = parsed.chord.keys.begin(); key != end; ++key)
		{
			const auto* entry = KeyCatalog::Find(*key);
			append(entry->shortLabel.empty() ? entry->label : entry->shortLabel);
		}
		return value;
	}

	void ActionRegistry::InitializeOverrides(
		std::map<std::string, std::string> a_overrides, HotkeySlot a_slot) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		m_overrides[static_cast<size_t>(a_slot)] = std::move(a_overrides);
		RecomputeBindingsLocked();
	}

	void ActionRegistry::SetReservedChord(HotkeyChord a_chord, HotkeySlot a_slot) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		m_reservedChords[static_cast<size_t>(a_slot)] = a_chord;
		RecomputeBindingsLocked();
	}

	DMUI_Result ActionRegistry::Register(
		DMUI_ClientHandle a_client,
		const DMUI_ActionDescriptor& a_descriptor,
		DMUI_ActionHandle& a_action,
		std::string_view a_clientId) noexcept
	{
		a_action = DMUI_INVALID_ACTION_HANDLE;
		const auto bindable = (a_descriptor.flags & DMUI_ACTION_BINDABLE) != 0;
		if (a_client == DMUI_INVALID_CLIENT_HANDLE || !a_descriptor.callback ||
			(a_descriptor.flags & ~kKnownActionFlags) != 0 ||
			(bindable &&
				a_descriptor.contextPolicy > DMUI_ACTION_CONTEXT_GAMEPLAY_UNOBSTRUCTED))
			return DMUI_RESULT_INVALID_ARGUMENT;

		try
		{
			Action action;
			action.client = a_client;
			action.clientId = a_clientId;
			action.callback = a_descriptor.callback;
			action.userData = a_descriptor.userData;
			action.flags = a_descriptor.flags;
			action.sortKey = a_descriptor.sortKey;
			action.page = a_descriptor.page;
			if (!Support::CopyBoundedString(
					a_descriptor.id,
					kActionIdCapacity,
					false,
					action.id) ||
				!ValidHotkeyActionId(action.id))
				return DMUI_RESULT_MALFORMED_ACTION_ID;
			if (!Support::CopyBoundedString(
					a_descriptor.displayName,
					kDisplayNameCapacity,
					false,
					action.displayName) ||
				!ValidDisplayName(action.displayName) ||
				!Support::CopyBoundedString(
					a_descriptor.icon,
					kIconNameCapacity,
					true,
					action.icon) ||
				!Support::CopyBoundedString(
					a_descriptor.tooltip,
					kTooltipCapacity,
					true,
					action.tooltip) ||
				!Support::ValidText(action.icon, true) ||
				!Support::ValidText(action.tooltip, true))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (bindable)
			{
				action.contextPolicy = a_descriptor.contextPolicy;
				if (!Support::CopyBoundedString(
						a_descriptor.suggestedChord,
						kChordCapacity,
						true,
						action.suggestedDefaultChord))
					return DMUI_RESULT_UNKNOWN_CHORD;
				if (action.suggestedDefaultChord.empty())
					action.suggestedDefaultChord = "none";
				const auto parsed = ParseHotkeyChord(action.suggestedDefaultChord);
				if (!parsed.recognized || !parsed.chord.FitsSlot(HotkeySlot::kKeyboardMouse))
					return DMUI_RESULT_UNKNOWN_CHORD;
				action.suggestedDefault = parsed.chord;
				action.suggestedDefaultChord = SerializeHotkeyChord(parsed.chord);
			}

			const std::scoped_lock lock{ m_mutex };
			if (std::ranges::any_of(m_actions, [&](const auto& a_existing) {
					return a_existing.live && a_existing.id == action.id;
				}))
				return DMUI_RESULT_DUPLICATE_ACTION_ID;
			if ((action.flags & DMUI_ACTION_TITLE_BAR) != 0 &&
				std::ranges::any_of(m_actions, [&](const auto& a_existing) {
					return a_existing.live && a_existing.client == a_client &&
						(a_existing.flags & DMUI_ACTION_TITLE_BAR) != 0;
				}))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (m_nextAction == DMUI_INVALID_ACTION_HANDLE)
				return DMUI_RESULT_RESOURCE_EXHAUSTED;
			action.handle = m_nextAction++;
			m_actions.push_back(std::move(action));
			RecomputeBindingsLocked();
			a_action = m_actions.back().handle;
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	DMUI_Result ActionRegistry::SetEnabled(
		DMUI_ClientHandle a_client,
		DMUI_ActionHandle a_action,
		bool a_enabled) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_action == DMUI_INVALID_ACTION_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const std::scoped_lock lock{ m_mutex };
		auto* action = FindActionLocked(a_action);
		if (!action || action->client != a_client)
			return DMUI_RESULT_ACTION_NOT_FOUND;
		action->enabled = a_enabled;
		m_revision.Advance();
		return DMUI_RESULT_OK;
	}

	void ActionRegistry::Press(DMUI_ActionHandle a_action) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		const auto* action = FindActionLocked(a_action);
		if (!action || !action->enabled || action->callbackFailed ||
			m_eventCount + m_reservedReleaseCount + 1 > m_events.size())
			return;
		const auto tail = (m_eventHead + m_eventCount) % m_events.size();
		m_events[tail] = { a_action, true, DMUI_ACTION_SOURCE_BUTTON };
		++m_eventCount;
	}

	void ActionRegistry::FailClient(DMUI_ClientHandle a_client) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		for (auto& action : m_actions)
		{
			if (action.client == a_client)
				action.callbackFailed = true;
		}
		m_revision.Advance();
	}

	std::vector<RegisteredAction> ActionRegistry::Registered() const noexcept
	{
		try
		{
			const std::scoped_lock lock{ m_mutex };
			std::vector<RegisteredAction> records;
			records.reserve(m_actions.size());
			for (const auto& action : m_actions)
			{
				if (!action.live)
					continue;
				auto& record = records.emplace_back();
				record.handle = action.handle;
				record.client = action.client;
				record.clientId = action.clientId;
				record.id = action.id;
				record.displayLabel = action.displayName;
				record.iconName = action.icon;
				record.tooltip = action.tooltip;
				record.sortKey = action.sortKey;
				record.titleBar = (action.flags & (DMUI_ACTION_TITLE_BAR | Abi2::kToolbarAction)) != 0;
				record.page = action.page;
				record.enabled = action.enabled;
				record.callbackFailed = action.callbackFailed;
			}
			return records;
		}
		catch (...)
		{
			return {};
		}
	}

	void ActionRegistry::SetContext(HotkeyContextState a_context) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		m_context = a_context;
		if (a_context.inputMode != HostInputMode::kShell)
		{
			m_capturing = false;
			m_capture.reset();
		}
	}

	void ActionRegistry::BeginCapture(HotkeySlot a_slot) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		m_capture.reset();
		m_captureKeys = {};
		m_captureSlot = a_slot;
		m_captureValid = true;
		m_capturing = true;
	}

	bool ActionRegistry::CancelCapture() noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		const auto capturing = m_capturing;
		m_capturing = false;
		m_capture.reset();
		return capturing;
	}

	std::optional<HotkeyChord> ActionRegistry::TakeCapture() noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		const auto captured = m_capture;
		m_capture.reset();
		return captured;
	}

	bool ActionRegistry::IsCapturing() const noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		return m_capturing;
	}

	size_t ActionRegistry::ReleaseActiveKeys() noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		const auto held = static_cast<size_t>(std::ranges::count(m_heldKeys, true));
		m_capturing = false;
		m_capture.reset();
		m_heldKeys.fill(false);
		m_heldToggleChords = {};
		for (auto& active : m_activeKeys)
			ReleaseKeyLocked(active);
		return held;
	}

	void ActionRegistry::Claim(uint32_t a_keyCode) noexcept
	{
		if (a_keyCode >= m_activeKeys.size())
			return;
		const std::scoped_lock lock{ m_mutex };
		auto& active = m_activeKeys[a_keyCode];
		active.claimed = true;
		active.slot = HotkeySlotForKey(a_keyCode);
		m_heldKeys[a_keyCode] = true;
	}

	bool ActionRegistry::OwnsKey(uint32_t a_keyCode) const noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		return a_keyCode < m_activeKeys.size() && m_activeKeys[a_keyCode].IsOwned();
	}

	bool ActionRegistry::ChordMatchesLocked(
		HotkeyChord a_chord, uint32_t a_keyCode, uint32_t a_modifiers) const noexcept
	{
		return !a_chord.IsNone() && a_chord.modifiers == a_modifiers &&
			std::ranges::find(a_chord.keys, a_keyCode) != a_chord.keys.end() &&
			std::ranges::all_of(a_chord.keys, [&](auto a_key) {
				return !a_key || a_key == a_keyCode || m_heldKeys[a_key];
			});
	}

	bool ActionRegistry::ActionActsLocked(
		const Action& a_action, size_t a_slot, uint32_t a_keyCode, uint32_t a_modifiers) const noexcept
	{
		const auto contextAllowed =
			a_action.contextPolicy == DMUI_ACTION_CONTEXT_ALWAYS ||
			(a_action.contextPolicy == DMUI_ACTION_CONTEXT_HOST_INPUT_INACTIVE &&
				m_context.inputMode == HostInputMode::kGameplay &&
				!m_context.dialogVisible) ||
			(a_action.contextPolicy == DMUI_ACTION_CONTEXT_GAMEPLAY_UNOBSTRUCTED &&
				m_context.inputMode == HostInputMode::kGameplay &&
				!m_context.dialogVisible &&
				m_context.gameplaySafe);
		return a_action.live &&
			a_action.enabled &&
			contextAllowed &&
			!a_action.callbackFailed &&
			a_action.bindings[a_slot].state == DMUI_ACTION_BINDING_BOUND &&
			ChordMatchesLocked(a_action.bindings[a_slot].effective, a_keyCode, a_modifiers);
	}

	bool ActionRegistry::WouldActOn(uint32_t a_keyCode, uint32_t a_modifiers) const noexcept
	{
		if (a_keyCode >= m_activeKeys.size())
			return false;
		const std::scoped_lock lock{ m_mutex };
		if (m_activeKeys[a_keyCode].IsOwned() || m_capturing)
			return true;
		const auto slot = HotkeySlotForKey(a_keyCode);
		const auto index = static_cast<size_t>(slot);
		if (ChordMatchesLocked(m_reservedChords[index], a_keyCode, a_modifiers))
			return true;
		return std::ranges::any_of(m_actions, [&](const auto& a_action) {
			return ActionActsLocked(a_action, index, a_keyCode, a_modifiers);
		});
	}

	bool ActionRegistry::ToggleChordHeldLocked() const noexcept
	{
		return std::ranges::any_of(m_heldToggleChords, [](const auto& a_chord) {
			return !a_chord.IsNone();
		});
	}

	bool ActionRegistry::IsToggleChordHeld() const noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		return ToggleChordHeldLocked();
	}

	void ActionRegistry::ReleaseKeyLocked(ActiveKey& a_active) noexcept
	{
		if (a_active.queued)
		{
			const auto tail = (m_eventHead + m_eventCount) % m_events.size();
			m_events[tail] = { a_active.action, false };
			++m_eventCount;
			--m_reservedReleaseCount;
		}
		a_active = {};
	}

	DMUI_Result ActionRegistry::Query(
		DMUI_ClientHandle a_client,
		DMUI_ActionHandle a_action,
		DMUI_ActionBindingInfo& a_binding) const noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_action == DMUI_INVALID_ACTION_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;

		try
		{
			const std::scoped_lock lock{ m_mutex };
			const auto* action = FindActionLocked(a_action);
			if (!action || action->client != a_client)
				return DMUI_RESULT_ACTION_NOT_FOUND;
			const auto& binding = action->bindings[0];
			a_binding.state = binding.state;
			a_binding.chord[0] = '\0';
			if (binding.state == DMUI_ACTION_BINDING_BOUND)
			{
				const auto chord = SerializeHotkeyChord(binding.effective);
				std::memcpy(a_binding.chord, chord.c_str(), chord.size() + 1);
			}
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	DMUI_Result ActionRegistry::Unregister(
		DMUI_ClientHandle a_client,
		DMUI_ActionHandle a_action) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_action == DMUI_INVALID_ACTION_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;

		// Recursive, so the action's own callback passes straight through.
		const std::scoped_lock dispatching{ m_dispatching };
		const std::scoped_lock lock{ m_mutex };
		const auto action = std::ranges::find(m_actions, a_action, &Action::handle);
		if (action == m_actions.end() || !action->live || action->client != a_client)
			return DMUI_RESULT_ACTION_NOT_FOUND;
		action->live = false;
		action->callback = nullptr;
		action->userData = nullptr;
		RecomputeBindingsLocked();
		return DMUI_RESULT_OK;
	}

	DMUI_Result ActionRegistry::SetOverride(
		std::string_view a_id,
		std::string_view a_chord, HotkeySlot a_slot) noexcept
	{
		const auto parsed = ParseHotkeyChord(a_chord);
		if (!parsed.recognized || !parsed.chord.FitsSlot(a_slot))
			return DMUI_RESULT_UNKNOWN_CHORD;
		try
		{
			const std::scoped_lock lock{ m_mutex };
			auto& overrides = m_overrides[static_cast<size_t>(a_slot)];
			const auto found = std::ranges::find_if(m_actions, [&](const auto& a_action) {
				return a_action.live && a_action.id == a_id;
			});
			if (found == m_actions.end())
				return DMUI_RESULT_ACTION_NOT_FOUND;
			// An edit may displace a suggested default, never a user's choice.
			const auto index = static_cast<size_t>(a_slot);
			const auto ownsChord = [&](const auto& other) {
				return other.live && other.id != found->id && overrides.contains(other.id) &&
					other.bindings[index].effective == parsed.chord;
			};
			if (!parsed.chord.IsNone() && std::ranges::any_of(m_actions, ownsChord))
				return DMUI_RESULT_DUPLICATE_ACTION_ID;
			const auto previous = overrides.find(found->id);
			const auto hadPrevious = previous != overrides.end();
			const auto previousChord = hadPrevious ? previous->second : std::string{};
			overrides[found->id] = SerializeHotkeyChord(parsed.chord);
			RecomputeBindingsLocked();
			const auto state = found->bindings[static_cast<size_t>(a_slot)].state;
			if (state == DMUI_ACTION_BINDING_BOUND ||
				state == DMUI_ACTION_BINDING_UNBOUND_USER)
				return DMUI_RESULT_OK;
			if (hadPrevious)
				overrides[found->id] = previousChord;
			else
				overrides.erase(found->id);
			RecomputeBindingsLocked();
			return DMUI_RESULT_DUPLICATE_ACTION_ID;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	bool ActionRegistry::RemoveOverride(std::string_view a_id, HotkeySlot a_slot) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		const auto erased = m_overrides[static_cast<size_t>(a_slot)].erase(std::string{ a_id }) != 0;
		if (erased)
			RecomputeBindingsLocked();
		return erased;
	}

	HotkeyMessageResult ActionRegistry::HandleKey(
		uint32_t a_keyCode,
		uint32_t a_modifiers,
		bool a_pressed,
		bool a_repeat) noexcept
	{
		if (a_keyCode >= m_activeKeys.size())
			return HotkeyMessageResult::kPassThrough;
		const std::scoped_lock lock{ m_mutex };
		const auto wasHeld = m_heldKeys[a_keyCode];
		m_heldKeys[a_keyCode] = a_pressed;
		auto& active = m_activeKeys[a_keyCode];
		if (!a_pressed)
		{
			auto& toggleChord = m_heldToggleChords[static_cast<size_t>(HotkeySlotForKey(a_keyCode))];
			if (std::ranges::none_of(toggleChord.keys, [&](auto a_key) {
					return a_key && m_heldKeys[a_key];
				}))
				toggleChord = {};
			if (m_capturing && active.captured &&
				std::ranges::find(m_captureKeys.keys, a_keyCode) != m_captureKeys.keys.end())
			{
				if (m_captureValid && ChordLength(m_captureKeys) <= kChordCapacity)
					m_capture = m_captureKeys;
				m_capturing = false;
			}
			if (!active.IsOwned())
				return HotkeyMessageResult::kPassThrough;
			ReleaseKeyLocked(active);
			return HotkeyMessageResult::kConsumed;
		}
		if (active.IsOwned())
			return HotkeyMessageResult::kConsumed;
		if (a_repeat || wasHeld || !IsHostBindableKey(a_keyCode))
			return HotkeyMessageResult::kPassThrough;
		const auto slot = HotkeySlotForKey(a_keyCode);
		const auto index = static_cast<size_t>(slot);
		if (slot == HotkeySlot::kGamepad)
			a_modifiers = 0;
		if (m_capturing)
		{
			if (slot != m_captureSlot)
				return HotkeyMessageResult::kPassThrough;
			const auto empty = std::ranges::find(m_captureKeys.keys, 0u);
			if (empty == m_captureKeys.keys.end())
				m_captureValid = false;
			else
			{
				*empty = a_keyCode;
				std::sort(m_captureKeys.keys.begin(), empty + 1);
			}
			m_captureKeys.modifiers = a_modifiers;
			active.captured = true;
			return HotkeyMessageResult::kConsumed;
		}
		const auto hasActivation = [&](DMUI_ActionHandle a_action, bool a_toggle) {
			return std::ranges::any_of(m_activeKeys, [&](const auto& a_active) {
				return a_active.slot == slot &&
					(a_toggle ? a_active.toggle : a_active.action == a_action);
			});
		};
		if (ChordMatchesLocked(m_reservedChords[index], a_keyCode, a_modifiers) &&
			!hasActivation(DMUI_INVALID_ACTION_HANDLE, true))
		{
			active.toggle = true;
			active.slot = slot;
			// Retain the whole chord after its triggering key releases or the binding changes.
			m_heldToggleChords[index] = m_reservedChords[index];
			return HotkeyMessageResult::kMenuToggle;
		}
		const auto found = std::ranges::find_if(m_actions, [&](const auto& a_action) {
			return ActionActsLocked(a_action, index, a_keyCode, a_modifiers) &&
				!hasActivation(a_action.handle, false);
		});
		if (found == m_actions.end())
			return HotkeyMessageResult::kPassThrough;
		if (m_eventCount + m_reservedReleaseCount + 2 > m_events.size())
		{
			active = { found->handle, false, false, false, false, slot };
			return HotkeyMessageResult::kConsumedPairDropped;
		}
		const auto tail = (m_eventHead + m_eventCount) % m_events.size();
		m_events[tail] = { found->handle, true };
		++m_eventCount;
		++m_reservedReleaseCount;
		active = { found->handle, true, false, false, false, slot };
		return HotkeyMessageResult::kConsumed;
	}

	void ActionRegistry::DispatchQueued(ActionFailureReport a_report) noexcept
	{
		for (;;)
		{
			Event event;
			DMUI_ActionCallback callback{ nullptr };
			void* userData{ nullptr };
			DMUI_ClientHandle client{ DMUI_INVALID_CLIENT_HANDLE };
			const std::scoped_lock dispatching{ m_dispatching };
			{
				const std::scoped_lock lock{ m_mutex };
				if (!m_eventCount)
					return;
				event = m_events[m_eventHead];
				m_eventHead = (m_eventHead + 1) % m_events.size();
				--m_eventCount;
				auto* action = FindActionLocked(event.action);
				if (!action || action->callbackFailed)
					continue;
				callback = action->callback;
				userData = action->userData;
				client = action->client;
			}
			auto info = Support::MakeSized<DMUI_ActionEvent>();
			info.kind = event.pressed ? DMUI_ACTION_EVENT_PRESSED : DMUI_ACTION_EVENT_RELEASED;
			info.source = event.source;
			info.action = event.action;
			const auto result = [&]() noexcept {
				const RenderExecution::ClientGuard guard{ client, false };
				return InvokeAction(callback, &info, userData);
			}();
			if (result == DMUI_RESULT_OK)
				continue;
			std::string failed;
			{
				const std::scoped_lock lock{ m_mutex };
				if (auto* action = FindActionLocked(event.action))
				{
					action->callbackFailed = true;
					failed = action->id;
					m_revision.Advance();
				}
			}
			if (a_report && !failed.empty())
				a_report(client, failed, result);
		}
	}

	std::vector<HotkeyActionSnapshot> ActionRegistry::Snapshot() const noexcept
	{
		try
		{
			const std::scoped_lock lock{ m_mutex };
			std::map<std::string, HotkeyActionSnapshot> snapshots;
			for (const auto& action : m_actions)
			{
				if (!action.live || (action.flags & DMUI_ACTION_BINDABLE) == 0)
					continue;
				auto& snapshot = snapshots[action.id];
				snapshot.id = action.id;
				snapshot.displayName = action.displayName;
				Localization::Translate(snapshot.displayName, action.clientId);
				snapshot.suggestedDefaultChord = action.suggestedDefaultChord;
				snapshot.registered = true;
				for (const auto slot : kHotkeySlots)
				{
					const auto index = static_cast<size_t>(slot);
					const auto& binding = action.bindings[index];
					snapshot.bindings[index].effectiveChord =
						binding.state == DMUI_ACTION_BINDING_BOUND ?
							SerializeHotkeyChord(binding.effective) : "none";
					snapshot.bindings[index].state = binding.state;
				}
			}
			for (const auto slot : kHotkeySlots)
			{
				const auto index = static_cast<size_t>(slot);
				for (const auto& [id, chord] : m_overrides[index])
				{
					auto& snapshot = snapshots[id];
					snapshot.id = id;
					if (!snapshot.registered)
					{
						snapshot.displayName = id;
						snapshot.bindings[index].effectiveChord = chord;
					}
					snapshot.bindings[index].overrideChord = chord;
				}
			}
			std::vector<HotkeyActionSnapshot> result;
			result.reserve(snapshots.size());
			for (auto& [id, snapshot] : snapshots)
				result.push_back(std::move(snapshot));
			return result;
		}
		catch (...)
		{
			return {};
		}
	}

	uint64_t ActionRegistry::Revision() const noexcept
	{
		return m_revision.Current();
	}

	std::map<std::string, std::string> ActionRegistry::Overrides(HotkeySlot a_slot) const noexcept
	{
		try
		{
			const std::scoped_lock lock{ m_mutex };
			return m_overrides[static_cast<size_t>(a_slot)];
		}
		catch (...)
		{
			return {};
		}
	}

	void ActionRegistry::RecomputeBindingsLocked() noexcept
	{
		for (auto& action : m_actions)
			action.bindings = {};
		std::vector<Action*> ordered;
		ordered.reserve(m_actions.size());
		for (auto& action : m_actions)
		{
			if (action.live && (action.flags & DMUI_ACTION_BINDABLE) != 0)
				ordered.push_back(&action);
		}
		std::ranges::sort(ordered, {}, [](const auto* a_action) {
			return a_action->id;
		});
		for (const auto slot : kHotkeySlots)
		{
			const auto index = static_cast<size_t>(slot);
			const auto& overrides = m_overrides[index];
			std::set<HotkeyChord> occupied{ m_reservedChords[index] };
			// User choices take priority over client suggestions.
			for (const bool userOverride : { true, false })
			{
				for (auto* action : ordered)
				{
					const auto override = overrides.find(action->id);
					if ((override != overrides.end()) != userOverride)
						continue;
					auto& binding = action->bindings[index];
					const auto parsed = userOverride ? ParseHotkeyChord(override->second) :
						ParsedHotkeyChord{
							slot == HotkeySlot::kKeyboardMouse ? action->suggestedDefault : HotkeyChord{},
							true };
					if (!parsed.recognized || !parsed.chord.FitsSlot(slot))
						binding.state = DMUI_ACTION_BINDING_UNBOUND_INVALID_OVERRIDE;
					else if (parsed.chord.IsNone())
						binding.state = userOverride ? DMUI_ACTION_BINDING_UNBOUND_USER :
							DMUI_ACTION_BINDING_UNBOUND_NEVER_SET;
					else if (!occupied.insert(parsed.chord).second)
						binding.state = userOverride ? DMUI_ACTION_BINDING_UNBOUND_OVERRIDE_CONFLICT :
							DMUI_ACTION_BINDING_UNBOUND_DEFAULT_CONFLICT;
					else
					{
						binding.effective = parsed.chord;
						binding.state = DMUI_ACTION_BINDING_BOUND;
					}
				}
			}
		}
		m_revision.Advance();
	}

	ActionRegistry::Action* ActionRegistry::FindActionLocked(
		DMUI_ActionHandle a_action) noexcept
	{
		const auto found = std::ranges::find(m_actions, a_action, &Action::handle);
		return found != m_actions.end() && found->live ? &*found : nullptr;
	}

	const ActionRegistry::Action* ActionRegistry::FindActionLocked(
		DMUI_ActionHandle a_action) const noexcept
	{
		const auto found = std::ranges::find(m_actions, a_action, &Action::handle);
		return found != m_actions.end() && found->live ? &*found : nullptr;
	}

	namespace Actions
	{
		void InitializeOverrides(std::map<std::string, std::string> a_overrides, HotkeySlot a_slot) noexcept
		{
			RegistryInstance().InitializeOverrides(std::move(a_overrides), a_slot);
		}

		void SetReservedChord(HotkeyChord a_chord, HotkeySlot a_slot) noexcept
		{
			RegistryInstance().SetReservedChord(a_chord, a_slot);
		}

		DMUI_Result Register(
			DMUI_ClientHandle a_client,
			const DMUI_ActionDescriptor& a_descriptor,
			DMUI_ActionHandle& a_action,
			std::string_view a_clientId) noexcept
		{
			return RegistryInstance().Register(a_client, a_descriptor, a_action, a_clientId);
		}

		DMUI_Result Query(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action,
			DMUI_ActionBindingInfo& a_binding) noexcept
		{
			return RegistryInstance().Query(a_client, a_action, a_binding);
		}

		void Press(DMUI_ActionHandle a_action) noexcept
		{
			RegistryInstance().Press(a_action);
		}

		void FailClient(DMUI_ClientHandle a_client) noexcept
		{
			RegistryInstance().FailClient(a_client);
		}

		std::vector<RegisteredAction> Registered() noexcept
		{
			return RegistryInstance().Registered();
		}

		DMUI_Result Unregister(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action) noexcept
		{
			return RegistryInstance().Unregister(a_client, a_action);
		}

		DMUI_Result SetEnabled(
			DMUI_ClientHandle a_client,
			DMUI_ActionHandle a_action,
			bool a_enabled) noexcept
		{
			return RegistryInstance().SetEnabled(a_client, a_action, a_enabled);
		}

		void SetContext(HotkeyContextState a_context) noexcept
		{
			RegistryInstance().SetContext(a_context);
		}

		size_t ReleaseActiveKeys() noexcept
		{
			return RegistryInstance().ReleaseActiveKeys();
		}

		void Claim(uint32_t a_keyCode) noexcept
		{
			RegistryInstance().Claim(a_keyCode);
		}

		bool WouldActOn(uint32_t a_keyCode, uint32_t a_modifiers) noexcept
		{
			return RegistryInstance().WouldActOn(a_keyCode, a_modifiers);
		}

		bool OwnsKey(uint32_t a_keyCode) noexcept
		{
			return RegistryInstance().OwnsKey(a_keyCode);
		}

		bool IsToggleChordHeld() noexcept
		{
			return RegistryInstance().IsToggleChordHeld();
		}

		void BeginCapture(HotkeySlot a_slot) noexcept
		{
			RegistryInstance().BeginCapture(a_slot);
		}

		bool CancelCapture() noexcept
		{
			return RegistryInstance().CancelCapture();
		}

		std::optional<HotkeyChord> TakeCapture() noexcept
		{
			return RegistryInstance().TakeCapture();
		}

		bool IsCapturing() noexcept
		{
			return RegistryInstance().IsCapturing();
		}

		HotkeyMessageResult HandleKey(
			uint32_t a_keyCode,
			uint32_t a_modifiers,
			bool a_pressed,
			bool a_repeat) noexcept
		{
			return RegistryInstance().HandleKey(
				a_keyCode, a_modifiers, a_pressed, a_repeat);
		}

		void DispatchQueued(ActionFailureReport a_report) noexcept
		{
			RegistryInstance().DispatchQueued(a_report);
		}

		std::vector<HotkeyActionSnapshot> Snapshot() noexcept
		{
			return RegistryInstance().Snapshot();
		}

		uint64_t Revision() noexcept
		{
			return RegistryInstance().Revision();
		}

		std::map<std::string, std::string> Overrides(HotkeySlot a_slot) noexcept
		{
			return RegistryInstance().Overrides(a_slot);
		}

		DMUI_Result SetOverride(
			std::string_view a_id,
			std::string_view a_chord, HotkeySlot a_slot) noexcept
		{
			return RegistryInstance().SetOverride(a_id, a_chord, a_slot);
		}

		bool RemoveOverride(std::string_view a_id, HotkeySlot a_slot) noexcept
		{
			return RegistryInstance().RemoveOverride(a_id, a_slot);
		}
	}
}
