#include <DearModdingUI/MCM/Standalone.h>

#include <DearModdingUI/MCM/AttachedScriptResolver.h>

#include <F4SE/F4SE.h>
#include <F4SE/InputMap.h>
#include <RE/B/BSInputEventUser.h>
#include <RE/B/BSScriptUtil.h>
#include <RE/B/ButtonEvent.h>
#include <RE/C/Console.h>
#include <RE/M/MenuControls.h>
#include <RE/U/UI.h>
#include <REX/REX.h>
#include <Support/KeyCatalog.h>

#include <Windows.h>
#undef ERROR

#include <mutex>

namespace DearModdingUI::MCM::Standalone
{
	namespace
	{
		using Text = RE::BSFixedString;

		struct Setting
		{
			std::string key, section, saved, defaults;

			// Scripts name a setting "iKey:Section".
			Setting(const Text& a_mod, const Text& a_id) :
				key(a_id.c_str()),
				saved(std::format("./Data/MCM/Settings/{}.ini", a_mod.c_str())),
				defaults(std::format("./Data/MCM/Config/{}/settings.ini", a_mod.c_str()))
			{
				if (const auto colon = key.find(':'); colon != std::string::npos)
				{
					section = key.substr(colon + 1);
					key.resize(colon);
				}
			}

			[[nodiscard]] std::optional<std::string> Read() const
			{
				for (const auto& file : { saved, defaults })
				{
					char value[4096];
					GetPrivateProfileStringA(
						section.c_str(), key.c_str(), "\x01", value, sizeof(value), file.c_str());
					if (value[0] != '\x01')
						return value;
				}
				return std::nullopt;
			}

			void Write(const std::string& a_value) const
			{
				const auto current = Read();
				if (!current || *current == a_value)
					return;
				CreateDirectoryA("./Data/MCM/Settings", nullptr);
				if (!WritePrivateProfileStringA(section.c_str(), key.c_str(), a_value.c_str(), saved.c_str()))
					REX::ERROR("DearModdingUI-MCM: {} could not be saved to {} (Windows error {})", key, saved, GetLastError());
			}
		};

		// Missing settings read as MCM reports them.
		int32_t GetInt(std::monostate, Text a_mod, Text a_id)
		{
			const auto value = Setting{ a_mod, a_id }.Read();
			return value ? std::atoi(value->c_str()) : -1;
		}
		bool GetBool(std::monostate, Text a_mod, Text a_id)
		{
			return Setting{ a_mod, a_id }.Read().value_or("0") != "0";
		}
		float GetFloat(std::monostate, Text a_mod, Text a_id)
		{
			const auto value = Setting{ a_mod, a_id }.Read();
			return value ? std::strtof(value->c_str(), nullptr) : -1.0f;
		}
		Text GetString(std::monostate, Text a_mod, Text a_id)
		{
			return Setting{ a_mod, a_id }.Read().value_or("");
		}
		void SetInt(std::monostate, Text a_mod, Text a_id, int32_t a_value)
		{
			Setting{ a_mod, a_id }.Write(std::to_string(a_value));
		}
		void SetBool(std::monostate, Text a_mod, Text a_id, bool a_value)
		{
			Setting{ a_mod, a_id }.Write(a_value ? "1" : "0");
		}
		void SetFloat(std::monostate, Text a_mod, Text a_id, float a_value)
		{
			Setting{ a_mod, a_id }.Write(std::to_string(a_value));
		}
		void SetString(std::monostate, Text a_mod, Text a_id, Text a_value)
		{
			Setting{ a_mod, a_id }.Write(a_value.c_str());
		}

		bool F4SEAPI BindScripts(RE::BSScript::IVirtualMachine* a_vm)
		{
			if (!Active())
				return true;
			a_vm->BindNativeMethod("MCM", "IsInstalled", +[](std::monostate) { return true; });
			a_vm->BindNativeMethod("MCM", "GetVersionCode",
				+[](std::monostate) { return static_cast<int32_t>(kMcmVersion); });
			a_vm->BindNativeMethod("MCM", "GetModSettingInt", GetInt);
			a_vm->BindNativeMethod("MCM", "GetModSettingBool", GetBool);
			a_vm->BindNativeMethod("MCM", "GetModSettingFloat", GetFloat);
			a_vm->BindNativeMethod("MCM", "GetModSettingString", GetString);
			a_vm->BindNativeMethod("MCM", "SetModSettingInt", SetInt);
			a_vm->BindNativeMethod("MCM", "SetModSettingBool", SetBool);
			a_vm->BindNativeMethod("MCM", "SetModSettingFloat", SetFloat);
			a_vm->BindNativeMethod("MCM", "SetModSettingString", SetString);
			return true;
		}

