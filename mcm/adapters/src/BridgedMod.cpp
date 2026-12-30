#include <DearModdingUI/MCM/BridgedMod.h>

#include <DearModdingUI/MCM/SettingsIni.h>
#include <DearModdingUI/host/ClientOrigin.h>

#include <Support/Utf8.h>

#include <algorithm>
#include <format>
#include <utility>

namespace DearModdingUI::MCM
{
	namespace
	{
		[[nodiscard]] uint64_t HashText(std::string_view a_value) noexcept
		{
			uint64_t hash{ 14695981039346656037ull };
			for (const auto character : a_value)
			{
				hash ^= static_cast<unsigned char>(character);
				hash *= 1099511628211ull;
			}
			return hash;
		}

		[[nodiscard]] std::string ClientId(
			std::string_view a_modName,
			std::string_view a_folder)
		{
			std::string sanitized;
			sanitized.reserve((std::min)(a_modName.size(), size_t{ 48 }));
			for (const auto character : a_modName)
			{
				const auto ascii = static_cast<unsigned char>(character);
				if ((ascii >= 'A' && ascii <= 'Z') ||
					(ascii >= 'a' && ascii <= 'z') ||
					(ascii >= '0' && ascii <= '9') ||
					ascii == '.' || ascii == '_' || ascii == '-')
					sanitized.push_back(static_cast<char>(ascii));
				else
					sanitized.push_back('-');
				if (sanitized.size() == 48)
					break;
			}
			if (sanitized.empty())
				sanitized = "mod";
			return std::format(
				"dear-modding.mcm.{}.{:016x}",
				sanitized,
				HashText(a_folder));
		}
	}

	ModIdentity MakeModIdentity(
		const LoadResult& a_result,
		std::string_view a_folder)
	{
		const auto& configuration = *a_result.configuration;
		return {
			ClientId(configuration.modName, a_folder),
			a_result.displayName.empty() ?
				std::string{ configuration.modName.empty() ?
						a_folder :
						std::string_view{ configuration.modName } } :
				a_result.displayName,
			configuration.modName
		};
	}

	BridgedMod::BridgedMod(
		ModIdentity a_identity,
		dmui::Version a_version,
		BridgeServices a_services) :
		clientId_(a_identity.clientId),
		modName_(std::move(a_identity.modName)),
		services_(std::move(a_services)),
		client_(dmui::ClientInfo{
			.id = a_identity.clientId,
			.name = a_identity.displayName,
			.version = a_version,
			// MCM configs carry no icon field, so bridged mods cannot declare one.
			.icon = "plugs-connected"
		})
	{}

	BridgedMod::Opened BridgedMod::Open(
		std::vector<MappedPage> a_pages,
		const std::filesystem::path& a_config,
		const KeybindDefinitions& a_definitions,
		const UserKeybinds& a_keybinds,
		ActivityHook a_onActivity)
	{
		Opened opened;
		opened.connected = client_.Connect();
		if (!opened.connected)
			return opened;
		MarkMCMClient(clientId_);
		services_.diagnostics.Attach(client_);
		opened.pages = AddPages(
			std::move(a_pages), a_config, a_definitions, a_keybinds);
		opened.observer = client_.AddPageActivityObserver(
			[this, onActivity = std::move(a_onActivity)](
				const dmui::PageActivity& a_activity) {
				if (onActivity)
					onActivity(a_activity);
				PageChanged(a_activity);
			});
		return opened;
	}

	std::vector<BridgedMod::PageRecord> BridgedMod::AddPages(
		std::vector<MappedPage> a_pages,
		const std::filesystem::path& a_config,
		const KeybindDefinitions& a_definitions,
		const UserKeybinds& a_keybinds)
	{
		std::vector<PageRecord> records;
		const auto folder = a_config.parent_path();
		const auto defaults = LoadSettingsIni(folder / "settings.ini");
		// MCM also accepts settings that exist only in the saved file.
		const auto saved = LoadSettingsIni(
			folder.parent_path().parent_path() / "Settings" /
			Support::PathFromUtf8(modName_ + ".ini"));
		const auto source =
			Support::PathToUtf8(a_config).value_or(std::string{});
		for (size_t index = 0; index < a_pages.size(); ++index)
		{
			auto page = std::make_unique<MappedPage>(std::move(a_pages[index]));
			ApplyDeclarations(*page, defaults, saved);
			ApplyKeybinds(
				*page,
				a_definitions,
				a_keybinds,
				services_.diagnostics,
				services_.keyLabel,
				services_.text);
			if (services_.createKeybindEditor)
				AttachKeybindEditors(*page, a_definitions, services_.createKeybindEditor);
			ResolveActionAvailability(*page, services_.actions);
			auto fileChoices = AttachFileChoices(
				*page,
				services_.files,
				services_.scheduler,
				services_.diagnostics,
				source,
				services_.text);
			BindPage(*page, services_.values, services_.state, services_.text);
			const auto summary = SummarizeCompatibility(*page);
			const auto compatibility = SummarizeActionableCompatibility(*page);
			if (!compatibility.empty())
			{
				page->notes.push_back({
					"dearmodding.mcm.compatibility",
					compatibility.Render(services_.text),
					false
				});
			}
			if (!compatibility.empty())
				services_.diagnostics.ReportSummary(
					dmui::Severity::kWarning,
					page->displayName,
					compatibility.English());
			records.push_back({
				page->displayName,
				summary,
				static_cast<size_t>(std::ranges::count_if(
					page->rows,
					[](const MappedRow& a_row) {
						return a_row.IsControl() && a_row.emitted;
					})),
				false
			});
			BindActions(
				*page,
				services_.actions,
				services_.values,
				services_.diagnostics,
				services_.text);
			auto adapter = std::make_unique<PageAdapter>(
				*page, services_.text, PageClips{ client_, services_.openClip });
			auto* drawn = adapter.get();
			auto* mapped = page.get();
			const auto registered = client_.AddPage(
				{
					.id = page->id,
					.name = page->displayName,
					.sortKey = static_cast<int32_t>(index)
				},
				[this, mapped, drawn] {
					services_.values.PreparePage(
						*mapped,
						services_.saves.Current(),
						services_.menus.Current(),
						services_.state());
					PumpActions(*mapped);
					drawn->Draw();
				},
				adapter->Fields());
			if (!registered)
				continue;
			records.back().registered = true;
			pages_.push_back({
				std::move(page),
				std::move(adapter),
				std::move(fileChoices),
				registered
			});
		}
		return records;
	}

	BridgedMod::Entry* BridgedMod::Find(dmui::Page a_page) noexcept
	{
		const auto found = std::ranges::find(pages_, a_page, &Entry::handle);
		return found == pages_.end() ? nullptr : &*found;
	}

	void BridgedMod::PageChanged(const dmui::PageActivity& a_activity)
	{
		if (auto* closed = Find(a_activity.previous))
			closed->adapter->Close();
		if (auto* opened = Find(a_activity.active))
		{
			opened->fileChoices.Refresh();
			opened->page->valueRevision = 0;
		}
	}
}
