#include <DearModdingUI/MCM/Keybinds.h>

#include <DearModdingUI/MCM/JsonNormalization.h>

#include "../configuration/ActionDecoding.h"
#include "../support/TextFile.h"

#include <Support/KeyCatalog.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <limits>
#include <utility>

namespace DearModdingUI::MCM
{
	namespace
	{
		using Json = nlohmann::json;

		template <class Result, class Parse>
		[[nodiscard]] Result LoadJson(
			const std::filesystem::path& a_path,
			Parse&& a_parse) noexcept
		{
			const auto file = detail::ReadTextFile(a_path);
			if (file.status == detail::TextFileStatus::kMissing)
				return {};
			if (file.status == detail::TextFileStatus::kFailed)
			{
				Result result;
				result.state = KeybindFileState::kMalformed;
				return result;
			}
			return a_parse(file.text);
		}

		[[nodiscard]] bool ReadString(
			const Json& a_object,
			std::string_view a_name,
			std::string& a_result)
		{
			const auto found = a_object.find(a_name);
			if (found == a_object.end() || !found->is_string())
				return false;
			a_result = found->get<std::string>();
			return !a_result.empty();
		}

		void SetKeybindState(
			MappedRow& a_row,
			std::string a_text,
			ResolvedInertState a_state)
		{
			a_row.keybindInertState = a_state;
			if (auto* readOnly = std::get_if<ReadOnlyControl>(&a_row.control))
				readOnly->text.text = std::move(a_text);
		}
	}

	bool KeybindDefinitions::Contains(std::string_view a_id) const noexcept
	{
		return std::ranges::any_of(ids, [&](const auto& id) { return EqualsIgnoringCase(id, a_id); });
	}

	bool UserKeybind::Is(std::string_view a_modName, std::string_view a_id) const noexcept
	{
		return EqualsIgnoringCase(modName, a_modName) && EqualsIgnoringCase(id, a_id);
	}

	const UserKeybind* UserKeybinds::Find(
		std::string_view a_modName,
		std::string_view a_id) const noexcept
	{
		const auto found = std::ranges::find_if(
			bindings,
			[&](const UserKeybind& a_binding) {
				return a_binding.Is(a_modName, a_id);
			});
		return found == bindings.end() ? nullptr : &*found;
	}

	KeybindDefinitions ParseKeybindDefinitions(std::string_view a_json) noexcept
	{
		KeybindDefinitions result;
		result.state = KeybindFileState::kMalformed;
		try
		{
			const auto root = Json::parse(
				NormalizeJson(a_json, { .invalidEscapePassThrough = true }),
				nullptr,
				false);
			if (!root.is_object() ||
				!ReadString(root, "modName", result.modName))
				return result;
			const auto keybinds = root.find("keybinds");
			if (keybinds == root.end() || !keybinds->is_array())
				return result;
			std::vector<Diagnostic> ignored;
			detail::Diagnostics diagnostics{ {}, ignored };
			for (const auto& value : *keybinds)
			{
				std::string id;
				if (!value.is_object() || !ReadString(value, "id", id))
					return result;
				if (const auto action = value.find("action"); action != value.end())
					if (auto decoded = detail::DecodeAction(*action, {}, {}, diagnostics))
						result.actions.insert_or_assign(id, std::move(*decoded));
				if (!std::ranges::contains(result.ids, id))
					result.ids.push_back(std::move(id));
			}
			result.state = KeybindFileState::kLoaded;
		}
		catch (...)
		{
			result.modName.clear();
			result.ids.clear();
		}
		return result;
	}

	KeybindDefinitions LoadKeybindDefinitions(
		const std::filesystem::path& a_path) noexcept
	{
		return LoadJson<KeybindDefinitions>(a_path, ParseKeybindDefinitions);
	}

	UserKeybinds ParseUserKeybinds(std::string_view a_json) noexcept
	{
		UserKeybinds result;
		result.state = KeybindFileState::kMalformed;
		try
		{
			const auto root = Json::parse(NormalizeJson(a_json), nullptr, false);
			if (!root.is_object())
				return result;
			// MCM omits the keybinds member after clearing the last shortcut.
			if (root.value("version", 0) == 1 && !root.contains("keybinds"))
			{
				result.state = KeybindFileState::kLoaded;
				return result;
			}
			const auto keybinds = root.find("keybinds");
			if (keybinds == root.end() || !keybinds->is_array())
				return result;
			for (const auto& value : *keybinds)
			{
				UserKeybind binding;
				if (!value.is_object() ||
					!ReadString(value, "modName", binding.modName) ||
					!ReadString(value, "id", binding.id))
					return result;
				const auto keycode = value.find("keycode");
				const auto modifiers = value.find("modifiers");
				if (keycode == value.end() ||
					!keycode->is_number_integer() ||
					modifiers == value.end() ||
					!modifiers->is_number_unsigned())
					return result;
				const auto rawKeycode = keycode->get<int64_t>();
				const auto rawModifiers = modifiers->get<uint64_t>();
				if (rawKeycode < (std::numeric_limits<int32_t>::min)() ||
					rawKeycode > (std::numeric_limits<int32_t>::max)() ||
					rawModifiers > (std::numeric_limits<uint32_t>::max)())
					return result;
				binding.keycode = static_cast<int32_t>(rawKeycode);
				binding.modifiers = static_cast<uint32_t>(rawModifiers);
				result.bindings.push_back(std::move(binding));
			}
			result.state = KeybindFileState::kLoaded;
		}
		catch (...)
		{
			result.bindings.clear();
		}
		return result;
	}