		struct HotkeyAction
		{
			std::string modName, id;
			Action action;
			ActionExecutor* executor;
		};
		std::vector<HotkeyAction> hotkeyActions;
		// Saved in a UI task while the game reads input.
		std::mutex bindingsMutex;
		UserKeybinds bindings;

		void Run(const HotkeyAction& a_hotkey, const RE::ButtonEvent& a_button)
		{
			const auto execute = [&](Action a_action) {
				a_hotkey.executor->Execute({ std::move(a_action), {} }, [id = a_hotkey.id](ActionExecutionResult a_result) {
					if (a_result.status != ActionExecutionStatus::kSucceeded)
						REX::WARN("DearModdingUI-MCM: hotkey {} failed: {}", id, a_result.message.value_or(""));
				});
			};
			const auto released = a_button.QReleased();
			if (const auto* event = std::get_if<SendEventAction>(&a_hotkey.action))
			{
				std::vector<ActionArgument> arguments{ a_hotkey.id };
				if (released)
					arguments.push_back(static_cast<double>(a_button.heldDownSecs));
				for (const auto& script : ResolveAttachedScripts(event->form, {}).objects)
					execute(CallFunctionAction{ event->form, script->GetTypeInfo()->GetName(),
						released ? "OnControlUp" : "OnControlDown", arguments });
			}
			else if (released)
				return;
			else if (const auto* console = std::get_if<RunConsoleCommandAction>(&a_hotkey.action))
			{
				if (!console->command.empty())
					RE::Console::ExecuteCommand(console->command.c_str());
			}
			else
				execute(a_hotkey.action);
		}

		class HotkeyListener final : public RE::BSInputEventUser
		{
		public:
			bool ShouldHandleEvent(const RE::InputEvent* a_event) override
			{
				return a_event && a_event->eventType == RE::INPUT_EVENT_TYPE::kButton;
			}

			void OnButtonEvent(const RE::ButtonEvent* a_button) override
			{
				const auto* ui = RE::UI::GetSingleton();
				if (!ui || ui->menuMode || (!a_button->QJustPressed() && !a_button->QReleased()))
					return;
				auto code = static_cast<uint32_t>(a_button->idCode);
				if (a_button->device == RE::INPUT_DEVICE::kGamepad)
					code = F4SE::InputMap::GamepadMaskToKeycode(code);
				else if (a_button->device == RE::INPUT_DEVICE::kMouse)
					code += KeyCatalog::kMouseButtonOffset;
				const auto held = [](int a_key, uint32_t a_flag) {
					return GetAsyncKeyState(a_key) & 0x8000 ? a_flag : 0u;
				};
				// MCM reports a release only for hotkeys without modifiers.
				const auto modifiers = a_button->QReleased() ? 0u :
					held(VK_SHIFT, 1) | held(VK_CONTROL, 2) | held(VK_MENU, 4);
				const std::scoped_lock lock{ bindingsMutex };
				for (const auto& binding : bindings.bindings)
					if (static_cast<uint32_t>(binding.keycode) == code && binding.modifiers == modifiers)
						for (const auto& hotkey : hotkeyActions)
							if (binding.Is(hotkey.modName, hotkey.id))
								return Run(hotkey, *a_button);
			}
		};
	}

	bool Active() noexcept
	{
		static const auto active = !GetModuleHandleW(L"mcm.dll");
		return active;
	}

	void RegisterScripts()
	{
		if (const auto* papyrus = F4SE::GetPapyrusInterface(); !papyrus || !papyrus->Register(BindScripts))
			REX::ERROR("DearModdingUI-MCM: MCM script functions are unavailable");
	}

	void AddHotkeys(const KeybindDefinitions& a_definitions, ActionExecutor& a_executor)
	{
		for (const auto& [id, action] : a_definitions.actions)
			hotkeyActions.push_back({ a_definitions.modName, id, action, &a_executor });
	}

	void UseBindings(UserKeybinds a_bindings)
	{
		const std::scoped_lock lock{ bindingsMutex };
		bindings = std::move(a_bindings);
	}

	void ListenForHotkeys()
	{
		static HotkeyListener listener;
		if (auto* controls = RE::MenuControls::GetSingleton())
			controls->RegisterHandler(&listener);
	}
}
