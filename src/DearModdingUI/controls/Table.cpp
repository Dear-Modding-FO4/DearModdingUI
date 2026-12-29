#include <DearModdingUI/controls/Table.h>

#include <DearModdingUI/controls/Cells.h>
#include <DearModdingUI/controls/ChromeGeometry.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/presentation/IconGlyphs.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <climits>
#include <cmath>
#include <memory>
#include <vector>

namespace DearModdingUI::Table
{
	namespace
	{
		// Rows reported before a row's height has been measured.
		constexpr uint32_t kUnmeasuredRows{ 64 };
		constexpr float kSortArrowScale{ 0.7f };

		enum class Memo : uint32_t
		{
			kCellHeight,
			kRowHeight,
			kRowStride
		};

		struct Entry
		{
			Cells::Memory memory;
			uint32_t count{};
			std::array<DMUI_LayoutCellKind, DMUI_LAYOUT_MAX_CELLS> kinds{};
			std::array<float, DMUI_LAYOUT_MAX_CELLS> heights{};
			// The open cell's index while one is open, else the next cell's.
			uint32_t index{};
			bool open{};
			uint32_t rowsDrawn{};
			float firstRowY{};
			// A clipper holds context state, so it must not move with the entry.
			std::unique_ptr<ImGuiListClipper> clipper;
		};

		thread_local std::vector<Entry> s_tables;

		void CloseCell(Entry& a_entry) noexcept
		{
			const auto column = a_entry.index % a_entry.count;
			ImGui::EndGroup();
			a_entry.heights[column] =
				(std::max)(a_entry.heights[column], ImGui::GetItemRectSize().y);
			++a_entry.index;
			a_entry.open = false;
		}

		void SetUpColumn(const DMUI_TableColumn& a_column) noexcept
		{
			ImGuiTableColumnFlags flags = ImGuiTableColumnFlags_NoResize;
			auto size = 0.0f;
			if (a_column.cell.kind == DMUI_LAYOUT_CELL_FILL)
			{
				flags |= ImGuiTableColumnFlags_WidthStretch;
				size = Cells::Weight(a_column.cell);
			}
			else
			{
				flags |= ImGuiTableColumnFlags_WidthFixed;
				if (a_column.cell.kind == DMUI_LAYOUT_CELL_UNITS)
					size = Cells::Pixels(a_column.cell);
			}
			if ((a_column.flags & DMUI_TABLE_COLUMN_DEFAULT_SORT) != 0)
				flags |= ImGuiTableColumnFlags_DefaultSort;
			if ((a_column.flags & DMUI_TABLE_COLUMN_DESCENDING) != 0)
				flags |= ImGuiTableColumnFlags_PreferSortDescending;
			ImGui::TableSetupColumn(a_column.label ? a_column.label : "", flags, size);
		}

		void DrawHeader(uint32_t a_count) noexcept
		{
			const auto height = ImGui::GetFrameHeight();
			const auto textHeight = ImGui::GetTextLineHeight();
			ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ImVec4{});
			ImGui::TableNextRow(ImGuiTableRowFlags_Headers, height);
			auto* table = ImGui::GetCurrentTable();
			const auto* specs = ImGui::TableGetSortSpecs();
			const auto arrowSize = textHeight * kSortArrowScale;
			const auto arrowSpace = arrowSize + ImGui::GetStyle().ItemInnerSpacing.x;
			const auto textY = RowContentY(table->RowPosY1, height, textHeight);
			auto* drawList = ImGui::GetWindowDrawList();
			for (int column = 0; column < static_cast<int>(a_count); ++column)
			{
				if (!ImGui::TableSetColumnIndex(column))
					continue;
				const auto x = ImGui::GetCursorScreenPos().x;
				const auto* label = ImGui::TableGetColumnName(column);
				const auto* labelEnd = ImGui::FindRenderedTextEnd(label);
				const auto labelSize = ImGui::CalcTextSize(label, labelEnd);
				auto& layout = table->Columns[column];
				ImGui::PushID(column);
				// ImGui's own arrow sits at the far edge, so it draws hidden.
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{});
				ImGui::TableHeader("##Header");
				ImGui::PopStyleColor();
				ImGui::PopID();
				layout.ContentMaxXHeadersIdeal = (std::max)(
					layout.ContentMaxXHeadersIdeal,
					x + labelSize.x + (specs ? arrowSpace : 0.0f));

