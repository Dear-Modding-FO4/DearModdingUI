#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/presentation/IconResolver.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI
{
	struct RegisteredClient;
	struct RegisteredCategory;
	struct RegisteredPage;
	struct RegisteredAction;

	// Between the parts of a path, such as a mod and its page.
	inline constexpr std::string_view kPathSeparator{ " \xE2\x80\xBA " };

	struct NavigationPage
	{
		DMUI_PageHandle handle{ DMUI_INVALID_PAGE_HANDLE };
		DMUI_ClientHandle client{ DMUI_INVALID_CLIENT_HANDLE };
		std::string id;
		std::string displayName;
		std::string categoryDisplayName;
		std::string summary;
		int32_t sortKey{ 0 };
		std::string categoryId;
		std::string iconName;
		IconSelection iconSelection;
		// Derived once at build; rows draw every frame.
		std::string rowLabel;
	};

	struct NavigationCategory
	{
		std::string displayName;
		std::vector<NavigationPage> pages;
		std::string id;
		int32_t sortKey{ 0 };
		std::string iconName;
		IconSelection iconSelection;
		std::string key;

		[[nodiscard]] bool HasHeading() const noexcept
		{
			return !displayName.empty();
		}
	};

	struct NavigationClient
	{
		DMUI_ClientHandle handle{ DMUI_INVALID_CLIENT_HANDLE };
		std::string id;
		std::string displayName;
		uint32_t version{ 0 };
		std::vector<NavigationCategory> categories;
		std::string iconName;
		DMUI_ClientOrigin origin{ DMUI_CLIENT_ORIGIN_NATIVE };
		std::string bridgeSourceLabel;
		IconSelection iconSelection;
	};

	[[nodiscard]] char32_t ResolveNavigationClientIconGlyph(
		const NavigationClient& a_client) noexcept;
	[[nodiscard]] char32_t ResolveNavigationCategoryIconGlyph(
		const NavigationCategory& a_category) noexcept;

	struct NavigationClientSection
	{
		DMUI_ClientOrigin origin{ DMUI_CLIENT_ORIGIN_NATIVE };
		std::string bridgeSourceLabel;
		std::vector<size_t> clientIndices;
	};

	enum class NavigationItemKind : uint32_t
	{
		kPage,
		kAction,
		kClient,
		kField
	};

	enum class NavigationMatchQuality : uint32_t
	{
		kSummary = 1,
		kId,
		kCategory,
		kClientDisplayName,
		kDisplayNameSubstring,
		kDisplayNamePrefix,
		kDisplayNameExact
	};

	struct NavigationSearchEntry
	{
		NavigationItemKind kind{ NavigationItemKind::kPage };
		DMUI_ClientHandle client{ DMUI_INVALID_CLIENT_HANDLE };
		DMUI_PageHandle page{ DMUI_INVALID_PAGE_HANDLE };
		DMUI_ActionHandle action{ DMUI_INVALID_ACTION_HANDLE };
		std::string clientId;
		std::string clientDisplayName;
		std::string id;
		std::string displayName;
		std::string iconName;
		std::string category;
		std::string summary;
		int32_t sortKey{ 0 };
		IconSelection iconSelection;
	};

	// A declared field prepared by the host: text translated, page resolved.
	struct NavigationField
	{
		DMUI_ClientHandle client{ DMUI_INVALID_CLIENT_HANDLE };
		DMUI_PageHandle page{ DMUI_INVALID_PAGE_HANDLE };
		std::string clientId;
		std::string clientDisplayName;
		std::string id;
		std::string label;
		std::string help;
		// Matched, never shown.
		std::string searchWords;
		// Page name, then section titles, outermost first.
		std::vector<std::string> path;
		IconSelection iconSelection;
	};

	struct NavigationSearchRecord
	{
		NavigationSearchEntry entry;
		std::string normalizedClientDisplayName;
		std::string normalizedId;
		std::string normalizedDisplayName;
		std::string normalizedCategory;
		std::string normalizedSummary;
		std::string stableId;
	};

	struct NavigationSearchHit
	{
		const NavigationSearchRecord* record{};
		NavigationMatchQuality match{ NavigationMatchQuality::kSummary };

		[[nodiscard]] const NavigationSearchEntry& Entry() const noexcept
		{
			return record->entry;
		}
	};

	struct NavigationModel
	{
		std::vector<NavigationClient> clients;
		std::vector<NavigationClientSection> sections;
		// Which build of the host's model this is.
		uint64_t build{};

		[[nodiscard]] const NavigationClient* FindClient(DMUI_ClientHandle a_client) const noexcept;
		[[nodiscard]] const NavigationPage* FindPage(DMUI_PageHandle a_page) const noexcept;
		[[nodiscard]] const NavigationClientSection* FindSectionForClient(
			DMUI_ClientHandle a_client) const noexcept;
		[[nodiscard]] DMUI_PageHandle FirstPage() const noexcept;
		void BuildSearchIndex(
			const std::vector<RegisteredAction>& a_actions,
			const std::vector<NavigationField>& a_fields);
		[[nodiscard]] std::span<const NavigationSearchRecord>
			SearchIndex() const noexcept
		{
			return m_searchIndex;
		}

	private:
		std::vector<NavigationSearchRecord> m_searchIndex;
	};

	[[nodiscard]] char32_t ResolveNavigationSearchEntryGlyph(
		const NavigationSearchEntry& a_entry) noexcept;

	inline constexpr size_t kRecentPageCapacity{ 8 };

	enum class HostPageKind : uint32_t
	{
		kHome,
		kHealth,
		kSettings,
		kChangelog
	};

	struct HostNavigationPage
	{
		HostPageKind kind{ HostPageKind::kHome };
		std::string_view id;
		std::string_view iconName;
		// The sidebar tab that is lit while the page is open.
		HostPageKind tab{ kind };
	};

	inline constexpr HostNavigationPage kHostHomePage{
		HostPageKind::kHome,
		"home",
		"house"
	};

	inline constexpr HostNavigationPage kHostHealthPage{
		HostPageKind::kHealth,
		"health",
		"stethoscope"
	};

	inline constexpr HostNavigationPage kHostSettingsPage{
		HostPageKind::kSettings,
		"settings",
		"sliders-horizontal"
	};

	inline constexpr HostNavigationPage kHostChangelogPage{
		HostPageKind::kChangelog,
		"changelog",
		"sparkle",
		HostPageKind::kHome
	};

	inline constexpr std::array kHostTabPages{
		kHostHomePage,
		kHostHealthPage,
		kHostSettingsPage
	};

	inline constexpr std::array kHostNavigationPages{
		kHostHomePage,
		kHostHealthPage,
		kHostSettingsPage,
		kHostChangelogPage
	};

	[[nodiscard]] const char* HostPageName(HostPageKind a_kind) noexcept;
	[[nodiscard]] const char* HostPageSummary(HostPageKind a_kind) noexcept;

	[[nodiscard]] constexpr const HostNavigationPage* FindHostNavigationPage(
		HostPageKind a_kind) noexcept
	{
		for (const auto& page : kHostNavigationPages)
		{
			if (page.kind == a_kind)
				return &page;
		}
		return nullptr;
	}

	struct ClientSelectionState
	{
		DMUI_ClientHandle activeClient{ DMUI_INVALID_CLIENT_HANDLE };
		DMUI_PageHandle activePage{ DMUI_INVALID_PAGE_HANDLE };
		std::vector<DMUI_PageHandle> recentPages;
		std::optional<HostPageKind> activeHostPage{ HostPageKind::kHome };
	};

	inline void SelectHostPage(
		HostPageKind a_page,
		ClientSelectionState& a_state) noexcept
	{
		a_state.activeHostPage = a_page;
		a_state.activeClient = DMUI_INVALID_CLIENT_HANDLE;
		a_state.activePage = DMUI_INVALID_PAGE_HANDLE;
	}

	[[nodiscard]] constexpr size_t ResolvePaletteSelectionIndex(
		size_t a_index,
		size_t a_resultCount,
		bool a_queryChanged) noexcept
	{
		if (a_queryChanged || a_resultCount == 0)
			return 0;
		return a_index < a_resultCount ? a_index : a_resultCount - 1;
	}

	enum class PagePresentation : uint32_t
	{
		kEmpty,
		kContent,
		kFailure
	};

	[[nodiscard]] NavigationModel BuildNavigationModel(
		const std::vector<RegisteredClient>& a_clients,
		const std::vector<RegisteredCategory>& a_categories,
		const std::vector<RegisteredPage>& a_pages);
	[[nodiscard]] std::string NavigationClientSectionLabel(
		DMUI_ClientOrigin a_origin,
		std::string_view a_bridgeSourceLabel);
	[[nodiscard]] std::vector<NavigationSearchHit> SearchNavigation(
		const NavigationModel& a_model,
		std::string_view a_query);
	void RecordRecentPage(
		const NavigationModel& a_model,
		DMUI_PageHandle a_page,
		ClientSelectionState& a_state,
		size_t a_capacity = kRecentPageCapacity);
	[[nodiscard]] DMUI_PageHandle ResolveLandingPage(
		const NavigationClient& a_client) noexcept;
	[[nodiscard]] std::string PageRowLabel(
		const NavigationClient& a_client,
		const NavigationPage& a_page);
	[[nodiscard]] std::string NavigationCategoryKey(
		std::string_view a_clientId,
		std::string_view a_categoryId);
	[[nodiscard]] PagePresentation DecidePagePresentation(
		const NavigationPage* a_page,
		bool a_callbackFailed) noexcept;
}
