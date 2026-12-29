#include "Scopes.h"

#include <DearModdingUI/controls/Layout.h>
#include <DearModdingUI/controls/Section.h>
#include <DearModdingUI/controls/Table.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <Support/CaseFold.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <new>
#include <vector>

namespace DearModdingUI::UI
{
	namespace
	{
		enum class Mode : uint8_t
		{
			kDrawn,
			kHidden,
			// A collapsed section a reveal looks into.
			kProbed
		};

		enum class Fate : uint8_t
		{
			kDraw,
			// Draw it, scroll to it, and highlight it.
			kReveal,
			kHide
		};

		struct OpenedScope
		{
			Scope kind;
			Mode mode;
			CloseScope close;
			uint64_t data;
		};

		thread_local std::vector<OpenedScope> s_scopes;
		// Scopes below the floor belong to an outer page callback.
		thread_local size_t s_floor{};
		thread_local size_t s_hidden{};
		thread_local size_t s_probes{};
		thread_local PageScopes::Page* s_page{};

		// Null for a drawn scope, which nothing counts.
		[[nodiscard]] size_t* Count(Mode a_mode) noexcept
		{
			return a_mode == Mode::kHidden ? &s_hidden :
				a_mode == Mode::kProbed ? &s_probes :
				nullptr;
		}

		[[nodiscard]] DMUI_Result Open(const OpenedScope& a_scope, DMUI_Result a_result) noexcept
		{
			try
			{
				s_scopes.push_back(a_scope);
			}
			catch (const std::bad_alloc&)
			{
				if (a_scope.close)
					a_scope.close(a_scope.data);
				return DMUI_RESULT_RESOURCE_EXHAUSTED;
			}
			if (auto* count = Count(a_scope.mode))
				++*count;
			return a_result;
		}

		void CloseInnermost() noexcept
		{
			const auto scope = s_scopes.back();
			s_scopes.pop_back();
			if (auto* count = Count(scope.mode))
				--*count;
			if (scope.close)
				scope.close(scope.data);
		}

		[[nodiscard]] bool Holds(std::string_view a_text, std::string_view a_folded) noexcept
		{
			return Support::FoldCase(a_text).contains(a_folded);
		}

		[[nodiscard]] bool Matches(
			const PageFilter::Request& a_filter,
			const RowText& a_text,
			bool a_changed) noexcept
		{
			if (a_filter.changedOnly && !a_changed)
				return false;
			return a_filter.search.empty() ||
				Holds(a_text.label, a_filter.search) ||
				Holds(a_text.help, a_filter.search) ||
				Holds(a_text.words, a_filter.search);
		}

		// A popup's contents are the player's own request, so no filter hides them.
		[[nodiscard]] bool InPopup() noexcept
		{
			return std::ranges::any_of(s_scopes, [](const auto& a_scope) {
				return a_scope.kind == Scope::kPopup && a_scope.mode == Mode::kDrawn;
			});
		}

		// Counts the row and says what this page draw does with it.
		[[nodiscard]] Fate Judge(
			const Call& a_call,
			const RowText& a_text,
			const FieldRow::Spec& a_row) noexcept
		{
			if (!s_page)
				return a_call.draw ? Fate::kDraw : Fate::kHide;
			++s_page->rows;
			const auto target = IsRevealing() && s_page->request.filter.reveal == a_row.id;
			if (a_call.draw)
			{
				s_page->revealed = s_page->revealed || target;
				return target ? Fate::kReveal : Fate::kDraw;
			}
			if (!a_call.probe)
				return Fate::kHide;
			if (s_probes == 0)
			{
				if (!Matches(s_page->request.filter, a_text, a_row.changed))
					return Fate::kHide;
				++s_page->matches;
				return Fate::kDraw;
			}
			// Found in a closed section: open it, and the next draw shows the row.
			if (target)
				ExpandOpenSections();
			return Fate::kHide;
		}
	}

	const char* ScopeName(Scope a_kind) noexcept
	{
		switch (a_kind)
		{
		case Scope::kSection:
			return "section";
		case Scope::kPanel:
			return "panel";
		case Scope::kLayout:
			return "layout";
		case Scope::kTable:
			return "table";
		case Scope::kDisabled:
			return "disabled";
		case Scope::kFont:
			return "font";
		case Scope::kID:
			return "id";
		case Scope::kPopup:
			return "popup";
		case Scope::kTooltip:
			return "tooltip";
		case Scope::kField:
			return "field";
		default:
			return "unknown";
		}
	}

