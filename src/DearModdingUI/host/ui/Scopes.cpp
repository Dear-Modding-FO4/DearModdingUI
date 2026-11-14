#include "Scopes.h"

#include <DearModdingUI/controls/Layout.h>
#include <DearModdingUI/controls/Table.h>
#include <DearModdingUI/host/RenderExecution.h>

#include <imgui/imgui.h>

#include <new>
#include <vector>

namespace DearModdingUI::UI
{
	namespace
	{
		struct OpenedScope
		{
			Scope kind;
			bool hidden;
			CloseScope close;
			uint64_t data;
		};

		thread_local std::vector<OpenedScope> s_scopes;
		// Scopes below the floor belong to an outer page callback.
		thread_local size_t s_floor{};
		thread_local size_t s_hidden{};
		thread_local std::string_view s_clientId;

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
			if (a_scope.hidden)
				++s_hidden;
			return a_result;
		}

		void CloseInnermost() noexcept
		{
			const auto scope = s_scopes.back();
			s_scopes.pop_back();
			if (scope.hidden)
				--s_hidden;
			if (scope.close)
				scope.close(scope.data);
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
		return { DMUI_RESULT_OK, s_hidden == 0 };
	}

	DMUI_Result OpenScope(Scope a_kind, CloseScope a_close, uint64_t a_data) noexcept
	{
		return Open({ a_kind, false, a_close, a_data }, DMUI_RESULT_OK);
	}

	DMUI_Result OpenHiddenScope(
		Scope a_kind,
		DMUI_Result a_result,
		CloseScope a_close,
		uint64_t a_data) noexcept
	{
		return Open({ a_kind, true, a_close, a_data }, a_result);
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
		return s_clientId;
	}

	PageScopes::PageScopes(std::string_view a_clientId) noexcept :
		m_floor(s_scopes.size()),
		m_previousFloor(s_floor),
		m_previousHidden(s_hidden),
		m_previousClientId(s_clientId)
	{
		s_floor = m_floor;
		s_hidden = 0;
		s_clientId = a_clientId;
	}

	PageScopes::~PageScopes() noexcept
	{
		(void)CloseLeftOpen();
		s_floor = m_previousFloor;
		s_hidden = m_previousHidden;
		s_clientId = m_previousClientId;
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
