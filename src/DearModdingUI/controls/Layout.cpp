#include <DearModdingUI/controls/Layout.h>

#include <DearModdingUI/controls/Cells.h>
#include <DearModdingUI/controls/Section.h>
#include <DearModdingUI/presentation/Units.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <vector>

namespace DearModdingUI::Layout
{
	namespace
	{
		constexpr float kMinimumFillWidthUnits{ 8.0f };
		constexpr float kMinimumFillHeightUnits{ 3.0f };

		enum class Memo : uint32_t
		{
			kCellHeight,
			kLineHeight,
			kFitWidth,
			kFitHeight
		};

		struct Entry
		{
			ImGuiWindow* window{};
			Cells::Memory memory;
			bool vertical{};
			uint32_t count{};
			std::array<DMUI_LayoutCellKind, DMUI_LAYOUT_MAX_CELLS> kinds{};
			// A line: where each declared cell sits once the cells have wrapped.
			std::array<float, DMUI_LAYOUT_MAX_CELLS> offsets{};
			std::array<uint32_t, DMUI_LAYOUT_MAX_CELLS> lines{};
			// Widths on a line, heights in a column.
			std::array<float, DMUI_LAYOUT_MAX_CELLS> sizes{};
			std::array<float, DMUI_LAYOUT_MAX_CELLS> fitWidths{};
			// The open cell's index while one is open, else the next cell's.
			uint32_t index{};
			bool open{};
			ImVec2 origin;
			float width{};
			// The top of the open line, or of the open cell in a column.
			float y{};
			uint32_t line{};
			float lineHeight{};
			// How far below its line's top the open cell started, to center it.
			float centering{};
			float stretch{};
			// The layout opened where a section gets no gap above it.
			bool startsContent{};
			ImRect savedWork;
			ImRect savedContent;
		};

		thread_local std::vector<Entry> s_layouts;

		[[nodiscard]] bool Fits(const Entry& a_entry, uint32_t a_cell) noexcept
		{
			return a_entry.kinds[a_cell] == DMUI_LAYOUT_CELL_FIT;
		}

		// A column's cells are all as wide as the column.
		[[nodiscard]] bool FillsWidth(const Entry& a_entry, uint32_t a_cell) noexcept
		{
			return a_entry.vertical || !Fits(a_entry, a_cell);
		}

		[[nodiscard]] uint32_t OpenIndex(const Entry& a_entry) noexcept
		{
			return a_entry.vertical ? a_entry.index : a_entry.index % a_entry.count;
		}

		[[nodiscard]] Entry* OpenCell() noexcept
		{
			return !s_layouts.empty() && s_layouts.back().open ? &s_layouts.back() : nullptr;
		}

		void ResolveLine(Entry& a_entry, std::span<const DMUI_LayoutCell> a_cells) noexcept
		{
			const auto spacing = ImGui::GetStyle().ItemSpacing.x;
			const auto minimumFill = std::round(UnitsToPixels(kMinimumFillWidthUnits));
			std::array<float, DMUI_LAYOUT_MAX_CELLS> needed{};
			for (uint32_t cell = 0; cell < a_entry.count; ++cell)
			{
				needed[cell] =
					a_cells[cell].kind == DMUI_LAYOUT_CELL_FILL ? minimumFill :
					a_cells[cell].kind == DMUI_LAYOUT_CELL_UNITS ? Cells::Pixels(a_cells[cell]) :
					a_entry.memory.Recall(Memo::kFitWidth, cell);
			}

			for (uint32_t first = 0, line = 0; first < a_entry.count; ++line)
			{
				// A fill cell's minimum only decides where the line wraps.
				auto last = first;
				auto used = needed[first];
				while (last + 1 < a_entry.count && used + spacing + needed[last + 1] <= a_entry.width)
					used += spacing + needed[++last];
				auto fixed = spacing * static_cast<float>(last - first);
				auto weights = 0.0f;
				for (auto cell = first; cell <= last; ++cell)
				{
					if (a_cells[cell].kind == DMUI_LAYOUT_CELL_FILL)
						weights += Cells::Weight(a_cells[cell]);
					else
						fixed += needed[cell];
				}
				const auto spare = (std::max)(a_entry.width - fixed, 0.0f);
				auto x = 0.0f;
				for (auto cell = first; cell <= last; ++cell)
				{
					auto size = needed[cell];
					if (a_cells[cell].kind == DMUI_LAYOUT_CELL_FILL)
						size = std::floor(spare * Cells::Weight(a_cells[cell]) / weights);
					a_entry.offsets[cell] = x;
					a_entry.lines[cell] = line;
					a_entry.sizes[cell] = size;
					x += size + spacing;
				}
				first = last + 1;
			}
		}

