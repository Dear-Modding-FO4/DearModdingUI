#include <DearModdingUI/MCM/HotkeyEditor.h>
#include <DearModdingUI/MCM/NativeMCM.h>
#include <DearModdingUI/MCM/Standalone.h>
#include <DearModdingUI/MCM/BridgeText.h>
#include <DearModdingUI/MCM/F4SETaskScheduler.h>
#include <Platform/files/FileMove.h>
#include <Platform/input/EngineKeys.h>
#include <Support/KeyCatalog.h>

#include <array>
#include <mutex>
#include <ranges>

namespace DearModdingUI::MCM
{
	namespace
	{
		using Value = Scaleform::GFx::Value;

		constexpr uint32_t kLeftWindows{ 0xDB };
		constexpr uint32_t kRightWindows{ 0xDC };

		struct Chord
		{
			int code{}, modifiers{};
			bool operator==(const Chord&) const = default;
		};

		struct Hotkey
		{
			std::string mod, id;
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
		Support::Message Update(const Hotkey& editor, std::optional<Chord> requested, Chord& current)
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

		// The engine never reports the wheel under these codes, so it would never fire.
		bool IsMcmBindable(uint32_t key) noexcept
		{
			const auto wheel = key - KeyCatalog::kMouseWheelOffset <
				static_cast<uint32_t>(KeyCatalog::kMouseWheelDirectionCount);
			return !wheel && key != kLeftWindows && key != kRightWindows;
		}

		// MCM holds one key with modifiers, as the engine's button events report it.
		std::optional<Chord> ParseChord(std::string_view text)
		{
			Chord chord;
			if (EqualsIgnoringCase(text, "none"))
				return chord;
			for (const auto part : std::views::split(text, '+'))
			{
				const std::string_view token{ part };
				if (EqualsIgnoringCase(token, "Shift"))
					chord.modifiers |= kHotkeyModifierShift;
				else if (EqualsIgnoringCase(token, "Ctrl"))
					chord.modifiers |= kHotkeyModifierControl;
				else if (EqualsIgnoringCase(token, "Alt"))
					chord.modifiers |= kHotkeyModifierAlt;
				else
				{
					const auto key = KeyCatalog::Parse(token);
					const auto code = key && IsMcmBindable(*key) ? EngineKeys::ToEngineCode(*key) : 0;
					if (!code || chord.code)
						return {};
					chord.code = static_cast<int>(code);
				}
			}
			return chord.code ? std::optional{ chord } : std::nullopt;
		}

		class Editor final :
			public KeybindEditor,
			public std::enable_shared_from_this<Editor>
		{
		public:
			Editor(std::string_view mod, std::string_view id, std::string label,
				const Support::TextCatalog& catalog) :
				hotkey{ std::string{ mod }, std::string{ id } },
				catalog(catalog),
				state{ std::move(label) }
			{}

			State Read() override
			{
				const std::scoped_lock lock(mutex);
				if (needsRead && !state.busy)
					Queue({});
				return state;
			}

			void Bind(std::string_view text) override
			{
				const auto chord = ParseChord(text);
				const std::scoped_lock lock(mutex);
				if (state.busy)
					return;
				if (chord)
					Queue(chord);
				else
					state.status = BridgeText::Render(BridgeText::kHotkeyRejected, catalog);
			}

			void Reset() override
			{
				const std::scoped_lock lock(mutex);
				needsRead = true;
			}

		private:
			// With the lock held; no chord only reads the binding.
			void Queue(std::optional<Chord> chord)
			{
				needsRead = false;
				try
				{
					F4SETaskScheduler{}.ScheduleUi(
						[self = shared_from_this(), chord] { self->Run(chord); });
					state.busy = true;
				}
				catch (const std::exception& error)
				{
					state.status = error.what();
				}
			}

			void Run(std::optional<Chord> chord)
			{
				Chord current;
				std::string status;
				std::optional<std::string> label;
				try
				{
					const auto result = Update(hotkey, chord, current);
					status = result.Render(catalog);
					if (current.code)
						label = FormatKeybind(
							current.code, current.modifiers, EngineKeys::Label, catalog);
					else if (result.empty())
						label.emplace();
				}
				catch (const std::exception& error)
				{
					status = error.what();
				}

				const std::scoped_lock lock(mutex);
				if (label)
					state.label = std::move(*label);
				state.status = std::move(status);
				state.busy = false;
			}

			const Hotkey hotkey;
			const Support::TextCatalog& catalog;
			std::mutex mutex;
			State state;
			bool needsRead{ true };
		};
	}

	KeybindEditorFactory GameKeybindEditors(const Support::TextCatalog& a_catalog)
	{
		return [&a_catalog](std::string_view a_modName, std::string_view a_id, std::string a_label) {
			return std::make_shared<Editor>(a_modName, a_id, std::move(a_label), a_catalog);
		};
	}
}
