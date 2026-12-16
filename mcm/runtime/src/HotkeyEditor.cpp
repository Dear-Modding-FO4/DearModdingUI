#include <DearModdingUI/MCM/HotkeyEditor.h>
#include <DearModdingUI/MCM/NativeMCM.h>
#include <DearModdingUI/MCM/PageLookup.h>
#include <DearModdingUI/MCM/BridgeText.h>
#include <DearModdingUI/MCM/F4SETaskScheduler.h>
#include <Platform/files/FileMove.h>
#include <Platform/input/BindingCapture.h>

#include <array>
#include <mutex>

namespace DearModdingUI::MCM
{
	namespace
	{
		using Value = Scaleform::GFx::Value;
		struct Chord
		{
			int code{}, modifiers{};
			bool operator==(const Chord&) const = default;
		};

		struct Editor
		{
			std::string mod, id, label, status;
			std::mutex mutex;
			bool busy{}, needsRead{true};
		};

		struct Capture
		{
			Editor* active{};
			EngineKeys::BindingKeys keys;
		};

		std::optional<int> Integer(const Value& object, const char* name)
		{
			Value member;
			if (!object.IsObject() || !object.GetMember(name, &member) || !member.IsInt())
				return {};
			return member.GetInt();
		}

		std::optional<Chord> Query(const std::array<Value, 2>& id)
		{
			Value info;
			if (!InvokeMcm("GetKeybind", info, id))
				return {};
			auto code = Integer(info, "keycode"), mods = Integer(info, "modifiers");
			if (!code || !mods)
				return {};
			return Chord{*code, *mods};
		}

		std::string Update(const Editor& editor, std::optional<Chord> requested, Chord& current)
		{
			std::array<Value, 2> id{Value{editor.mod.c_str()}, Value{editor.id.c_str()}};
			const auto before = Query(id);
			if (!before)
				return "MCM could not read this binding.";
			current = *before;
			const std::filesystem::path path{"Data/MCM/Settings/Keybinds.json"};
			if (!RecoverUserKeybinds(Files::MoveWithWriteThrough, path))
				return "MCM hotkey backup could not be restored.";
			auto saved = LoadUserKeybinds(path);
			if (saved.state == KeybindFileState::kMalformed)
				return "MCM's saved hotkeys could not be read.";
			const auto* previous = saved.Find(editor.mod, editor.id);
			if (!requested)
			{
				if (!current.code && previous)
					current = {previous->keycode, static_cast<int>(previous->modifiers)};
				return {};
			}

			if (*requested == current &&
				((!previous && !current.code) ||
					(previous && previous->keycode == current.code &&
						previous->modifiers == static_cast<unsigned>(current.modifiers))))
				return {};
			for (const auto& slot : saved.bindings)
			{
				if ((slot.modName != editor.mod || slot.id != editor.id) &&
					slot.keycode == requested->code &&
					slot.modifiers == static_cast<unsigned>(requested->modifiers))
					return "That combination already has a saved binding.";
			}

			bool changed = false;
			auto apply = [&]() -> std::string
			{
				Value accepted{true};
				bool ok = true;
				if (!requested->code)
				{
					if (!current.code && previous)
					{
						const std::array<Value, 4> args{id[0],
							id[1],
							Value{previous->keycode},
							Value{static_cast<int>(previous->modifiers)}};
						if (!InvokeMcm("SetKeybind", accepted, args) || !accepted.IsBoolean() ||
							!accepted.GetBoolean())
							return "MCM could not load the previous binding.";
						changed = true;
					}

					ok = InvokeMcm("ClearKeybind", accepted, id);
				}
				else if (*requested != current)
				{
					Value info;
					std::array<Value, 2> chord{Value{requested->code}, Value{requested->modifiers}};
					if (!InvokeMcm("GetKeybind", info, chord))
						return "MCM could not check for a conflict.";
					const auto owner = Integer(info, "keybindType");
					if (!owner)
						return "MCM could not check for a conflict.";
					if (*owner == 1 || *owner == 3)
						return "That combination already has a binding.";
					std::array<Value, 4> args{id[0], id[1], chord[0], chord[1]};
					ok = InvokeMcm(current.code ? "RemapKeybind" : "SetKeybind", accepted, args);
				}

				if (!ok || !accepted.IsBoolean() || !accepted.GetBoolean())
					return "MCM rejected this binding.";
				changed = true;
				Value ignored;
				if (!InvokeMcm("OnMCMClose", ignored))
					return "MCM could not save this binding.";
				if (Query(id) != requested)
					return "MCM could not confirm the change.";
				return {};
			};

			std::string error;
			const bool committed = CommitUserKeybind(Files::MoveWithWriteThrough, path,
				editor.mod,
				editor.id,
				{requested->code,
					static_cast<uint32_t>(requested->modifiers),
					editor.mod,
					editor.id},
				[&]
				{
					error = apply();
					return error.empty();
				});
			if (committed)
			{
				current = *requested;
				return {};
			}

			// The file transaction restores disk state. Undo any live remap without
			// calling OnMCMClose again, which would overwrite the restored file.
			if (changed)
			{
				const auto live = Query(id);
				if (live && live != before)
				{
					Value ignored;
					if (!before->code)
						InvokeMcm("ClearKeybind", ignored, id);
					else
					{
						const std::array<Value, 4> args{
							id[0], id[1], Value{before->code}, Value{before->modifiers}};
						InvokeMcm(live->code ? "RemapKeybind" : "SetKeybind", ignored, args);
					}
				}

				const auto restored = Query(id);
				if (restored)
					current = *restored;
				if (restored != before)
					return "MCM could not restore the previous hotkey.";
			}

			return error.empty() ? "MCM could not save this binding." : error;
		}