	UserKeybinds LoadUserKeybinds(const std::filesystem::path& a_path) noexcept
	{
		return LoadJson<UserKeybinds>(a_path, ParseUserKeybinds);
	}

	std::string FormatKeybind(
		int32_t a_keycode,
		uint32_t a_modifiers,
		KeyLabeler a_label,
		const Support::TextCatalog& a_catalog)
	{
		std::string result;
		const auto append = [&result](std::string_view a_value) {
			if (!result.empty())
				result.push_back('+');
			result.append(a_value);
		};
		if ((a_modifiers & 2u) != 0)
			append("Ctrl");
		if ((a_modifiers & 1u) != 0)
			append("Shift");
		if ((a_modifiers & 4u) != 0)
			append("Alt");
		if (const auto other = a_modifiers & ~7u)
			append(Support::Message{ BridgeText::kModifier, other }.Render(a_catalog));
		const auto label = a_label(static_cast<uint32_t>(a_keycode));
		append(label.empty() ?
			Support::Message{ BridgeText::kKeycode, a_keycode }.Render(a_catalog) :
			std::string{ label });
		return result;
	}

	void ApplyKeybinds(
		MappedPage& a_page,
		const KeybindDefinitions& a_definitions,
		const UserKeybinds& a_bindings,
		DiagnosticReporter& a_diagnostics,
		KeyLabeler a_label,
		const Support::TextCatalog& a_catalog) noexcept
	{
		try
		{
			const auto cannotBind =
				BridgeText::Render(BridgeText::kCannotBind, a_catalog);
			for (auto& row : a_page.rows)
			{
				if (!row.keybindId)
					continue;
				if (a_definitions.state == KeybindFileState::kMissing)
				{
					SetKeybindState(
						row,
						cannotBind,
						{ InertReason::kKeybindDefinitionsMissing });
					continue;
				}
				if (a_definitions.state == KeybindFileState::kMalformed)
				{
					SetKeybindState(
						row,
						cannotBind,
						{ InertReason::kKeybindDefinitionsInvalid });
					continue;
				}
				if (!a_definitions.Contains(*row.keybindId))
				{
					SetKeybindState(
						row,
						cannotBind,
						{
							InertReason::kKeybindDefinitionMissing,
							InertReason::kKeybindDefinitionMissing
						});
					continue;
				}
				if (a_bindings.state == KeybindFileState::kMalformed)
				{
					SetKeybindState(
						row,
						BridgeText::Render(BridgeText::kBindingUnavailable, a_catalog),
						{ InertReason::kKeybindBindingsInvalid });
					continue;
				}
				const auto* binding = a_bindings.Find(
					a_definitions.modName,
					*row.keybindId);
				if (!binding)
				{
					SetKeybindState(
						row,
						BridgeText::Render(BridgeText::kUnbound, a_catalog),
						{
							InertReason::kKeybindUnbound,
							InertReason::kKeybindUnbound
						});
					continue;
				}
				SetKeybindState(
					row,
					FormatKeybind(binding->keycode, binding->modifiers, a_label, a_catalog),
					{});
			}
		}
		catch (...)
		{
			a_diagnostics.Report({
				DiagnosticSeverity::kError,
				"keybind application",
				a_page.displayName,
				"keybind state could not be applied to the page"
			});
		}
	}

	void AttachKeybindEditors(
		MappedPage& a_page,
		const KeybindDefinitions& a_definitions,
		const KeybindEditorFactory& a_create)
	{
		for (auto& row : a_page.rows)
		{
			if (!row.keybindId || !row.keybindInertState)
				continue;
			const auto reason = row.keybindInertState->governingReason;
			const auto unbound = reason == InertReason::kKeybindUnbound;
			if (reason != InertReason::kNone && !unbound)
				continue;
			row.keybindEditor = a_create(
				a_definitions.modName,
				*row.keybindId,
				unbound ? std::string{} : std::get<ReadOnlyControl>(row.control).text.text);
			row.keybindInertState = ResolvedInertState{};
		}
	}
}