		// Only the page, a sized panel, or a column's sized cell gives a height.
		[[nodiscard]] bool IsBounded(const ImGuiWindow& a_window) noexcept
		{
			if (ImGui::GetCurrentContext()->CurrentTable ||
				(a_window.ChildFlags & ImGuiChildFlags_AutoResizeY) != 0 ||
				(a_window.Flags & ImGuiWindowFlags_AlwaysAutoResize) != 0)
				return false;
			// The new layout is the last entry; the one around it is before it.
			if (s_layouts.size() < 2)
				return true;
			const auto& outer = s_layouts[s_layouts.size() - 2];
			return outer.window != &a_window || !outer.open ||
				(outer.vertical && !Fits(outer, outer.index));
		}

		void ResolveColumn(Entry& a_entry, std::span<const DMUI_LayoutCell> a_cells) noexcept
		{
			auto left = IsBounded(*a_entry.window) ?
				ImGui::GetContentRegionAvail().y -
					ImGui::GetStyle().ItemSpacing.y * static_cast<float>(a_entry.count - 1) :
				0.0f;
			auto weights = 0.0f;
			for (uint32_t cell = 0; cell < a_entry.count; ++cell)
			{
				if (a_cells[cell].kind == DMUI_LAYOUT_CELL_FILL)
				{
					weights += Cells::Weight(a_cells[cell]);
					continue;
				}
				a_entry.sizes[cell] = a_cells[cell].kind == DMUI_LAYOUT_CELL_UNITS ?
					Cells::Pixels(a_cells[cell]) :
					a_entry.memory.Recall(Memo::kFitHeight, cell);
				left -= a_entry.sizes[cell];
			}
			const auto minimum = std::round(UnitsToPixels(kMinimumFillHeightUnits));
			for (uint32_t cell = 0; cell < a_entry.count; ++cell)
			{
				if (a_cells[cell].kind == DMUI_LAYOUT_CELL_FILL)
					a_entry.sizes[cell] = (std::max)(
						std::floor(left * Cells::Weight(a_cells[cell]) / weights), minimum);
			}
		}

		// Bounds the window to the cell, so a piece that fills takes only the cell.
		void Bound(Entry& a_entry, const ImRect& a_cell) noexcept
		{
			auto* window = a_entry.window;
			a_entry.savedWork = window->WorkRect;
			a_entry.savedContent = window->ContentRegionRect;
			if (a_entry.vertical)
			{
				window->WorkRect.Max.y = a_cell.Max.y;
				window->ContentRegionRect.Max.y = a_cell.Max.y;
				ImGui::PushClipRect(
					{ window->ClipRect.Min.x, a_cell.Min.y },
					{ window->ClipRect.Max.x, a_cell.Max.y },
					true);
				return;
			}
			window->WorkRect.Min.x = a_cell.Min.x;
			window->WorkRect.Max.x = a_cell.Max.x;
			window->ContentRegionRect.Max.x = a_cell.Max.x;
			// Focus rings reach a little past the item.
			const auto bleed = std::floor(ImGui::GetStyle().ItemSpacing.x * 0.5f);
			ImGui::PushClipRect(
				{ a_cell.Min.x - bleed, window->ClipRect.Min.y },
				{ a_cell.Max.x + bleed, window->ClipRect.Max.y },
				true);
		}

		void Unbound(Entry& a_entry) noexcept
		{
			ImGui::PopClipRect();
			a_entry.window->WorkRect = a_entry.savedWork;
			a_entry.window->ContentRegionRect = a_entry.savedContent;
		}

		void CloseCell(Entry& a_entry) noexcept
		{
			const auto cell = OpenIndex(a_entry);
			ImGui::PopItemWidth();
			ImGui::EndGroup();
			const auto size = ImGui::GetItemRectSize();
			if (!Fits(a_entry, cell))
				Unbound(a_entry);
			if (a_entry.vertical)
			{
				if (Fits(a_entry, cell))
				{
					a_entry.sizes[cell] = size.y;
					a_entry.memory.Remember(Memo::kFitHeight, cell, std::ceil(size.y));
				}
				a_entry.y += a_entry.sizes[cell] + ImGui::GetStyle().ItemSpacing.y;
			}
			else
			{
				if (Fits(a_entry, cell))
					a_entry.fitWidths[cell] = (std::max)(a_entry.fitWidths[cell], std::ceil(size.x));
				// A cell that stretched takes the whole line, so it stops being centered.
				a_entry.memory.Remember(
					Memo::kCellHeight,
					a_entry.index,
					a_entry.stretch > 0.0f ? size.y + a_entry.centering : size.y);
				a_entry.lineHeight = (std::max)(a_entry.lineHeight, size.y - a_entry.stretch);
			}
			++a_entry.index;
			a_entry.open = false;
		}

		void OpenCellAt(Entry& a_entry, const ImVec2& a_position, uint32_t a_cell) noexcept
		{
			ImGui::SetCursorScreenPos(a_position);
			// Cells side by side share the top, so none gets a gap the others lack.
			if (a_entry.startsContent && a_entry.y == a_entry.origin.y)
				MarkSectionContentStart();
			if (!Fits(a_entry, a_cell))
			{
				Bound(a_entry, a_entry.vertical ?
					ImRect{ a_position, { a_position.x + a_entry.width, a_position.y + a_entry.sizes[a_cell] } } :
					ImRect{ a_position, { a_position.x + a_entry.sizes[a_cell], a_position.y } });
			}
			ImGui::BeginGroup();
			ImGui::PushItemWidth(FillsWidth(a_entry, a_cell) ? -FLT_MIN : 0.0f);
			a_entry.stretch = 0.0f;
			a_entry.open = true;
		}
	}

