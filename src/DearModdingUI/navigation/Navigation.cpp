#include <DearModdingUI/navigation/Navigation.h>
#include <DearModdingUI/presentation/IconResolver.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/Registry.h>
#include <DearModdingUI/localization/Localization.h>
#include <Support/CaseFold.h>

#include <algorithm>
#include <cassert>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		[[nodiscard]] std::string ClientCategoryText(
			const NavigationClient& a_client)
		{
			std::string result;
			for (const auto& category : a_client.categories)
			{
				if (category.displayName.empty())
					continue;
				if (!result.empty())
					result.push_back(' ');
				result.append(category.displayName);
			}
			return result;
		}

		[[nodiscard]] std::string FieldBreadcrumb(
			const std::vector<std::string>& a_path)
		{
			std::string result;
			for (const auto& part : a_path)
			{
				if (part.empty())
					continue;
				if (!result.empty())
					result.append(kPathSeparator);
				result.append(part);
			}
			return result;
		}

		[[nodiscard]] std::optional<NavigationMatchQuality> MatchQuality(
			const NavigationSearchRecord& a_record,
			std::string_view a_normalizedQuery)
		{
			if (a_record.normalizedDisplayName == a_normalizedQuery)
				return NavigationMatchQuality::kDisplayNameExact;
			if (a_record.normalizedDisplayName.starts_with(a_normalizedQuery))
				return NavigationMatchQuality::kDisplayNamePrefix;
			if (a_record.normalizedDisplayName.contains(a_normalizedQuery))
				return NavigationMatchQuality::kDisplayNameSubstring;
			if (a_record.normalizedClientDisplayName.contains(
					a_normalizedQuery))
				return NavigationMatchQuality::kClientDisplayName;
			if (a_record.normalizedCategory.contains(a_normalizedQuery))
				return NavigationMatchQuality::kCategory;
			if (a_record.normalizedId.contains(a_normalizedQuery))
				return NavigationMatchQuality::kId;
			if (a_record.normalizedSummary.contains(a_normalizedQuery))
				return NavigationMatchQuality::kSummary;
			return std::nullopt;
		}

		[[nodiscard]] NavigationSearchRecord MakeSearchRecord(
			NavigationSearchEntry a_entry)
		{
			NavigationSearchRecord result;
			result.normalizedClientDisplayName =
				Support::FoldCase(a_entry.clientDisplayName);
			result.normalizedId = Support::FoldCase(a_entry.id);
			result.normalizedDisplayName = Support::FoldCase(a_entry.displayName);
			result.normalizedCategory = Support::FoldCase(a_entry.category);
			result.normalizedSummary = Support::FoldCase(a_entry.summary);
			result.stableId.reserve(
				a_entry.clientId.size() + a_entry.id.size() + 8);
			result.stableId.append(a_entry.clientId);
			result.stableId.push_back('/');
			switch (a_entry.kind)
			{
			case NavigationItemKind::kClient:
				result.stableId.append("client/");
				break;
			case NavigationItemKind::kAction:
				result.stableId.append("action/");
				break;
			case NavigationItemKind::kPage:
				result.stableId.append("page/");
				break;
			case NavigationItemKind::kField:
				// Sorts after "page/" so a page outranks a field of the same name.
				result.stableId.append("setting/");
				break;
			}
			result.stableId.append(a_entry.id);
			result.entry = std::move(a_entry);
			return result;
		}
	}

	[[nodiscard]] char32_t ResolveNavigationClientIconGlyph(
		const NavigationClient& a_client) noexcept
	{
		return a_client.iconSelection.GlyphOr(PhosphorGlyph::kQuestion);
	}

	char32_t ResolveNavigationCategoryIconGlyph(
		const NavigationCategory& a_category) noexcept
	{
		return a_category.iconSelection.GlyphOr(PhosphorGlyph::kQuestion);
	}

	const NavigationClient* NavigationModel::FindClient(
		DMUI_ClientHandle a_client) const noexcept
	{
		const auto found = std::ranges::find_if(clients, [&](const auto& a_entry) {
			return a_entry.handle == a_client;
		});
		return found != clients.end() ? &*found : nullptr;
	}

	const NavigationPage* NavigationModel::FindPage(DMUI_PageHandle a_page) const noexcept
	{
		for (const auto& client : clients)
		{
			for (const auto& category : client.categories)
			{
				const auto found = std::ranges::find_if(category.pages, [&](const auto& a_entry) {
					return a_entry.handle == a_page;
				});
				if (found != category.pages.end())
					return &*found;
			}
		}
		return nullptr;
	}

	const NavigationClientSection* NavigationModel::FindSectionForClient(
		DMUI_ClientHandle a_client) const noexcept
	{
		for (const auto& section : sections)
		{
			for (const auto index : section.clientIndices)
			{
				assert(index < clients.size());
				if (clients[index].handle == a_client)
					return &section;
			}
		}
		return nullptr;
	}

	DMUI_PageHandle NavigationModel::FirstPage() const noexcept
	{
		for (const auto& client : clients)
		{
			for (const auto& category : client.categories)
			{
				if (!category.pages.empty())
					return category.pages.front().handle;
			}
		}
		return DMUI_INVALID_PAGE_HANDLE;
	}

	const char* HostPageName(HostPageKind a_kind) noexcept
	{
		switch (a_kind)
		{
		case HostPageKind::kHealth:
			return Localization::Text("$DMUI_Nav_HealthPage", "Health");
		case HostPageKind::kSettings:
			return Localization::Text("$DMUI_Nav_SettingsPage", "Settings");
		case HostPageKind::kChangelog:
			return Localization::Text("$DMUI_Nav_ChangelogPage", "Changelog");
		default:
			return Localization::Text("$DMUI_Nav_HomePage", "Home");
		}
	}

	const char* HostPageSummary(HostPageKind a_kind) noexcept
	{
		switch (a_kind)
		{
		case HostPageKind::kHealth:
			return Localization::Text(
				"$DMUI_Nav_HealthPageSummary",
				"Detailed host subsystem and registered mod status.");
		case HostPageKind::kSettings:
			return Localization::Text(
				"$DMUI_Nav_SettingsPageSummary",
				"Configure the shared menu interface, readability, and input.");
		case HostPageKind::kChangelog:
			return Localization::Text(
				"$DMUI_Nav_ChangelogPageSummary",
				"What changed in each version of DearModdingUI.");
		default:
			return Localization::Text(
				"$DMUI_Nav_HomePageSummary",
				"At-a-glance status for the shared menu host.");
		}
	}

	std::string PageRowLabel(
		const NavigationClient& a_client,
		const NavigationPage& a_page)
	{
		return "###DearModdingPage/" +
			a_client.id + "/" + a_page.id;
	}

	std::string NavigationCategoryKey(
		std::string_view a_clientId,
		std::string_view a_categoryId)
	{
		std::string key;
		key.reserve(a_clientId.size() + a_categoryId.size() + 1);
		key.append(a_clientId);
		key.push_back('/');
		key.append(a_categoryId);
		return key;
	}

	NavigationModel BuildNavigationModel(
		const std::vector<RegisteredClient>& a_clients,
		const std::vector<RegisteredCategory>& a_categories,
		const std::vector<RegisteredPage>& a_pages)
	{
		std::vector<const RegisteredClient*> orderedClients;
		orderedClients.reserve(a_clients.size());
		for (const auto& client : a_clients)
		{
			if (std::ranges::any_of(a_pages, [&](const auto& a_page) {
					return a_page.client == client.handle &&
						a_page.kind == DMUI_PAGE_KIND_SETTINGS;
				}))
				orderedClients.push_back(&client);
		}
		std::ranges::sort(orderedClients, [](const auto* a_left, const auto* a_right) {
			return std::tie(a_left->displayName, a_left->id) <
				std::tie(a_right->displayName, a_right->id);
		});

		NavigationModel model;
		model.clients.reserve(orderedClients.size());
		for (const auto* client : orderedClients)
		{
			NavigationClient navigationClient{
				client->handle,
				client->id,
				client->displayName,
				client->version,
				{},
				client->iconName,
				client->origin,
				client->bridgeSourceLabel,
				{}
			};

			std::vector<const RegisteredPage*> orderedPages;
			for (const auto& page : a_pages)
			{
				if (page.client == client->handle &&
					page.kind == DMUI_PAGE_KIND_SETTINGS)
					orderedPages.push_back(&page);
			}
			std::ranges::sort(orderedPages, [](const auto* a_left, const auto* a_right) {
				return std::tie(
					a_left->sortKey,
					a_left->displayName,
					a_left->id) <
					std::tie(
						a_right->sortKey,
						a_right->displayName,
						a_right->id);
			});

			NavigationCategory uncategorized{};
			for (const auto* page : orderedPages)
			{
				if (!page->categoryId.empty())
					continue;
				uncategorized.pages.push_back({
					page->handle,
					page->client,
					page->id,
					page->displayName,
					{},
					page->summary,
					page->sortKey,
					{},
					page->iconName,
					ResolveIconSelection(
						page->iconName,
						page->iconMetadata)
				});
			}
			if (!uncategorized.pages.empty())
				navigationClient.categories.push_back(std::move(uncategorized));

			std::vector<const RegisteredCategory*> orderedCategories;
			for (const auto& category : a_categories)
			{
				if (category.client == client->handle)
					orderedCategories.push_back(&category);
			}
			std::ranges::sort(
				orderedCategories,
				[](const auto* a_left, const auto* a_right) {
					return std::tie(
						a_left->sortKey,
						a_left->displayName,
						a_left->id) <
						std::tie(
							a_right->sortKey,
							a_right->displayName,
							a_right->id);
				});
			std::vector<std::string_view> categoryLabels;
			categoryLabels.reserve(orderedCategories.size());
			for (const auto* category : orderedCategories)
			{
				NavigationCategory navigationCategory{
					category->displayName,
					{},
					category->id,
					category->sortKey,
					category->iconName,
					ResolveIconSelection(
						category->iconName,
						category->iconMetadata)
				};
				for (const auto* page : orderedPages)
				{
					if (page->categoryId != category->id)
						continue;
					navigationCategory.pages.push_back({
						page->handle,
						page->client,
						page->id,
						page->displayName,
						category->displayName,
						page->summary,
						page->sortKey,
						category->id,
						page->iconName,
						ResolveIconSelection(
							page->iconName,
							page->iconMetadata,
							category->iconMetadata)
					});
				}
				if (navigationCategory.pages.empty())
					continue;
				if (!category->iconMetadata.empty())
					categoryLabels.push_back(category->iconMetadata);
				navigationClient.categories.push_back(std::move(navigationCategory));
			}
			for (auto& category : navigationClient.categories)
			{
				category.key = NavigationCategoryKey(navigationClient.id, category.id);
				for (auto& page : category.pages)
					page.rowLabel = PageRowLabel(navigationClient, page);
			}
			const std::array primary{ std::string_view{ client->iconMetadata } };
			navigationClient.iconSelection = IconResolver::Resolve({
				.explicitName = navigationClient.iconName,
				.primaryMetadata = client->iconMetadata.empty() ?
					std::span<const std::string_view>{} :
					std::span<const std::string_view>{ primary },
				.secondaryMetadata = categoryLabels
			});
			model.clients.push_back(std::move(navigationClient));
		}
		for (size_t clientIndex = 0; clientIndex < model.clients.size();
			++clientIndex)
		{
			const auto& client = model.clients[clientIndex];
			if (client.origin == DMUI_CLIENT_ORIGIN_NATIVE)
			{
				auto native = std::ranges::find_if(
					model.sections,
					[](const auto& a_section) {
						return a_section.origin == DMUI_CLIENT_ORIGIN_NATIVE;
					});
				if (native == model.sections.end())
				native = model.sections.insert(
					model.sections.begin(),
					{ DMUI_CLIENT_ORIGIN_NATIVE, {}, {} });
				native->clientIndices.push_back(clientIndex);
			}
			else
			{
				auto section = std::ranges::find_if(
					model.sections,
					[&](const auto& a_section) {
						return a_section.origin == client.origin &&
							a_section.bridgeSourceLabel ==
								client.bridgeSourceLabel;
					});
				if (section == model.sections.end())
				model.sections.push_back({
					client.origin,
					client.bridgeSourceLabel,
					{ clientIndex }
				});
				else
					section->clientIndices.push_back(clientIndex);
			}
		}
		std::ranges::stable_sort(
			model.sections,
			[](const auto& a_left, const auto& a_right) {
				if (a_left.origin != a_right.origin)
					return a_left.origin == DMUI_CLIENT_ORIGIN_NATIVE;
				return a_left.bridgeSourceLabel < a_right.bridgeSourceLabel;
			});
		return model;
	}

	std::string NavigationClientSectionLabel(
		DMUI_ClientOrigin a_origin,
		std::string_view a_bridgeSourceLabel)
	{
		if (a_origin == DMUI_CLIENT_ORIGIN_NATIVE)
			return Localization::Text("$DMUI_Nav_Mods", "Mods");
		return a_bridgeSourceLabel.empty() ?
			std::string{ Localization::Text("$DMUI_Nav_Bridged", "Bridged") } :
			std::string{ a_bridgeSourceLabel };
	}

	void NavigationModel::BuildSearchIndex(
		const std::vector<RegisteredAction>& a_actions,
		const std::vector<NavigationField>& a_fields)
	{
		m_searchIndex.clear();
		auto entryCount = clients.size() + a_actions.size() + a_fields.size();
		for (const auto& client : clients)
		{
			for (const auto& category : client.categories)
				entryCount += category.pages.size();
		}
		m_searchIndex.reserve(entryCount);
		for (const auto& client : clients)
		{
			const auto category = ClientCategoryText(client);
			m_searchIndex.push_back(MakeSearchRecord({
				NavigationItemKind::kClient,
				client.handle,
				DMUI_INVALID_PAGE_HANDLE,
				DMUI_INVALID_ACTION_HANDLE,
				client.id,
				client.displayName,
				client.id,
				client.displayName,
				client.iconName,
				category,
				{},
				0,
				client.iconSelection
			}));
			for (const auto& category : client.categories)
			{
				for (const auto& page : category.pages)
				{
					m_searchIndex.push_back(MakeSearchRecord({
						NavigationItemKind::kPage,
						client.handle,
						page.handle,
						DMUI_INVALID_ACTION_HANDLE,
						client.id,
						client.displayName,
						page.id,
						page.displayName,
						page.iconName,
						page.categoryDisplayName,
						page.summary,
						page.sortKey,
						page.iconSelection
					}));
				}
			}
		}

		for (const auto& action : a_actions)
		{
			m_searchIndex.push_back(MakeSearchRecord({
				NavigationItemKind::kAction,
				action.client,
				DMUI_INVALID_PAGE_HANDLE,
				action.handle,
				action.clientId,
				action.clientDisplayName,
				action.id,
				action.displayLabel,
				action.iconName,
				{},
				action.tooltip,
				action.sortKey,
				action.iconSelection
			}));
		}

		for (const auto& field : a_fields)
		{
			auto& record = m_searchIndex.emplace_back(MakeSearchRecord({
				NavigationItemKind::kField,
				field.client,
				field.page,
				DMUI_INVALID_ACTION_HANDLE,
				field.clientId,
				field.clientDisplayName,
				field.id,
				field.label,
				{},
				FieldBreadcrumb(field.path),
				field.help,
				0,
				field.iconSelection
			}));
			// The summary match is the lowest rung, so words fit there unseen.
			if (!field.searchWords.empty())
			{
				record.normalizedSummary.push_back(' ');
				record.normalizedSummary.append(Support::FoldCase(field.searchWords));
			}
		}
	}

	char32_t ResolveNavigationSearchEntryGlyph(
		const NavigationSearchEntry& a_entry) noexcept
	{
		switch (a_entry.kind)
		{
		case NavigationItemKind::kClient:
			return a_entry.iconSelection.GlyphOr(
				PhosphorGlyph::kQuestion);
		case NavigationItemKind::kAction:
			return a_entry.iconSelection.GlyphOr(
				PhosphorGlyph::kTerminalWindow);
		case NavigationItemKind::kField:
			return a_entry.iconSelection.GlyphOr(PhosphorGlyph::kGear);
		case NavigationItemKind::kPage:
			return a_entry.iconSelection.GlyphOr(PhosphorGlyph::kFiles);
		}
		std::unreachable();
	}

	std::vector<NavigationSearchHit> SearchNavigation(
		const NavigationModel& a_model,
		std::string_view a_query)
	{
		std::vector<NavigationSearchHit> hits;
		if (a_query.empty())
			return hits;

		const auto normalizedQuery = Support::FoldCase(a_query);
		for (const auto& record : a_model.SearchIndex())
		{
			if (const auto match = MatchQuality(record, normalizedQuery))
				hits.push_back({ &record, *match });
		}
		std::ranges::sort(hits, [](const auto& a_left, const auto& a_right) {
			if (a_left.match != a_right.match)
				return a_left.match > a_right.match;
			if (a_left.Entry().sortKey != a_right.Entry().sortKey)
				return a_left.Entry().sortKey < a_right.Entry().sortKey;
			return a_left.record->stableId < a_right.record->stableId;
		});
		return hits;
	}

	void RecordRecentPage(
		const NavigationModel& a_model,
		DMUI_PageHandle a_page,
		ClientSelectionState& a_state,
		size_t a_capacity)
	{
		if (a_capacity == 0 || !a_model.FindPage(a_page))
			return;
		std::erase(a_state.recentPages, a_page);
		a_state.recentPages.insert(a_state.recentPages.begin(), a_page);
		if (a_state.recentPages.size() > a_capacity)
			a_state.recentPages.resize(a_capacity);
	}

	DMUI_PageHandle ResolveLandingPage(
		const NavigationClient& a_client) noexcept
	{
		const NavigationPage* landing{};
		for (const auto& category : a_client.categories)
		{
			for (const auto& page : category.pages)
			{
				if (!landing ||
					std::tie(page.sortKey, page.id) <
						std::tie(landing->sortKey, landing->id))
					landing = &page;
			}
		}
		return landing ? landing->handle : DMUI_INVALID_PAGE_HANDLE;
	}

	PagePresentation DecidePagePresentation(
		const NavigationPage* a_page,
		bool a_callbackFailed) noexcept
	{
		if (!a_page)
			return PagePresentation::kEmpty;
		return a_callbackFailed ? PagePresentation::kFailure : PagePresentation::kContent;
	}
}
