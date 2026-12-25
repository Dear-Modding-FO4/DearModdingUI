#include <DearModdingUI/MCM/HotkeyEditor.h>
#include <DearModdingUI/MCM/NativeMCM.h>
#include <DearModdingUI/MCM/Standalone.h>
#include <DearModdingUI/MCM/PageLookup.h>
#include <DearModdingUI/MCM/BridgeText.h>
#include <DearModdingUI/MCM/F4SETaskScheduler.h>
#include <Platform/files/FileMove.h>
#include <Platform/input/BindingCapture.h>
#include <Platform/input/EngineKeys.h>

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

		// Empty on success.
		Support::Message Update(const Editor& editor, std::optional<Chord> requested, Chord& current)
		{
			std::array<Value, 2> id{Value{editor.mod.c_str()}, Value{editor.id.c_str()}};
			const auto before = Standalone::Active() ? Chord{} : Query(id);
			if (!before)
				return Support::Message{ BridgeText::kHotkeyReadFailed };
			current = *before;
			const std::filesystem::path path{"Data/MCM/Settings/Keybinds.json"};
			if (!RecoverUserKeybinds(Files::MoveWithWriteThrough, path))
				return Support::Message{ BridgeText::kHotkeyBackupFailed };
			auto saved = LoadUserKeybinds(path);
			if (saved.state == KeybindFileState::kMalformed)
				return Support::Message{ BridgeText::kReasonKeybindBindingsInvalid };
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
				if (!slot.Is(editor.mod, editor.id) &&
					slot.keycode == requested->code &&
					slot.modifiers == static_cast<unsigned>(requested->modifiers))
					return Support::Message{ BridgeText::kHotkeyConflict };
			}

			const UserKeybind binding{ requested->code, static_cast<uint32_t>(requested->modifiers), editor.mod, editor.id };
			bool changed = false;
			auto apply = [&]() -> Support::Message
			{
				if (Standalone::Active())
					return WriteUserKeybind(path, binding) ?
						Support::Message{} : Support::Message{ BridgeText::kHotkeySaveFailed };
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
							return Support::Message{ BridgeText::kHotkeyPreviousFailed };
						changed = true;
					}

					ok = InvokeMcm("ClearKeybind", accepted, id);
				}
				else if (*requested != current)
				{
					Value info;
					std::array<Value, 2> chord{Value{requested->code}, Value{requested->modifiers}};
					if (!InvokeMcm("GetKeybind", info, chord))
						return Support::Message{ BridgeText::kHotkeyConflictUnknown };
					const auto owner = Integer(info, "keybindType");
					if (!owner)
						return Support::Message{ BridgeText::kHotkeyConflictUnknown };
					if (*owner == 1 || *owner == 3)
						return Support::Message{ BridgeText::kHotkeyConflict };
					std::array<Value, 4> args{id[0], id[1], chord[0], chord[1]};
					ok = InvokeMcm(current.code ? "RemapKeybind" : "SetKeybind", accepted, args);
				}

				if (!ok || !accepted.IsBoolean() || !accepted.GetBoolean())
					return Support::Message{ BridgeText::kHotkeyRejected };
				changed = true;
				Value ignored;
				if (!InvokeMcm("OnMCMClose", ignored))
					return Support::Message{ BridgeText::kHotkeySaveFailed };
				if (Query(id) != requested)
					return Support::Message{ BridgeText::kHotkeyUnconfirmed };
				return {};
			};

			Support::Message error;
			const bool committed = CommitUserKeybind(Files::MoveWithWriteThrough, path,
				editor.mod,
				editor.id,
				binding,
				[&]
				{
					error = apply();
					return error.empty();
				});
			if (committed)
			{
				if (Standalone::Active())
					Standalone::UseBindings(LoadUserKeybinds(path));
				current = *requested;
				return {};
			}

			// OnMCMClose here would overwrite the restored file.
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
					return Support::Message{ BridgeText::kHotkeyRestoreFailed };
			}

			return error.empty() ? Support::Message{ BridgeText::kHotkeySaveFailed } : error;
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
							const auto result = Update(*editor, chord, current);
							status = result.Render(catalog);
							if (result.empty() || current.code)
								label =
									current.code
										? FormatKeybind(current.code, current.modifiers,
												EngineKeys::Label, catalog)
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
			const auto prompt = BridgeText::Render(BridgeText::kBindHotkey, catalog) + "###mcm-hotkey";
			if (dmui::ui::Button(editor->label.c_str()) && !editor->busy && !capture.active)
			{
				const auto keys = EngineKeys::ReadBindingKeys();
				if (!keys)
					return;
				capture.active = editor.get();
				capture.keys = *keys;
				editor->status.clear();
				dmui::ui::OpenPopup(prompt.c_str());
			}

			if (capture.active == editor.get())
			{
				bool open = true;
				dmui::ui::ModalScope popup(prompt.c_str(), open, false);
				if (!popup)
				{
					if (!open)
						capture.active = nullptr;
					return;
				}

				dmui::ui::TextUnformatted(BridgeText::Render(BridgeText::kBindPrompt, catalog));
				const auto keys = EngineKeys::ReadBindingKeys();
				if (!keys)
				{
					dmui::ui::CloseCurrentPopup();
					capture.active = nullptr;
					return;
				}

				const auto press = keys->PressedSince(capture.keys);
				capture.keys = *keys;
				// The shell closes this popup once it has consumed Escape.
				if (keys->EscapeDown())
					return;
				if (press)
				{
					dmui::ui::CloseCurrentPopup();
					capture.active = nullptr;
					Queue(editor, press->code == EngineKeys::kVirtualKeyTab ? Chord{} : Chord{press->code, press->modifiers}, catalog);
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
