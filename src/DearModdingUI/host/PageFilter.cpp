#include <DearModdingUI/host/PageFilter.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Layout.h>
#include <DearModdingUI/controls/Toggle.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/CaseFold.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <mutex>
#include <unordered_map>

namespace DearModdingUI::PageFilter
{
	namespace
	{
		constexpr double kHighlightSeconds{ 2.0 };
		// A row that is not on the page is given up on after this many draws.
		constexpr uint32_t kRevealDraws{ 3 };

		struct PageState
		{
			std::string search;
			std::string foldedSearch;
			bool changedOnly{};
			// Stays set: with its sections collapsed a page reaches no row.
			bool hasRows{};
		};

		struct Reveal
		{
			DMUI_PageHandle page{ DMUI_INVALID_PAGE_HANDLE };
			std::string row;
			uint32_t draws{};
			double highlightUntil{};
		};

		std::mutex s_requestLock;
		Reveal s_request;

		std::unordered_map<DMUI_PageHandle, PageState> s_pages;
		Reveal s_reveal;
		Reveal s_highlight;
		DMUI_PageHandle s_drawing{ DMUI_INVALID_PAGE_HANDLE };

#if defined(DMUI_PREVIEW)
		PageState s_previewFilter;
		std::string s_previewReveal;
		DMUI_PageHandle s_previewPage{ DMUI_INVALID_PAGE_HANDLE };

		void SeedPreview(DMUI_PageHandle a_page) noexcept
		{
			if (s_previewPage == a_page)
				return;
			s_previewPage = a_page;
			auto& page = s_pages[a_page];
			page.search = s_previewFilter.search;
			page.changedOnly = s_previewFilter.changedOnly;
			if (!s_previewReveal.empty())
				RequestReveal(a_page, s_previewReveal);
		}
#endif
	}

#if defined(DMUI_PREVIEW)
	void ConfigurePreview(std::string a_search, bool a_changedOnly, std::string a_reveal) noexcept
	{
		s_previewFilter.search = std::move(a_search);
		s_previewFilter.changedOnly = a_changedOnly;
		s_previewReveal = std::move(a_reveal);
	}
#endif

	void RequestReveal(DMUI_PageHandle a_page, std::string_view a_rowId) noexcept
	{
		try
		{
			const std::scoped_lock lock{ s_requestLock };
			s_request.page = a_page;
			s_request.row.assign(a_rowId);
		}
		catch (...)
		{}
	}

	Request BeginDraw(DMUI_PageHandle a_page) noexcept
	{
		try
		{
			{
				const std::scoped_lock lock{ s_requestLock };
				if (s_request.page != DMUI_INVALID_PAGE_HANDLE)
				{
					s_reveal = std::move(s_request);
					s_request = {};
					// The row must show, whatever the page was filtered to.
					auto& revealed = s_pages[s_reveal.page];
					revealed.search.clear();
					revealed.changedOnly = false;
				}
			}
			s_drawing = a_page;
			auto& page = s_pages[a_page];
			page.foldedSearch = Support::FoldCase(page.search);
			Request request{ page.foldedSearch, page.changedOnly };
			if (s_reveal.page == a_page)
			{
				++s_reveal.draws;
				request.reveal = s_reveal.row;
			}
			return request;
		}
		catch (...)
		{
			return {};
		}
	}

	void EndDraw(DMUI_PageHandle a_page, uint32_t a_rows, bool a_revealed) noexcept
	{
		s_drawing = DMUI_INVALID_PAGE_HANDLE;
		if (const auto page = s_pages.find(a_page); page != s_pages.end())
			page->second.hasRows = page->second.hasRows || a_rows != 0;
		if (s_reveal.page != a_page)
			return;
		if (a_revealed)
		{
			s_highlight = std::move(s_reveal);
			s_highlight.highlightUntil = ImGui::GetTime() + kHighlightSeconds;
			s_reveal = {};
		}
		else if (s_reveal.draws >= kRevealDraws)
			s_reveal = {};
	}

	bool IsHighlighted(std::string_view a_rowId) noexcept
	{
		return s_highlight.page == s_drawing && s_highlight.page != DMUI_INVALID_PAGE_HANDLE &&
			ImGui::GetTime() < s_highlight.highlightUntil && s_highlight.row == a_rowId;
	}

	void DrawBar(DMUI_PageHandle a_page, bool a_declaresRows) noexcept
	{
#if defined(DMUI_PREVIEW)
		SeedPreview(a_page);
#endif
		// The player went to another page before the row was reached.
		if (s_reveal.page != a_page && s_reveal.draws != 0)
			s_reveal = {};
		PageState* state{};
		try
		{
			state = &s_pages[a_page];
		}
		catch (...)
		{
			return;
		}
		auto& page = *state;
		page.hasRows = page.hasRows || a_declaresRows;
		// The bar stays while a filter is set, even when nothing matches.
		if (!page.hasRows && page.search.empty() && !page.changedOnly)
			return;

		constexpr std::array cells{
			DMUI_LayoutCell{ DMUI_LAYOUT_CELL_FILL, 1.0f },
			DMUI_LayoutCell{ DMUI_LAYOUT_CELL_FIT, 0.0f }
		};
		if (!Layout::Begin("##DearModdingUI.PageFilter", DMUI_LAYOUT_HORIZONTAL, cells))
			return;
		(void)Layout::NextCell();
		(void)DrawSearchInput(
			"##Search",
			Localization::Text("$DMUI_Page_SearchHint", "Search this page..."),
			page.search);
		(void)Layout::NextCell();
		auto toggle = Support::MakeSized<DMUI_ToggleDescriptor>();
		toggle.id = "ChangedOnly";
		toggle.label = Localization::Text("$DMUI_Page_ChangedOnly", "Changed only");
		toggle.value = page.changedOnly ? 1u : 0u;
		page.changedOnly = DrawToggle(toggle).value != 0;
		Layout::End();
		ImGui::Spacing();
	}

	void DrawNoMatches(DMUI_PageHandle a_page) noexcept
	{
		const auto page = s_pages.find(a_page);
		if (page == s_pages.end())
			return;
		ImGui::Dummy({ 0.0f, ImGui::GetTextLineHeight() * 2.0f });
		DrawNoResults(Localization::Text("$DMUI_Page_NoMatches", "No matching settings"));

		const auto* label = Localization::Text("$DMUI_Page_ShowAll", "Show all settings");
		const auto width =
			ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
		const auto indent = (ImGui::GetContentRegionAvail().x - width) * 0.5f;
		ImGui::SetCursorPosX(
			ImGui::GetCursorPosX() + IM_TRUNC((std::max)(indent, 0.0f)));
		ImGui::PushStyleColor(ImGuiCol_Text, Theme::colors::Accent());
		const auto showAll = DrawButton({
			.id = "##DearModdingUI.ShowAll",
			.label = label,
			.style = DMUI_BUTTON_STYLE_SUBTLE
		});
		ImGui::PopStyleColor();
		if (!showAll)
			return;
		page->second.search.clear();
		page->second.changedOnly = false;
	}
}
