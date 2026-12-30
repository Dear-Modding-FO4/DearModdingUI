#pragma once

#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/MCM/ClientDiagnosticReporter.h>
#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/PageAdapter.h>
#include <DearModdingUI/MCM/TaskScheduler.h>
#include <DearModdingUI/MCM/ValueSource.h>

#include <DearModdingUI/Client.h>

#include <Support/Revision.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI::MCM
{
	struct ModIdentity
	{
		std::string clientId;
		std::string displayName;
		// MCM's own name for the mod, which its saved files use.
		std::string modName;
	};

	// a_folder is the config folder's name, which keeps ids stable per install.
	[[nodiscard]] ModIdentity MakeModIdentity(
		const LoadResult& a_result,
		std::string_view a_folder);

	// What a bridged mod runs on; every member must outlive the mod.
	struct BridgeServices
	{
		const Support::TextCatalog& text;
		ValueSource& values;
		ActionExecutor& actions;
		TaskScheduler& scheduler;
		FileListingAdapter& files;
		ClientDiagnosticReporter& diagnostics;
		McmStateResolver state;
		// Advances when a save loads, which replaces every value.
		const Support::Revision& saves;
		// Advances when a script asks open menus to read their values again.
		const Support::Revision& menus;
		KeyLabeler keyLabel;
		// Empty leaves hotkeys read-only.
		KeybindEditorFactory createKeybindEditor;
		// Null leaves image rows out.
		MovieClipOpener openClip{};
	};

	// One MCM config as a client: connected, with its pages and their activity.
	class BridgedMod
	{
	public:
		struct PageRecord
		{
			std::string name;
			PageCompatibilitySummary compatibility;
			size_t emittedRows{};
			bool registered{};
		};

		struct Opened
		{
			dmui::Result connected;
			// Rejected pages included; empty when the connection failed.
			std::vector<PageRecord> pages;
			dmui::Result observer;
		};

		// Runs first on every page activity, for what only the runtime does.
		using ActivityHook = std::function<void(const dmui::PageActivity&)>;

		BridgedMod(
			ModIdentity a_identity,
			dmui::Version a_version,
			BridgeServices a_services);

		BridgedMod(const BridgedMod&) = delete;
		BridgedMod& operator=(const BridgedMod&) = delete;

		[[nodiscard]] Opened Open(
			std::vector<MappedPage> a_pages,
			const std::filesystem::path& a_config,
			const KeybindDefinitions& a_definitions,
			const UserKeybinds& a_keybinds,
			ActivityHook a_onActivity = {});

		// Valid to use once Open has connected.
		[[nodiscard]] dmui::Client& Client() noexcept { return client_; }

	private:
		struct Entry
		{
			std::unique_ptr<MappedPage> page;
			std::unique_ptr<PageAdapter> adapter;
			FileChoiceController fileChoices;
			dmui::Page handle;
		};

		std::vector<PageRecord> AddPages(
			std::vector<MappedPage> a_pages,
			const std::filesystem::path& a_config,
			const KeybindDefinitions& a_definitions,
			const UserKeybinds& a_keybinds);
		void PageChanged(const dmui::PageActivity& a_activity);
		[[nodiscard]] Entry* Find(dmui::Page a_page) noexcept;

		std::string clientId_;
		std::string modName_;
		BridgeServices services_;
		// Before the client: the host keeps pointers into the adapters' fields.
		std::vector<Entry> pages_;
		dmui::Client client_;
	};
}