				const auto sorted = specs && specs->SpecsCount > 0 &&
					specs->Specs[0].ColumnIndex == column;
				const auto right = layout.WorkMaxX - (sorted ? arrowSpace : 0.0f);
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(
					sorted ? ImGuiCol_Text : ImGuiCol_TextDisabled));
				ImGui::RenderTextEllipsis(
					drawList,
					{ x, textY },
					{ right, textY + textHeight },
					right,
					label,
					labelEnd,
					&labelSize);
				ImGui::PopStyleColor();
				if (x + labelSize.x > right)
					Tooltip::Item({ label, labelEnd });
				if (!sorted)
					continue;
				const auto arrowX =
					(std::min)(x + labelSize.x, right) + arrowSpace - arrowSize;
				DrawCenteredIcon(
					drawList,
					specs->Specs[0].SortDirection == ImGuiSortDirection_Descending ?
						PhosphorGlyph::kCaretDown :
						PhosphorGlyph::kCaretUp,
					{ { arrowX, textY }, { arrowX + arrowSize, textY + textHeight } },
					arrowSize,
					IconColor(ImGui::GetColorU32(ImGuiCol_Text)));
			}
			ImGui::PopStyleColor();

			const auto bottom = table->RowPosY1 + height;
			ImGui::PushClipRect(table->BgClipRect.Min, table->BgClipRect.Max, false);
			drawList->AddRectFilled(
				{ table->WorkRect.Min.x, bottom - SeparatorThickness() },
				{ table->WorkRect.Max.x, bottom },
				ImGui::GetColorU32(ImGuiCol_Separator));
			ImGui::PopClipRect();
		}

		void ReportSort(DMUI_TableResult& a_result) noexcept
		{
			auto* specs = ImGui::TableGetSortSpecs();
			if (!specs)
				return;
			// Clearing the sort is a change too, and leaves no column to name.
			a_result.sortChanged = specs->SpecsDirty ? 1u : 0u;
			specs->SpecsDirty = false;
			if (specs->SpecsCount <= 0)
				return;
			a_result.sortColumn = static_cast<uint32_t>(specs->Specs[0].ColumnIndex);
			a_result.sortDescending =
				specs->Specs[0].SortDirection == ImGuiSortDirection_Descending ? 1u : 0u;
		}

		void ReportRows(Entry& a_entry, uint32_t a_rowCount, DMUI_TableResult& a_result)
		{
			const auto stride = a_entry.memory.Recall(Memo::kRowStride, 0);
			// Until a row has been measured, a first batch stands in.
			if (stride <= 0.0f)
			{
				a_result.lastRow = (std::min)(a_rowCount, kUnmeasuredRows);
				return;
			}
			a_entry.clipper = std::make_unique<ImGuiListClipper>();
			// The clipper counts in int; more rows than that cannot be told apart.
			a_entry.clipper->Begin(
				static_cast<int>((std::min)(a_rowCount, static_cast<uint32_t>(INT_MAX))), stride);
			if (a_entry.clipper->Step())
			{
				a_result.firstRow = static_cast<uint32_t>(a_entry.clipper->DisplayStart);
				a_result.lastRow = static_cast<uint32_t>(a_entry.clipper->DisplayEnd);
			}
		}
	}

	bool Begin(const Spec& a_table, DMUI_TableResult& a_result) noexcept
	{
		a_result = Support::MakeSized<DMUI_TableResult>();
		a_result.sortColumn = DMUI_TABLE_NO_SORT;
		auto* parent = ImGui::GetCurrentWindow();
		if (parent->SkipItems || a_table.columns.empty() ||
			a_table.columns.size() > DMUI_LAYOUT_MAX_CELLS)
			return false;
		try
		{
			s_tables.emplace_back();
		}
		catch (...)
		{
			return false;
		}

		const auto sortable = (a_table.flags & DMUI_TABLE_SORTABLE) != 0;
		const auto header = (a_table.flags & DMUI_TABLE_NO_HEADER) == 0;
		const auto scrolls = a_table.height > 0.0f;
		ImGuiTableFlags flags = ImGuiTableFlags_NoSavedSettings |
			ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX;
		if (sortable)
			flags |= ImGuiTableFlags_Sortable;
		if (sortable && (a_table.flags & DMUI_TABLE_SORT_CLEARABLE) != 0)
			flags |= ImGuiTableFlags_SortTristate;
		if (scrolls)
			flags |= ImGuiTableFlags_ScrollY;

		ImGui::PushID(a_table.id);
		const Cells::Memory memory{ parent->StateStorage, parent->GetID("##DearModdingUI.Table") };
		if (!ImGui::BeginTable(
				"##Table",
				static_cast<int>(a_table.columns.size()),
				flags,
				{ 0.0f, scrolls ? std::round(a_table.height) : 0.0f }))
		{
			ImGui::PopID();
			s_tables.pop_back();
			return false;
		}

		auto& entry = s_tables.back();
		entry.memory = memory;
		entry.count = static_cast<uint32_t>(a_table.columns.size());
		if (scrolls && header)
			ImGui::TableSetupScrollFreeze(0, 1);
		for (uint32_t column = 0; column < entry.count; ++column)
		{
			entry.kinds[column] = a_table.columns[column].cell.kind;
			SetUpColumn(a_table.columns[column]);
		}
		if (header)
			DrawHeader(entry.count);
		if (sortable)
			ReportSort(a_result);
		if (a_table.rowCount != 0)
		{
			try
			{
				ReportRows(entry, a_table.rowCount, a_result);
			}
			catch (...)
			{
				a_result.lastRow = 0;
			}
		}
		return true;
	}

	void NextCell(uint32_t a_background) noexcept
	{
		if (s_tables.empty())
			return;
		auto& entry = s_tables.back();
		if (entry.open)
			CloseCell(entry);
		const auto column = entry.index % entry.count;
		if (column == 0)
		{
			ImGui::TableNextRow();
			if (!IsDisabledScope() &&
				ImGui::TableGetHoveredRow() == ImGui::TableGetRowIndex())
				ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, RowHoverColor());
		}
		ImGui::TableNextColumn();
		if (a_background != 0)
			ImGui::TableSetBgColor(
				ImGuiTableBgTarget_CellBg,
				ImGui::GetColorU32(Theme::UnpackRGBA(a_background)));
		if (column == 0)
		{
			// Skipping rows needs the distance from one row to the next.
			const auto y = ImGui::GetCursorScreenPos().y;
			if (entry.rowsDrawn == 0)
				entry.firstRowY = y;
			else if (entry.rowsDrawn == 1)
				entry.memory.Remember(Memo::kRowStride, 0, y - entry.firstRowY);
			++entry.rowsDrawn;
		}
		// Rows are alike, so one height per column centers every row.
		const auto offset = Cells::CenterOffset(
			entry.memory.Recall(Memo::kRowHeight, 0), entry.memory.Recall(Memo::kCellHeight, column));
		if (offset > 0.0f)
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + offset);
		if (entry.kinds[column] != DMUI_LAYOUT_CELL_FIT)
			ImGui::GetCurrentWindow()->DC.ItemWidth = -FLT_MIN;
		ImGui::BeginGroup();
		entry.open = true;
	}

	void End() noexcept
	{
		if (s_tables.empty())
			return;
		auto& entry = s_tables.back();
		if (entry.open)
			CloseCell(entry);
		if (entry.rowsDrawn != 0)
		{
			auto rowHeight = 0.0f;
			for (uint32_t column = 0; column < entry.count; ++column)
			{
				entry.memory.Remember(Memo::kCellHeight, column, entry.heights[column]);
				rowHeight = (std::max)(rowHeight, entry.heights[column]);
			}
			entry.memory.Remember(Memo::kRowHeight, 0, rowHeight);
		}
		if (entry.clipper)
			entry.clipper->End();
		ImGui::EndTable();
		ImGui::PopID();
		s_tables.pop_back();
	}

	float FillWidth() noexcept
	{
		if (s_tables.empty())
			return 0.0f;
		const auto& entry = s_tables.back();
		return entry.open && entry.kinds[entry.index % entry.count] != DMUI_LAYOUT_CELL_FIT ?
			(std::max)(ImGui::GetContentRegionAvail().x, 1.0f) :
			0.0f;
	}
}
