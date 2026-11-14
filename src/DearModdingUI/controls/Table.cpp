#include <DearModdingUI/controls/Table.h>

#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/presentation/Units.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <memory>
#include <vector>

namespace DearModdingUI::Table
{
	namespace
	{
		// Rows reported before a row's height has been measured.
		constexpr uint32_t kUnmeasuredRows{ 64 };

		// Sizes are known only after drawing, so a table uses last frame's.
		enum class Memo : uint32_t
		{
			kCellHeight,
			kRowHeight,
			kRowStride
		};

		struct Entry
		{
			ImGuiStorage* storage{};
			ImGuiID id{};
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

		[[nodiscard]] ImGuiID Key(const Entry& a_entry, Memo a_memo, uint32_t a_index) noexcept
		{
			const std::array<uint32_t, 2> key{ static_cast<uint32_t>(a_memo), a_index };
			return ImHashData(key.data(), sizeof(key), a_entry.id);
		}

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
				size = a_column.cell.value > 0.0f ? a_column.cell.value : 1.0f;
			}
			else
			{
				flags |= ImGuiTableColumnFlags_WidthFixed;
				if (a_column.cell.kind == DMUI_LAYOUT_CELL_UNITS)
					size = std::round(UnitsToPixels(a_column.cell.value));
			}
			if ((a_column.flags & DMUI_TABLE_COLUMN_DEFAULT_SORT) != 0)
				flags |= ImGuiTableColumnFlags_DefaultSort;
			if ((a_column.flags & DMUI_TABLE_COLUMN_DESCENDING) != 0)
				flags |= ImGuiTableColumnFlags_PreferSortDescending;
			ImGui::TableSetupColumn(a_column.label ? a_column.label : "", flags, size);
		}

		void ReportSort(DMUI_TableResult& a_result) noexcept
		{
			auto* specs = ImGui::TableGetSortSpecs();
			if (!specs || specs->SpecsCount <= 0)
				return;
			a_result.sortColumn = static_cast<uint32_t>(specs->Specs[0].ColumnIndex);
			a_result.sortDescending =
				specs->Specs[0].SortDirection == ImGuiSortDirection_Descending ? 1u : 0u;
			a_result.sortChanged = specs->SpecsDirty ? 1u : 0u;
			specs->SpecsDirty = false;
		}

		void ReportRows(Entry& a_entry, uint32_t a_rowCount, DMUI_TableResult& a_result)
		{
			const auto stride = a_entry.storage->GetFloat(Key(a_entry, Memo::kRowStride, 0));
			// Until a row has been measured, a first batch stands in.
			if (stride <= 0.0f)
			{
				a_result.lastRow = (std::min)(a_rowCount, kUnmeasuredRows);
				return;
			}
			a_entry.clipper = std::make_unique<ImGuiListClipper>();
			a_entry.clipper->Begin(static_cast<int>(a_rowCount), stride);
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
		ImGuiTableFlags flags = ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_RowBg;
		if (sortable)
			flags |= ImGuiTableFlags_Sortable;
		if (sortable && (a_table.flags & DMUI_TABLE_SORT_CLEARABLE) != 0)
			flags |= ImGuiTableFlags_SortTristate;
		if (scrolls)
			flags |= ImGuiTableFlags_ScrollY;

		ImGui::PushID(a_table.id);
		const auto id = parent->GetID("##DearModdingUI.Table");
		auto* storage = &parent->StateStorage;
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
		entry.storage = storage;
		entry.id = id;
		entry.count = static_cast<uint32_t>(a_table.columns.size());
		if (scrolls && header)
			ImGui::TableSetupScrollFreeze(0, 1);
		for (uint32_t column = 0; column < entry.count; ++column)
		{
			entry.kinds[column] = a_table.columns[column].cell.kind;
			SetUpColumn(a_table.columns[column]);
		}
		if (header)
			ImGui::TableHeadersRow();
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
			ImGui::TableNextRow();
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
				entry.storage->SetFloat(Key(entry, Memo::kRowStride, 0), y - entry.firstRowY);
			++entry.rowsDrawn;
		}
		// Rows are alike, so one height per column centers every row.
		const auto offset = (std::max)(
			std::floor((entry.storage->GetFloat(Key(entry, Memo::kRowHeight, 0)) -
				entry.storage->GetFloat(Key(entry, Memo::kCellHeight, column))) * 0.5f),
			0.0f);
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
				entry.storage->SetFloat(Key(entry, Memo::kCellHeight, column), entry.heights[column]);
				rowHeight = (std::max)(rowHeight, entry.heights[column]);
			}
			entry.storage->SetFloat(Key(entry, Memo::kRowHeight, 0), rowHeight);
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
