#include <DearModdingUI/MCM/HotkeyEditor.h>
#include <DearModdingUI/MCM/NativeMcm.h>
#include <DearModdingUI/MCM/PageLookup.h>
#include <F4SE/F4SE.h>
#include <Windows.h>
#include <bitset>
#include <mutex>

namespace DearModdingUI::MCM
{
	namespace
	{
		using Value = Scaleform::GFx::Value;
		struct Chord {
			int code{}, modifiers{};
			bool operator==(const Chord&) const = default;
		};
		struct Editor {
			std::string mod, id, label, status;
			std::mutex mutex;
			bool busy{}, needsRead{true};
		};
		struct Capture {
			Editor* active{};
			std::bitset<256> down;
		};
		std::optional<int> Integer(const Value& object, const char* name)
		{
			Value member;
			if (!object.IsObject() || !object.GetMember(name, &member) || !member.IsInt()) return {};
			return member.GetInt();
		}
		std::optional<Chord> Query(const std::array<Value, 2>& id)
		{
			Value info;
			if (!InvokeMcm("GetKeybind", info, id)) return {};
			auto code = Integer(info, "keycode"), mods = Integer(info, "modifiers");
			if (!code || !mods) return {};
			return Chord{*code, *mods};
		}
		std::string Update(const Editor& editor, std::optional<Chord> requested, Chord& current)
		{
			std::array<Value, 2> id{Value{editor.mod.c_str()}, Value{editor.id.c_str()}};
			const auto before = Query(id);
			if (!before) return "MCM could not read this binding.";
			current = *before;
			const std::filesystem::path path{"Data/MCM/Settings/Keybinds.json"};
			auto saved = LoadUserKeybinds(path);
			if (saved.state == KeybindFileState::kMalformed)
				return "MCM's saved hotkeys could not be read.";
			const auto* previous = saved.Find(editor.mod, editor.id);
			if (!requested) {
				if (!current.code && previous)
					current = {previous->keycode, static_cast<int>(previous->modifiers)};
				return {};
			}
			if (*requested == current && (!previous ||
				(previous->keycode == current.code && previous->modifiers == static_cast<unsigned>(current.modifiers)))) return {};
			for (const auto& slot : saved.bindings) {
				if ((slot.modName != editor.mod || slot.id != editor.id) &&
					slot.keycode == requested->code && slot.modifiers == static_cast<unsigned>(requested->modifiers))
					return "That combination already has a saved binding.";
			}

			auto apply = [&]() -> std::string {
				Value accepted;
				bool ok{};
				if (!requested->code) {
					if (!current.code && previous) {
						const std::array<Value,4> args{id[0],id[1],Value{previous->keycode},
							Value{static_cast<int>(previous->modifiers)}};
						if (!InvokeMcm("SetKeybind", accepted, args) || !accepted.IsBoolean() || !accepted.GetBoolean())
							return "MCM could not load the previous binding.";
					}
					ok = InvokeMcm("ClearKeybind", accepted, id);
				} else {
					Value info;
					std::array<Value,2> chord{Value{requested->code}, Value{requested->modifiers}};
					if (!InvokeMcm("GetKeybind", info, chord)) return "MCM could not check for a conflict.";
					const auto owner = Integer(info, "keybindType");
					if (!owner) return "MCM could not check for a conflict.";
					if (*owner == 1 || *owner == 3) return "That combination already has a binding.";
					std::array<Value,4> args{id[0],id[1],chord[0],chord[1]};
					ok = InvokeMcm(current.code ? "RemapKeybind" : "SetKeybind", accepted, args);
				}
				if (!ok || !accepted.IsBoolean() || !accepted.GetBoolean()) return "MCM rejected this binding.";
				Value ignored;
				if (!InvokeMcm("OnMCMClose", ignored)) return "MCM could not save this binding.";
				return {};
			};
			std::string error;
			const bool committed = CommitUserKeybind(path, editor.mod, editor.id,
				{requested->code, static_cast<uint32_t>(requested->modifiers), editor.mod, editor.id},
				[&] { error = apply(); return error.empty(); });
			if (!error.empty()) return error;
			const auto after = Query(id);
			if (after) current = *after;
			if (!committed || !after || current != *requested) return "MCM could not confirm the change.";
			return {};
		}
		void Queue(const std::shared_ptr<Editor>& editor, std::optional<Chord> chord, const Support::TextCatalog& catalog)
		{
			editor->busy = true;
			editor->needsRead = false;
			F4SE::GetTaskInterface()->AddUITask([editor, chord, &catalog] {
				Chord current;
				auto status = Update(*editor, chord, current);
				std::scoped_lock lock(editor->mutex);
				if (status.empty() || current.code)
					editor->label = current.code ? FormatKeybind(current.code,current.modifiers,catalog) : "Unbound";
				editor->status = std::move(status);
				editor->busy = false;
			});
		}
		bool GameFocused()
		{
			DWORD process{};
			GetWindowThreadProcessId(GetForegroundWindow(), &process);
			return process == GetCurrentProcessId();
		}
		std::bitset<256> PressedKeys()
		{
			std::bitset<256> keys;
			for (int key = 1; key < 256; ++key)
				keys[key] = (GetAsyncKeyState(key) & 0x8000) != 0;
			return keys;
		}
		int McmCode(int key)
		{
			switch (key) {
			case VK_LBUTTON: return 256;
			case VK_RBUTTON: return 257;
			case VK_MBUTTON: return 258;
			case VK_XBUTTON1: return 259;
			case VK_XBUTTON2: return 260;
			case VK_NUMLOCK: return 0x45;
			case VK_PAUSE: return 0xc5;
			case VK_SNAPSHOT: return 0xb7;
			case VK_SHIFT: case VK_CONTROL: case VK_MENU:
			case VK_LWIN: case VK_RWIN: return 0;
			}
			if (key >= VK_LSHIFT && key <= VK_RMENU) return 0;
			const auto scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
			return (scan & 0xff) | ((scan & 0xff00) ? 0x80 : 0);
		}
		void Draw(const std::shared_ptr<Editor>& editor, Capture& capture, const Support::TextCatalog& catalog)
		{
			std::scoped_lock lock(editor->mutex);
			if (editor->needsRead && !editor->busy) Queue(editor, {}, catalog);
			bool listening = capture.active == editor.get();
			const auto label = listening ? "Press a key (Tab clears, Esc cancels)" : editor->label.c_str();
			if (dmui::ui::Button(label) && !editor->busy && !listening && GameFocused()) {
				capture.active = editor.get();
				capture.down = PressedKeys();
				editor->status.clear();
			} else if (listening) {
				if (!GameFocused()) { capture.active = nullptr; return; }
				const auto down = PressedKeys();
				const auto pressed = down & ~capture.down;
				capture.down = down;
				if (pressed[VK_ESCAPE]) { capture.active = nullptr; return; }
				int mods = int(down[VK_SHIFT]) | int(down[VK_CONTROL]) * 2 | int(down[VK_MENU]) * 4;
				for (int key = 1; key < 256; ++key) {
					if (!pressed[key]) continue;
					const auto code = McmCode(key);
					if (!code) continue;
					capture.active = nullptr;
					Queue(editor, key == VK_TAB ? Chord{} : Chord{code,mods}, catalog);
					break;
				}
			}
			if (!editor->status.empty()) dmui::ui::TextWrapped("%s", editor->status.c_str());
		}
	}

	std::function<void()> AttachHotkeyEditors(MappedPage& page, const KeybindDefinitions& defs,
		const Support::TextCatalog& catalog)
	{
		auto capture = std::make_shared<Capture>();
		std::vector<std::shared_ptr<Editor>> editors;
		for (auto& row : page.rows) {
			if (!row.keybindId || !defs.Contains(*row.keybindId)) continue;
			auto* setting = FindSettingDescriptor(page.settings, row.id);
			if (!setting) continue;
			auto editor = std::make_shared<Editor>();
			editor->mod = defs.modName;
			editor->id = *row.keybindId;
			editor->label = std::get<std::string>(setting->defaultValue);
			setting->control = dmui::ReadOnlySettingControl{[editor,capture,&catalog] { Draw(editor,*capture,catalog); }};
			editors.push_back(std::move(editor));
		}
		return [editors = std::move(editors), capture] {
			capture->active = nullptr;
			for (const auto& editor : editors) {
				std::scoped_lock lock(editor->mutex);
				editor->needsRead = true;
			}
		};
	}
}