	Call Enter(DMUI_ClientHandle a_client) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE)
			return { DMUI_RESULT_INVALID_ARGUMENT };
		if (!RenderExecution::IsActiveClient(a_client, true))
			return { DMUI_RESULT_WRONG_THREAD };
		if (!ImGui::GetCurrentContext())
			return { DMUI_RESULT_HOST_NOT_READY };
		if (s_hidden != 0)
			return { DMUI_RESULT_OK };
		// A filtered page draws only inside its matching rows.
		const auto probe = s_probes != 0 || (IsFiltering() && !FieldRow::IsOpen());
		return { DMUI_RESULT_OK, !probe, probe };
	}

	DMUI_Result OpenScope(Scope a_kind, CloseScope a_close, uint64_t a_data) noexcept
	{
		return Open({ a_kind, Mode::kDrawn, a_close, a_data }, DMUI_RESULT_OK);
	}

	DMUI_Result OpenHiddenScope(
		Scope a_kind,
		DMUI_Result a_result,
		CloseScope a_close,
		uint64_t a_data) noexcept
	{
		return Open({ a_kind, Mode::kHidden, a_close, a_data }, a_result);
	}

	DMUI_Result OpenProbeScope(Scope a_kind, CloseScope a_close) noexcept
	{
		return Open({ a_kind, Mode::kProbed, a_close, 0 }, DMUI_RESULT_OK);
	}

	DMUI_Result CloseInnermostScope(Scope a_kind) noexcept
	{
		if (s_scopes.size() <= s_floor || s_scopes.back().kind != a_kind)
			return DMUI_RESULT_UNBALANCED_SCOPE;
		CloseInnermost();
		return DMUI_RESULT_OK;
	}

	Scope InnermostContainer() noexcept
	{
		for (auto index = s_scopes.size(); index > s_floor; --index)
		{
			const auto kind = s_scopes[index - 1].kind;
			if (kind != Scope::kID && kind != Scope::kFont && kind != Scope::kDisabled)
				return kind;
		}
		return Scope::kNone;
	}

	float FillWidth() noexcept
	{
		switch (InnermostContainer())
		{
		case Scope::kLayout:
			return Layout::FillWidth();
		case Scope::kTable:
			return Table::FillWidth();
		default:
			return 0.0f;
		}
	}

	float FillHeight() noexcept
	{
		return InnermostContainer() == Scope::kLayout ? Layout::FillHeight() : 0.0f;
	}

	std::string_view PageClientId() noexcept
	{
		return s_page ? s_page->request.clientId : std::string_view{};
	}

	bool IsFiltering() noexcept
	{
		return s_page &&
			(!s_page->request.filter.search.empty() || s_page->request.filter.changedOnly) &&
			!InPopup();
	}

	bool IsRevealing() noexcept
	{
		return s_page && !s_page->request.filter.reveal.empty();
	}

	bool BeginRow(const Call& a_call, const RowText& a_text, FieldRow::Spec a_row) noexcept
	{
		const auto fate = Judge(a_call, a_text, a_row);
		if (fate == Fate::kHide)
			return false;
		// On a filtered page a row brings the headers of its sections.
		if (a_call.probe)
			FlushSectionHeaders();
		a_row.reveal = fate == Fate::kReveal;
		a_row.highlight = a_row.reveal || PageFilter::IsHighlighted(a_row.id);
		return FieldRow::Begin(a_row);
	}

	bool NotePlaced(std::string_view a_id) noexcept
	{
		if (!s_page)
			return true;
		try
		{
			return s_page->placed.insert(ImGui::GetID(a_id.data(), a_id.data() + a_id.size())).second;
		}
		catch (...)
		{
			return true;
		}
	}

	PageScopes::PageScopes(const PageRequest& a_request) noexcept :
		m_previousPage(s_page),
		m_floor(s_scopes.size()),
		m_previousFloor(s_floor),
		m_previousHidden(s_hidden),
		m_previousProbes(s_probes)
	{
		m_page.request = a_request;
		s_page = &m_page;
		s_floor = m_floor;
		s_hidden = 0;
		s_probes = 0;
	}

	PageScopes::~PageScopes() noexcept
	{
		(void)CloseLeftOpen();
		s_page = m_previousPage;
		s_floor = m_previousFloor;
		s_hidden = m_previousHidden;
		s_probes = m_previousProbes;
	}

	const char* PageScopes::CloseLeftOpen() noexcept
	{
		const char* innermost{};
		while (s_scopes.size() > m_floor)
		{
			if (!innermost)
				innermost = ScopeName(s_scopes.back().kind);
			CloseInnermost();
		}
		return innermost;
	}
}
