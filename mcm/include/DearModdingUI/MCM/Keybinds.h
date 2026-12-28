#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/DiagnosticReporter.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI::MCM
{
	enum class KeybindFileState : uint8_t
	{
		kMissing,
		kLoaded,
		kMalformed
	};

	struct KeybindDefinitions
	{
		KeybindFileState state{ KeybindFileState::kMissing };
		std::string modName;
		std::vector<std::string> ids;
		std::map<std::string, Action> actions;

		[[nodiscard]] bool Contains(std::string_view a_id) const noexcept;
	};

	struct UserKeybind
	{
		int32_t keycode{};
		uint32_t modifiers{};
		std::string modName;
		std::string id;

		// MCM saves names in whatever case the game first saw them.
		[[nodiscard]] bool Is(std::string_view a_modName, std::string_view a_id) const noexcept;
	};

	struct UserKeybinds
	{
		KeybindFileState state{ KeybindFileState::kMissing };
		std::vector<UserKeybind> bindings;

		[[nodiscard]] const UserKeybind* Find(
			std::string_view a_modName,
			std::string_view a_id) const noexcept;
	};

	[[nodiscard]] KeybindDefinitions ParseKeybindDefinitions(
		std::string_view a_json) noexcept;

	[[nodiscard]] KeybindDefinitions LoadKeybindDefinitions(
		const std::filesystem::path& a_path) noexcept;

	[[nodiscard]] UserKeybinds ParseUserKeybinds(
		std::string_view a_json) noexcept;

	[[nodiscard]] UserKeybinds LoadUserKeybinds(
		const std::filesystem::path& a_path) noexcept;

	using MoveBindingFile = bool(const std::filesystem::path& source,
		const std::filesystem::path& destination, bool replace) noexcept;

	bool RecoverUserKeybinds(MoveBindingFile& moveFile, const std::filesystem::path& path) noexcept;

	// Preserve saved bindings for mods outside MCM's current in-memory registry.
	bool CommitUserKeybind(MoveBindingFile& moveFile, const std::filesystem::path& path, std::string_view mod,
		std::string_view id, const UserKeybind& requested, const std::function<bool()>& commit);

	// Leaves only this binding; CommitUserKeybind restores the others.
	bool WriteUserKeybind(const std::filesystem::path& path, const UserKeybind& requested);

	// Names a key from the code the engine reports for it.
	using KeyLabeler = std::string_view (*)(uint32_t) noexcept;

	[[nodiscard]] std::string FormatKeybind(
		int32_t a_keycode,
		uint32_t a_modifiers,
		KeyLabeler a_label,
		const Support::TextCatalog& a_catalog = Support::EnglishCatalog());
	void ApplyKeybinds(
		MappedPage& a_page,
		const KeybindDefinitions& a_definitions,
		const UserKeybinds& a_bindings,
		DiagnosticReporter& a_diagnostics,
		KeyLabeler a_label,
		const Support::TextCatalog& a_catalog = Support::EnglishCatalog()) noexcept;

	// One hotkey as the game holds it. Its page calls this while drawing.
	class KeybindEditor
	{
	public:
		struct State
		{
			// Empty while unbound.
			std::string label;
			// Why the last read or change failed; empty for none.
			std::string status;
			bool busy{};
		};

		KeybindEditor() = default;
		virtual ~KeybindEditor() = default;
		KeybindEditor(const KeybindEditor&) = delete;
		KeybindEditor& operator=(const KeybindEditor&) = delete;

		[[nodiscard]] virtual State Read() = 0;
		// Host chord text such as "Ctrl+F5"; "none" unbinds.
		virtual void Bind(std::string_view a_chord) = 0;
		// Reads the binding again at the next Read.
		virtual void Reset() = 0;
	};

	using KeybindEditorFactory = std::function<std::shared_ptr<KeybindEditor>(
		std::string_view a_modName, std::string_view a_id, std::string a_label)>;

	// After ApplyKeybinds; an unbound hotkey becomes usable.
	void AttachKeybindEditors(
		MappedPage& a_page,
		const KeybindDefinitions& a_definitions,
		const KeybindEditorFactory& a_create);
}
