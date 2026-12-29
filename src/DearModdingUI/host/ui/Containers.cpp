#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/Layout.h>
#include <DearModdingUI/controls/Panel.h>
#include <DearModdingUI/controls/Table.h>
#include <DearModdingUI/host/ModalCoordinator.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/presentation/Units.h>
#include <Support/SizedStruct.h>

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

// Layouts, tables, panels, and popups: the scopes that place what is in them.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		constexpr DMUI_TableFlags kKnownTableFlags{
			DMUI_TABLE_SORTABLE | DMUI_TABLE_SORT_CLEARABLE | DMUI_TABLE_NO_HEADER
		};
		constexpr DMUI_TableColumnFlags kKnownColumnFlags{
			DMUI_TABLE_COLUMN_DEFAULT_SORT | DMUI_TABLE_COLUMN_DESCENDING
		};
		constexpr DMUI_PanelFlags kKnownPanelFlags{
			DMUI_PANEL_NO_BACKGROUND | DMUI_PANEL_SCROLLABLE
		};

		[[nodiscard]] bool IsValid(const DMUI_LayoutCell& a_cell) noexcept
		{
			return a_cell.kind <= DMUI_LAYOUT_CELL_UNITS && std::isfinite(a_cell.value) &&
				a_cell.value >= 0.0f;
		}

		[[nodiscard]] bool IsHeight(float a_units) noexcept
		{
			return std::isfinite(a_units) && a_units >= 0.0f;
		}
	}

	DMUI_Result DMUI_CALL BeginLayout(
		DMUI_ClientHandle a_client,
		const DMUI_LayoutDescriptor* a_layout,
		uint32_t* a_visible) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto hasVisible = Clear(a_visible);
		const auto layout = Support::ReadSized(a_layout);
		if (!hasVisible || !layout || layout->direction > DMUI_LAYOUT_VERTICAL ||
			layout->cellCount == 0 || layout->cellCount > DMUI_LAYOUT_MAX_CELLS || !layout->cells)
			return OpenHiddenScope(Scope::kLayout, DMUI_RESULT_INVALID_ARGUMENT);
		const std::span cells{ layout->cells, layout->cellCount };
		if (!std::ranges::all_of(cells, IsValid))
			return OpenHiddenScope(Scope::kLayout, DMUI_RESULT_INVALID_ARGUMENT);
		const auto id = ReadString(layout->id, kMaxIdBytes, false);
		if (!id)
			return OpenHiddenScope(Scope::kLayout, DMUI_RESULT_INVALID_DESCRIPTOR);
		// A probed layout places nothing; the page still reaches the rows in it.
		if (!call.probe && (!call.draw || !Layout::Begin(id->data(), layout->direction, cells)))
			return OpenHiddenScope(Scope::kLayout);
		const auto opened = call.probe ?
			OpenScope(Scope::kLayout) :
			OpenScope(Scope::kLayout, [](uint64_t) noexcept { Layout::End(); });
		*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
		return opened;
	}

	DMUI_Result DMUI_CALL BeginTable(
		DMUI_ClientHandle a_client,
		const DMUI_TableDescriptor* a_table,
		DMUI_TableResult* a_result,
		uint32_t* a_visible) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto hasVisible = Clear(a_visible);
		auto result = Support::MakeSized<DMUI_TableResult>();
		result.sortColumn = DMUI_TABLE_NO_SORT;
		const auto hasResult = Support::WriteSized(a_result, result);
		const auto table = Support::ReadSized(a_table);
		if (!hasVisible || !hasResult || !table || (table->flags & ~kKnownTableFlags) != 0 ||
			table->columnCount == 0 || table->columnCount > DMUI_LAYOUT_MAX_CELLS ||
			!IsHeight(table->heightUnits))
			return OpenHiddenScope(Scope::kTable, DMUI_RESULT_INVALID_ARGUMENT);
		const auto id = ReadString(table->id, kMaxIdBytes, false);
		if (!id)
			return OpenHiddenScope(Scope::kTable, DMUI_RESULT_INVALID_DESCRIPTOR);

		return GuardedBegin(Scope::kTable, [&] {
			const auto columns =
				Support::SizedList<DMUI_TableColumn>::Read(table->columns, table->columnCount);
			if (!columns)
				return OpenHiddenScope(Scope::kTable, DMUI_RESULT_INVALID_ARGUMENT);
			for (const auto& column : columns->View())
			{
				if ((column.flags & ~kKnownColumnFlags) != 0 || !IsValid(column.cell))
					return OpenHiddenScope(Scope::kTable, DMUI_RESULT_INVALID_ARGUMENT);
				if (!column.label || !ReadString(column.label, kMaxLabelBytes, true))
					return OpenHiddenScope(Scope::kTable, DMUI_RESULT_INVALID_DESCRIPTOR);
			}
			if (call.probe)
			{
				result.lastRow = table->rowCount;
				(void)Support::WriteSized(a_result, result);
				*a_visible = 1u;
				return OpenScope(Scope::kTable);
			}
			if (!call.draw)
				return OpenHiddenScope(Scope::kTable);

			std::vector<DMUI_TableColumn> shown{ columns->View().begin(), columns->View().end() };
			for (auto& column : shown)
				column.label = Translated{ column.label }.CStr();
			const auto height = table->heightUnits > 0.0f ?
				UnitsToPixels(table->heightUnits) :
				FillHeight();
			if (!Table::Begin({ id->data(), shown, table->flags, table->rowCount, height }, result))
				return OpenHiddenScope(Scope::kTable);
			(void)Support::WriteSized(a_result, result);
			const auto opened = OpenScope(Scope::kTable, [](uint64_t) noexcept { Table::End(); });
			*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
			return opened;
		});
	}

	DMUI_Result DMUI_CALL NextCell(
		DMUI_ClientHandle a_client,
		const DMUI_CellOptions* a_options) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto options = ReadOptions(a_options);
		if (!options)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto container = InnermostContainer();
		if (container != Scope::kLayout && container != Scope::kTable)
			return DMUI_RESULT_UNBALANCED_SCOPE;
		if (!call.draw)
			return DMUI_RESULT_OK;
		if (container == Scope::kTable)
		{
			Table::NextCell(options->background);
			return DMUI_RESULT_OK;
		}
		return Layout::NextCell() ? DMUI_RESULT_OK : DMUI_RESULT_INVALID_ARGUMENT;
	}

	DMUI_Result DMUI_CALL BeginPanel(
		DMUI_ClientHandle a_client,
		const DMUI_PanelDescriptor* a_panel,
		uint32_t* a_visible) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto hasVisible = Clear(a_visible);
		const auto panel = Support::ReadSized(a_panel);
		if (!hasVisible || !panel || (panel->flags & ~kKnownPanelFlags) != 0 ||
			!IsHeight(panel->heightUnits))
			return OpenHiddenScope(Scope::kPanel, DMUI_RESULT_INVALID_ARGUMENT);
		const auto id = ReadString(panel->id, kMaxIdBytes, false);
		if (!id)
			return OpenHiddenScope(Scope::kPanel, DMUI_RESULT_INVALID_DESCRIPTOR);
		if (call.probe)
		{
			*a_visible = 1u;
			return OpenScope(Scope::kPanel);
		}
		if (!call.draw)
			return OpenHiddenScope(Scope::kPanel);

		const auto inLayout = InnermostContainer() == Scope::kLayout;
		PanelSpec spec;
		spec.id = id->data();
		spec.height = panel->heightUnits > 0.0f ? UnitsToPixels(panel->heightUnits) : FillHeight();
		spec.minimumHeight = inLayout ? Layout::StretchHeight() : 0.0f;
		spec.background = (panel->flags & DMUI_PANEL_NO_BACKGROUND) == 0;
		spec.scrollable = (panel->flags & DMUI_PANEL_SCROLLABLE) != 0;
		// The close runs after the scope leaves the stack, so the layout is innermost.
		const auto close = [](uint64_t a_inLayout) noexcept {
			const auto stretch = EndPanel();
			if (a_inLayout != 0)
				Layout::NoteStretch(stretch);
		};
		if (!BeginPanel(spec))
			return OpenHiddenScope(Scope::kPanel, DMUI_RESULT_OK, close, inLayout ? 1u : 0u);
		const auto opened = OpenScope(Scope::kPanel, close, inLayout ? 1u : 0u);
		*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
		return opened;
	}

	DMUI_Result DMUI_CALL BeginPopup(
		DMUI_ClientHandle a_client,
		const DMUI_PopupDescriptor* a_popup,
		uint32_t* a_open,
		uint32_t* a_visible) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto hasVisible = Clear(a_visible);
		const auto popup = Support::ReadSized(a_popup);
		if (!hasVisible || !a_open || !popup ||
			(popup->placement &&
				(!IsFinite(popup->placement->position) || !IsFinite(popup->placement->pivot))))
			return OpenHiddenScope(Scope::kPopup, DMUI_RESULT_INVALID_ARGUMENT);
		const auto id = ReadString(popup->id, kMaxIdBytes, false);
		if (!id)
			return OpenHiddenScope(Scope::kPopup, DMUI_RESULT_INVALID_DESCRIPTOR);
		const auto page = RenderExecution::ActivePage();
		if (page == DMUI_INVALID_PAGE_HANDLE)
			return OpenHiddenScope(Scope::kPopup);
		// A row the filter shows can open its popup, wherever the page begins it.
		if (!call.draw && !(call.probe && IsFiltering()))
		{
			ModalCoordinator::KeepPopup({ a_client, page }, id->data());
			return OpenHiddenScope(Scope::kPopup);
		}

		return GuardedBegin(Scope::kPopup, [&] {
			ModalCoordinator::PopupPlacement placement;
			if (const auto* at = popup->placement)
				placement = { { at->position.x, at->position.y }, { at->pivot.x, at->pivot.y } };
			auto open = *a_open != 0;
			const auto visible = ModalCoordinator::BeginPopup(
				{ a_client, page }, id->data(), open, popup->placement ? &placement : nullptr);
			*a_open = open ? 1u : 0u;
			if (!visible)
				return OpenHiddenScope(Scope::kPopup);
			if (!FieldRow::Suspend())
			{
				ModalCoordinator::EndPopup();
				return OpenHiddenScope(Scope::kPopup, DMUI_RESULT_RESOURCE_EXHAUSTED);
			}
			const auto opened = OpenScope(Scope::kPopup, [](uint64_t) noexcept {
				ModalCoordinator::EndPopup();
				FieldRow::Resume();
			});
			*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
			return opened;
		});
	}
}
