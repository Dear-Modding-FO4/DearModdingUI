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
			kColumnHeight,
			kRowHeight,
			kRowStride
		};

		struct Entry
		{
			Cells::Memory memory;
			uint32_t count{};
			std::array<DMUI_LayoutCellKind, DMUI_LAYOUT_MAX_CELLS> kinds{};
			std::array<float, DMUI_LAYOUT_MAX_CELLS> heights{};
			std::array<uint32_t, DMUI_LAYOUT_MAX_CELLS> backgrounds{};
			// The open cell's index while one is open, else the next cell's.
			uint32_t index{};
			bool open{};
			bool rowHovered{};
			uint32_t firstRow{};
			uint32_t rowsDrawn{};
			float firstRowY{};
			float rowHeight{};
			// A clipper holds context state, so it must not move with the entry.
			std::unique_ptr<ImGuiListClipper> clipper;
		};

		thread_local std::vector<Entry> s_tables;

		[[nodiscard]] ImRect Inset(ImRect a_rect, float a_amount) noexcept
		{
			a_rect.Expand(-a_amount * Theme::Scale());
			return a_rect;
		}

		// Drawn once the row's height is known, into the channel under its cells.
		void DrawRowBackground(const Entry& a_entry) noexcept
		{
			if (a_entry.rowsDrawn == 0)
				return;
			const auto& look = Theme::kTableDefaults;
			const auto* table = ImGui::GetCurrentTable();
			auto* window = ImGui::GetCurrentWindow();
			const ImRect row{
				table->WorkRect.Min.x,
				table->RowPosY1,
				table->WorkRect.Max.x,
				(std::max)(table->RowPosY2, window->DC.CursorMaxPos.y + table->RowCellPaddingY)
			};
			ImGui::TablePushBackgroundChannel();
			for (uint32_t column = 0; column < a_entry.count; ++column)
			{
				if (a_entry.backgrounds[column] == 0)
					continue;
				auto cell = ImGui::TableGetCellBgRect(table, static_cast<int>(column));
				cell.Max.y = row.Max.y;
				cell = Inset(cell, look.cellInset);
				window->DrawList->AddRectFilled(
					cell.Min,
					cell.Max,
					ImGui::GetColorU32(Theme::UnpackRGBA(a_entry.backgrounds[column])),
					ImGui::GetStyle().FrameRounding);
			}
			const auto index = ImGui::TableGetRowIndex();
			DrawRowHover(
				ImHashData(&index, sizeof(index), table->ID),
				Inset(row, look.highlightInset),
				a_entry.rowHovered,
				false);
			if (a_entry.rowsDrawn > 1)
				window->DrawList->AddLine(
					row.Min,
					{ row.Max.x, row.Min.y },
					ImGui::GetColorU32(ImGuiCol_TableBorderLight));
			ImGui::TablePopBackgroundChannel();
		}

		// Of the open row's cells.
		[[nodiscard]] uint32_t CellKey(const Entry& a_entry, uint32_t a_column) noexcept
		{
			return (a_entry.firstRow + a_entry.rowsDrawn - 1) * a_entry.count + a_column;
		}

		[[nodiscard]] float CellHeight(const Entry& a_entry, uint32_t a_column) noexcept
		{
			const auto height = a_entry.memory.Recall(Memo::kCellHeight, CellKey(a_entry, a_column));
			return height > 0.0f ? height : a_entry.memory.Recall(Memo::kColumnHeight, a_column);
		}

		// Rows match the tallest one, up to a control and its spacing.
		[[nodiscard]] float RowHeight(const Entry& a_entry) noexcept
		{
			auto height = (std::min)(
				a_entry.memory.Recall(Memo::kRowHeight, 0), ImGui::GetFrameHeightWithSpacing());
			for (uint32_t column = 0; column < a_entry.count; ++column)
				height = (std::max)(height, CellHeight(a_entry, column));
			return height;
		}

		void CloseCell(Entry& a_entry) noexcept
		{
			const auto column = a_entry.index % a_entry.count;
			ImGui::EndGroup();
			// Zero is an unmeasured cell, so an empty one counts as a pixel.
			const auto height = (std::max)(ImGui::GetItemRectSize().y, 1.0f);
			// Cells as tall as their column are not kept, so long tables stay small.
			if (height != CellHeight(a_entry, column))
				a_entry.memory.Remember(Memo::kCellHeight, CellKey(a_entry, column), height);
			a_entry.heights[column] = (std::max)(a_entry.heights[column], height);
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

		// Drawn before the table, so it also sits behind the scrollbar.
		void DrawHeaderBar() noexcept
		{
			const auto min = ImGui::GetCursorScreenPos();
			const ImVec2 max{
				min.x + ImGui::GetContentRegionAvail().x, min.y + ImGui::GetFrameHeight() };
			auto* drawList = ImGui::GetWindowDrawList();
			drawList->AddRectFilled(
				min,
				max,
				ImGui::GetColorU32(ImGuiCol_FrameBg),
				ImGui::GetStyle().FrameRounding,
				ImDrawFlags_RoundCornersTop);
			drawList->AddRectFilled(
				{ min.x, max.y - SeparatorThickness() },
				max,
				ImGui::GetColorU32(ImGuiCol_Separator));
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
				// ImGui's square fill and far-edge arrow are drawn below instead.
				for (const auto hidden :
					{ ImGuiCol_Text, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive })
					ImGui::PushStyleColor(hidden, ImVec4{});
				ImGui::TableHeader("##Header");
				ImGui::PopStyleColor(3);
				ImGui::PopID();
				const auto hovered = specs && ImGui::IsItemHovered();
				if (specs)
				{
					auto cell = ImGui::TableGetCellBgRect(table, column);
					cell.Max.y = cell.Min.y + height;
					ImGui::TablePushBackgroundChannel();
					DrawRowHover(
						ImGui::GetItemID(),
						Inset(cell, Theme::kTableDefaults.highlightInset),
						hovered,
						ImGui::IsItemActive());
					ImGui::TablePopBackgroundChannel();
				}
				layout.ContentMaxXHeadersIdeal = (std::max)(
					layout.ContentMaxXHeadersIdeal,
					x + labelSize.x + (specs ? arrowSpace : 0.0f));

				const auto sorted = specs && specs->SpecsCount > 0 &&
					specs->Specs[0].ColumnIndex == column;
				const auto right = layout.WorkMaxX - (sorted ? arrowSpace : 0.0f);
				ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(
					sorted || hovered ? ImGuiCol_Text : ImGuiCol_TextDisabled));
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
			const auto above = ImGui::GetCurrentWindow()->ClipRect.Min.y - a_entry.clipper->StartPosY;
			const auto visible = static_cast<uint32_t>(
				std::clamp(above / stride, 0.0, static_cast<double>(a_rowCount - 1)));
			// A focused row above the visible ones comes first, in a range of its own.
			while (a_entry.clipper->Step())
			{
				a_result.firstRow = static_cast<uint32_t>(a_entry.clipper->DisplayStart);
				a_result.lastRow = static_cast<uint32_t>(a_entry.clipper->DisplayEnd);
				if (a_result.lastRow > visible)
					break;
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
		ImGuiTableFlags flags = ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_PadOuterX;
		if (sortable)
			flags |= ImGuiTableFlags_Sortable;
		if (sortable && (a_table.flags & DMUI_TABLE_SORT_CLEARABLE) != 0)
			flags |= ImGuiTableFlags_SortTristate;
		if (scrolls)
			flags |= ImGuiTableFlags_ScrollY;

		ImGui::PushID(a_table.id);
		// Sizes from another UI scale or look do not carry over.
		const auto lineHeight = ImGui::GetFrameHeightWithSpacing();
		const Cells::Memory memory{
			parent->StateStorage,
			ImHashData(&lineHeight, sizeof(lineHeight), parent->GetID("##DearModdingUI.Table"))
		};
		if (header)
			DrawHeaderBar();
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
			entry.firstRow = a_result.firstRow;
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
			DrawRowBackground(entry);
			++entry.rowsDrawn;
			entry.rowHeight = RowHeight(entry);
			ImGui::TableNextRow(
				ImGuiTableRowFlags_None, entry.rowHeight + ImGui::GetStyle().CellPadding.y * 2.0f);
			entry.backgrounds.fill(0);
			entry.rowHovered = !IsDisabledScope() &&
				ImGui::TableGetHoveredRow() == ImGui::TableGetRowIndex();
		}
		ImGui::TableNextColumn();
		entry.backgrounds[column] = a_background;
		if (column == 0)
		{
			// Skipping rows needs the distance from one row to the next.
			const auto y = ImGui::GetCursorScreenPos().y;
			if (entry.rowsDrawn == 1)
				entry.firstRowY = y;
			else if (entry.rowsDrawn == 2)
				entry.memory.Remember(Memo::kRowStride, 0, y - entry.firstRowY);
		}
		const auto offset = Cells::CenterOffset(entry.rowHeight, CellHeight(entry, column));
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
		DrawRowBackground(entry);
		if (entry.rowsDrawn != 0)
		{
			// Resizing rows moves others out of view, so skipped rows still count.
			auto rowHeight = entry.clipper ? entry.memory.Recall(Memo::kRowHeight, 0) : 0.0f;
			for (uint32_t column = 0; column < entry.count; ++column)
			{
				entry.memory.Remember(Memo::kColumnHeight, column, entry.heights[column]);
				rowHeight = (std::max)(rowHeight, entry.heights[column]);
			}
			entry.memory.Remember(Memo::kRowHeight, 0, rowHeight);
		}
		if (entry.clipper)
			entry.clipper->End();
		ImGui::EndTable();
		ImGui::GetWindowDrawList()->AddRect(
			ImGui::GetItemRectMin(),
			ImGui::GetItemRectMax(),
			ImGui::GetColorU32(ImGuiCol_Border),
			ImGui::GetStyle().FrameRounding);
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