	bool Begin(
		const char* a_id,
		DMUI_LayoutDirection a_direction,
		std::span<const DMUI_LayoutCell> a_cells) noexcept
	{
		auto* window = ImGui::GetCurrentWindow();
		if (window->SkipItems || a_cells.empty() || a_cells.size() > DMUI_LAYOUT_MAX_CELLS)
			return false;
		try
		{
			s_layouts.emplace_back();
		}
		catch (...)
		{
			return false;
		}

		auto& entry = s_layouts.back();
		entry.window = window;
		entry.startsContent = IsSectionContentStart();
		entry.vertical = a_direction == DMUI_LAYOUT_VERTICAL;
		entry.count = static_cast<uint32_t>(a_cells.size());
		for (uint32_t cell = 0; cell < entry.count; ++cell)
			entry.kinds[cell] = a_cells[cell].kind;
		ImGui::PushID(a_id);
		entry.memory = { window->StateStorage, window->GetID("##DearModdingUI.Layout") };
		ImGui::BeginGroup();
		entry.origin = ImGui::GetCursorScreenPos();
		entry.y = entry.origin.y;
		entry.width = (std::max)(ImGui::GetContentRegionAvail().x, 1.0f);
		if (entry.vertical)
			ResolveColumn(entry, a_cells);
		else
			ResolveLine(entry, a_cells);
		return true;
	}

	bool NextCell() noexcept
	{
		if (s_layouts.empty())
			return false;
		auto& entry = s_layouts.back();
		if (entry.open)
			CloseCell(entry);
		if (entry.vertical)
		{
			// A column has exactly the cells it declared.
			if (entry.index >= entry.count)
				return false;
			OpenCellAt(entry, { entry.origin.x, entry.y }, entry.index);
			return true;
		}

		const auto cell = entry.index % entry.count;
		const auto wraps = cell == 0 || entry.lines[cell] != entry.lines[cell - 1];
		if (wraps && entry.index != 0)
		{
			entry.memory.Remember(Memo::kLineHeight, entry.line, entry.lineHeight);
			entry.y += entry.lineHeight + ImGui::GetStyle().ItemSpacing.y;
			entry.lineHeight = 0.0f;
			++entry.line;
		}
		entry.centering = Cells::CenterOffset(
			entry.memory.Recall(Memo::kLineHeight, entry.line),
			entry.memory.Recall(Memo::kCellHeight, entry.index));
		OpenCellAt(
			entry, { entry.origin.x + entry.offsets[cell], entry.y + entry.centering }, cell);
		return true;
	}

	void End() noexcept
	{
		if (s_layouts.empty())
			return;
		auto& entry = s_layouts.back();
		if (entry.open)
			CloseCell(entry);
		auto bottom = entry.y;
		if (entry.vertical)
		{
			if (entry.index != 0)
				bottom -= ImGui::GetStyle().ItemSpacing.y;
		}
		else
		{
			bottom += entry.lineHeight;
			entry.memory.Remember(Memo::kLineHeight, entry.line, entry.lineHeight);
			for (uint32_t cell = 0; cell < (std::min)(entry.count, entry.index); ++cell)
			{
				if (Fits(entry, cell))
					entry.memory.Remember(Memo::kFitWidth, cell, entry.fitWidths[cell]);
			}
		}
		// One item over every cell, so what follows starts below the layout.
		ImGui::SetCursorScreenPos(entry.origin);
		ImGui::Dummy({ entry.width, (std::max)(bottom - entry.origin.y, 0.0f) });
		ImGui::EndGroup();
		ImGui::PopID();
		s_layouts.pop_back();
	}

	float FillWidth() noexcept
	{
		const auto* entry = OpenCell();
		return entry && FillsWidth(*entry, OpenIndex(*entry)) ?
			(std::max)(ImGui::GetContentRegionAvail().x, 1.0f) :
			0.0f;
	}

	float FillHeight() noexcept
	{
		const auto* entry = OpenCell();
		return entry && entry->vertical && !Fits(*entry, entry->index) ?
			(std::max)(ImGui::GetContentRegionAvail().y, 1.0f) :
			0.0f;
	}

	float StretchHeight() noexcept
	{
		const auto* entry = OpenCell();
		if (!entry || entry->vertical)
			return 0.0f;
		const auto bottom = entry->y + entry->memory.Recall(Memo::kLineHeight, entry->line);
		return (std::max)(bottom - ImGui::GetCursorScreenPos().y, 0.0f);
	}

	void NoteStretch(float a_extra) noexcept
	{
		if (auto* entry = OpenCell(); entry && a_extra > 0.0f)
			entry->stretch += a_extra;
	}
}
