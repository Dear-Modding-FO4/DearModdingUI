#pragma once

#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/DiagnosticReporter.h>
#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/PageAdapter.h>
#include <DearModdingUI/MCM/TaskScheduler.h>
#include <DearModdingUI/MCM/ValueSource.h>

#include <DearModdingUI/Client.h>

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
		DiagnosticReporter& diagnostics;
		McmStateResolver state;
	};

	// One MCM config as a client: its pages, from the config to the host.
	class BridgedMod
	{
	public:
		using PageBound = std::function<void(
			const MappedPage&,
			const PageCompatibilitySummary&,
			const Support::Message& a_compatibility)>;
		using PageRejected = std::function<void(const MappedPage&)>;

		BridgedMod(
			ModIdentity a_identity,
			dmui::Version a_version,
			BridgeServices a_services);

		BridgedMod(const BridgedMod&) = delete;
		BridgedMod& operator=(const BridgedMod&) = delete;

		// Connect it before adding pages.
		[[nodiscard]] dmui::Client& Client() noexcept { return *client_; }
		[[nodiscard]] const dmui::Client& Client() const noexcept { return *client_; }
		[[nodiscard]] size_t PageCount() const noexcept { return pages_.size(); }

		// Returns how many control rows the pages emit, rejected ones included.
		size_t AddPages(
			std::vector<MappedPage> a_pages,
			const std::filesystem::path& a_config,
			const UserKeybinds& a_keybinds,
			const PageBound& a_onBound,
			const PageRejected& a_onRejected);

		// For the page activity observer; unknown pages are ignored.
		void PageActivated(dmui::Page a_page);
		void RefreshAll();

	private:
		struct Entry
		{
			std::unique_ptr<MappedPage> page;
			std::unique_ptr<PageAdapter> adapter;
			FileChoiceController fileChoices;
			dmui::Page handle;
		};

		ModIdentity identity_;
		BridgeServices services_;
		// Before the client: the host keeps pointers into the adapters' fields.
		std::vector<Entry> pages_;
		std::unique_ptr<dmui::Client> client_;
	};
}