		void Queue(const std::shared_ptr<Editor>& editor, std::optional<Chord> chord,
			const Support::TextCatalog& catalog)
		{
			editor->needsRead = false;
			try
			{
				F4SETaskScheduler{}.ScheduleUi(
					[editor, chord, &catalog]
					{
						Chord current;
						std::string status;
						std::string label;
						try
						{
							status = Update(*editor, chord, current);
							if (status.empty() || current.code)
								label =
									current.code
										? FormatKeybind(current.code, current.modifiers, catalog)
										: BridgeText::Render(BridgeText::kUnbound, catalog);
						}
						catch (const std::exception& error)
						{
							status = error.what();
						}

						std::scoped_lock lock(editor->mutex);
						if (!label.empty())
							editor->label = std::move(label);
						editor->status = std::move(status);
						editor->busy = false;
					});
				editor->busy = true;
			}
			catch (const std::exception& error)
			{
				editor->status = error.what();
			}
		}

		void Draw(const std::shared_ptr<Editor>& editor, Capture& capture,
			const Support::TextCatalog& catalog)
		{
			std::scoped_lock lock(editor->mutex);
			if (editor->needsRead && !editor->busy)
				Queue(editor, {}, catalog);
			constexpr auto prompt = "Bind MCM hotkey";
			if (dmui::ui::Button(editor->label.c_str()) && !editor->busy && !capture.active)
			{
				const auto keys = EngineKeys::ReadBindingKeys();
				if (!keys)
					return;
				capture.active = editor.get();
				capture.keys = *keys;
				editor->status.clear();
				dmui::ui::OpenPopup(prompt);
			}

			if (capture.active == editor.get())
			{
				bool open = true;
				dmui::ui::ModalScope popup(prompt, open, false);
				if (!popup)
				{
					if (!open)
						capture.active = nullptr;
					return;
				}

				dmui::ui::TextUnformatted("Press a key. Tab clears the binding. Escape cancels.");
				const auto keys = EngineKeys::ReadBindingKeys();
				if (!keys)
				{
					dmui::ui::CloseCurrentPopup();
					capture.active = nullptr;
					return;
				}

				const auto press = keys->PressedSince(capture.keys);
				capture.keys = *keys;
				// The shell dismisses this popup on Escape. Leave it open until
				// the input router has consumed the press, even if polling sees it first.
				if (keys->EscapeDown())
					return;
				if (press)
				{
					constexpr auto tab = 0x0F;
					dmui::ui::CloseCurrentPopup();
					capture.active = nullptr;
					Queue(editor, press->code == tab ? Chord{} : Chord{press->code, press->modifiers}, catalog);
				}
			}

			if (!editor->status.empty())
				dmui::ui::TextWrapped("%s", editor->status.c_str());
		}
	}

	std::function<void()> AttachHotkeyEditors(
		MappedPage& page, const KeybindDefinitions& defs, const Support::TextCatalog& catalog)
	{
		auto capture = std::make_shared<Capture>();
		std::vector<std::shared_ptr<Editor>> editors;
		for (auto& row : page.rows)
		{
			if (!row.keybindId || !row.keybindInertState ||
				row.keybindInertState->governingReason != InertReason::kNone)
				continue;
			auto* setting = FindSettingDescriptor(page.settings, row.id);
			if (!setting)
				continue;
			auto editor = std::make_shared<Editor>();
			editor->mod = defs.modName;
			editor->id = *row.keybindId;
			editor->label = std::get<std::string>(setting->defaultValue);
			setting->control = dmui::ReadOnlySettingControl{
				[editor, capture, &catalog] { Draw(editor, *capture, catalog); }};
			editors.push_back(std::move(editor));
		}

		return [editors = std::move(editors), capture]
		{
			capture->active = nullptr;
			for (const auto& editor : editors)
			{
				std::scoped_lock lock(editor->mutex);
				editor->needsRead = true;
			}
		};
	}
}
