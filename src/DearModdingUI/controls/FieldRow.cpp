#include <DearModdingUI/controls/FieldRow.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/FieldFeedback.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace DearModdingUI::FieldRow
{
	namespace
	{
		constexpr Support::Phrase kResetText{ "$DMUI_Controls_Reset", "Reset" };

		struct RowState
		{
			bool open{};
			ImGuiWindow* window{};
			ImGuiID tableId{};
			// Position in the run of rows this one joined.
			uint32_t index{};
			float labelHeight{};
			float buttonExtent{};
			float resetWidth{};
			float fullSpanMaxX{};
			float savedWorkRectMaxX{};
			ImRect labelRect;
			DMUI_Severity feedbackSeverity{ DMUI_SEVERITY_INFO };
			Layout layout{ Layout::kLabelValue };
			bool changed{};
			bool highlight{};
			bool chosen{};
			ImGuiID heightKey{};
			bool fullSpanClipPushed{};
			// Room kept beside an unlabeled compact row's control.
			bool resetReserved{};
			float savedContentMaxX{};
			// A compact row's Reset is drawn with its label, before the control.
			bool resetPressed{};
		};

		struct SuspendedRow
		{
			RowState state;
			std::string label;
			std::string help;
			std::string feedback;
		};

		// Where the last row ended, so the next one can sit flush under it.
		struct Run
		{
			const ImGuiWindow* window{};
			int frame{ -1 };
			float maxY{};
			uint32_t count{};
		};

		thread_local RowState s_row;
		thread_local Run s_run;
		// Kept apart from the state so a row reuses their storage.
		thread_local std::string s_label;
		thread_local std::string s_help;
		thread_local std::string s_feedback;
		thread_local std::vector<SuspendedRow> s_suspended;
		thread_local std::string s_chosenHelp;

		[[nodiscard]] bool IsMenuRow() noexcept
		{
			return Theme::ActiveLook().shape.layout == Theme::MenuLayout::kBoxes &&
				s_row.layout == Layout::kLabelValue;
		}

		// The row's height is last frame's, since its fill is drawn before it.
		[[nodiscard]] bool IsUnderPointerOrFocus(const ImVec2& a_origin) noexcept
		{
			const auto& g = *ImGui::GetCurrentContext();
			const auto height = ImGui::GetStateStorage()->GetFloat(s_row.heightKey);
			const ImRect row{ a_origin,
				{ a_origin.x + ImGui::GetContentRegionAvail().x, a_origin.y + height } };
			if (g.NavCursorVisible && g.NavHighlightItemUnderNav)
			{
				const auto center = ControllerNavigation::FocusedItemCenter();
				return center && g.NavWindow == g.CurrentWindow && row.Contains(*center);
			}
			// A drag keeps its row, wherever the pointer goes.
			if (g.ActiveId)
				return g.ActiveIdWindow == g.CurrentWindow &&
					row.Contains(g.IO.MouseClickedPos[ImGuiMouseButton_Left]);
			return ImGui::IsWindowHovered() && row.Contains(g.IO.MousePos);
		}

		void Close() noexcept
		{
			if (s_row.chosen)
				Theme::PopInverted();
			s_row = {};
			s_feedback.clear();
		}

		// A label over help starts on the text line of the control beside it.
		[[nodiscard]] float LabelInset() noexcept
		{
			return s_help.empty() ? 0.0f : ImGui::GetStyle().FramePadding.y;
		}

		[[nodiscard]] float LabelBlockHeight(float a_wrapWidth) noexcept
		{
			// An empty label is still a line tall in ImGui; reserve nothing for it.
			if (s_label.empty() && s_help.empty())
				return 0.0f;
			float labelHeight{};
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubheading };
				labelHeight =
					ImGui::CalcTextSize(s_label.c_str(), nullptr, false, a_wrapWidth).y;
			}
			if (s_help.empty())
				return labelHeight;
			const auto& style = ImGui::GetStyle();

			float helpHeight{};
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				helpHeight =
					ImGui::CalcTextSize(s_help.c_str(), nullptr, false, a_wrapWidth).y;
			}
			return LabelInset() + labelHeight + style.ItemSpacing.y + helpHeight;
		}

		[[nodiscard]] ImRect TableRowContentRect(
			const ImGuiTable* a_table,
			int a_column) noexcept
		{
			const auto origin = ImGui::GetCursorScreenPos();
			const auto width = (std::max)(ImGui::GetContentRegionAvail().x, 0.0f);
			const auto cell = ImGui::TableGetCellBgRect(a_table, a_column);
			// Table rows follow ItemSize, so the cell padding comes off here.
			const auto padding = (std::max)(a_table->RowCellPaddingY, 0.0f);
			const auto minY = (std::min)(cell.Min.y + padding, cell.Max.y);
			return {
				{ origin.x, minY },
				{ origin.x + width, (std::max)(cell.Max.y - padding, minY) }
			};
		}

		void DrawLabel(
			const ImRect& a_contentRect,
			const FieldFeedback::LayoutPlan& a_feedback) noexcept
		{
			const auto totalHeight = s_row.labelHeight +
				FieldFeedback::RequiredExtent(a_feedback, FieldFeedback::Region::kLabel);
			PlaceRowContent({
				a_contentRect.Min.x,
				RowContentY(a_contentRect.Min.y, a_contentRect.GetHeight(), totalHeight) +
					LabelInset()
			});
			// Wrap positions are window-local, unlike the content rectangle.
			ImGui::PushTextWrapPos(
				ImGui::GetCursorPosX() +
				(std::max)(a_contentRect.GetWidth(), ImGui::GetFontSize()));
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubheading };
				ImGui::TextUnformatted(s_label.c_str());
			}
			if (!s_help.empty())
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				ImGui::TextDisabled("%s", s_help.c_str());
			}
			ImGui::PopTextWrapPos();
			FieldFeedback::Draw(a_feedback, FieldFeedback::Region::kLabel);
		}

		// Unlabeled full-span rows give the caller the whole row layout.
		[[nodiscard]] bool HostLabelsRow() noexcept
		{
			return s_row.layout != Layout::kFullSpan || s_row.labelHeight > 0.0f;
		}

		void RestoreFullSpanContent() noexcept
		{
			if (!s_row.fullSpanClipPushed)
				return;
			ImGui::PopClipRect();
			s_row.window->WorkRect.Max.x = s_row.savedWorkRectMaxX;
			s_row.fullSpanClipPushed = false;
		}
	}

	namespace
	{
		[[nodiscard]] bool DrawReset() noexcept
		{
			return DrawButton({
				.id = "Reset",
				.glyph = kResetGlyph,
				.tooltip = Localization::Text(
					"$DMUI_Controls_ResetSettingTooltip",
					"Reset this setting to its default.")
			});
		}

		void DrawHighlight() noexcept
		{
			ImGui::GetWindowDrawList()->AddRect(
				ImGui::GetItemRectMin(),
				ImGui::GetItemRectMax(),
				ImGui::GetColorU32(Theme::colors::Accent()),
				ImGui::GetStyle().FrameRounding,
				0,
				2.0f);
		}

		// Kept even while unchanged, or a slider would shrink under the pointer.
		void ReserveReset() noexcept
		{
			auto* window = ImGui::GetCurrentWindow();
			s_row.window = window;
			s_row.savedWorkRectMaxX = window->WorkRect.Max.x;
			s_row.savedContentMaxX = window->ContentRegionRect.Max.x;
			s_row.resetReserved = true;
			const auto width = ImGui::GetFontSize() +
				ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
			window->WorkRect.Max.x -= width;
			window->ContentRegionRect.Max.x -= width;
		}

		void ReleaseReset() noexcept
		{
			if (!s_row.resetReserved)
				return;
			s_row.window->WorkRect.Max.x = s_row.savedWorkRectMaxX;
			s_row.window->ContentRegionRect.Max.x = s_row.savedContentMaxX;
			s_row.resetReserved = false;
		}

		void BeginCompact(const char* a_id, bool a_noReset) noexcept
		{
			ImGui::PushID(a_id);
			ImGui::BeginGroup();
			if (!s_label.empty())
			{
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(s_label.c_str());
				if (!s_help.empty())
					Tooltip::Item(s_help);
				if (s_row.changed)
				{
					ImGui::SameLine();
					s_row.resetPressed = DrawReset();
				}
			}
			else
			{
				if (!a_noReset)
					ReserveReset();
				ImGui::BeginGroup();
			}
			ImGui::PushItemWidth(-FLT_MIN);
			s_row.open = true;
		}

		[[nodiscard]] bool EndCompact() noexcept
		{
			ImGui::PopItemWidth();
			auto resetPressed = s_row.resetPressed;
			// With no label line, the control carries the help and Reset follows it.
			if (s_label.empty())
			{
				ImGui::EndGroup();
				ReleaseReset();
				Tooltip::Item(s_help);
				if (s_row.changed)
				{
					ImGui::SameLine();
					resetPressed = DrawReset();
				}
			}
			auto feedback = FieldFeedback::ResolveUnderControl({
				.message = s_feedback,
				.severity = s_row.feedbackSeverity,
				.controlWidth = ImGui::GetContentRegionAvail().x
			});
			// The control's own item spacing already separates them.
			feedback.leadingExtent = 0.0f;
			FieldFeedback::Draw(feedback, FieldFeedback::Region::kControl);
			ImGui::EndGroup();
			resetPressed |= ControllerNavigation::ResetFocusedRow(
				s_row.changed, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
			if (s_row.highlight)
				DrawHighlight();
			ImGui::PopID();
			Close();
			return resetPressed;
		}
	}

	bool IsOpen() noexcept
	{
		return s_row.open;
	}

	bool PlainValue() noexcept
	{
		return s_row.open && IsMenuRow();
	}

	bool IsChosen() noexcept
	{
		return s_row.chosen;
	}

	std::string TakeChosenHelp() noexcept
	{
		return std::exchange(s_chosenHelp, {});
	}

	bool Suspend() noexcept
	{
		try
		{
			s_suspended.push_back({ s_row, s_label, s_help, s_feedback });
		}
		catch (...)
		{
			return false;
		}
		Close();
		return true;
	}

	void Resume() noexcept
	{
		if (s_suspended.empty())
			return;
		auto row = std::move(s_suspended.back());
		s_suspended.pop_back();
		s_row = row.state;
		s_label = std::move(row.label);
		s_help = std::move(row.help);
		s_feedback = std::move(row.feedback);
		if (s_row.chosen)
			Theme::PushInverted();
	}

	bool Begin(const Spec& a_row) noexcept
	{
		const auto* context = ImGui::GetCurrentContext();
		if (s_row.open || !a_row.id || a_row.id[0] == '\0' ||
			!context || !context->CurrentWindow)
			return false;
		if (a_row.reveal)
			ImGui::SetScrollHereY(0.5f);

		try
		{
			s_label = a_row.label ? a_row.label : "";
			s_help = a_row.help ? a_row.help : "";
		}
		catch (...)
		{
			Close();
			return false;
		}
		s_row.layout = a_row.layout;
		s_row.changed = a_row.changed;
		s_row.highlight = a_row.highlight;
		if (s_row.layout == Layout::kCompact)
		{
			BeginCompact(a_row.id, a_row.noReset);
			return true;
		}

		auto* window = ImGui::GetCurrentWindow();
		const auto cursor = ImGui::GetCursorScreenPos();
		const auto joins =
			s_run.window == window &&
			s_run.frame == ImGui::GetFrameCount() &&
			std::abs(cursor.y - (s_run.maxY + ImGui::GetStyle().ItemSpacing.y)) < 0.5f;
		if (joins)
			ImGui::SetCursorScreenPos({ cursor.x,
				s_run.maxY + ImTrunc(Theme::ActiveLook().style.rowGap * Theme::Scale()) });
		s_row.index = joins ? s_run.count : 0;

		ImGui::PushID(a_row.id);
		s_row.heightKey = ImGui::GetID("##Height");
		if (IsMenuRow())
		{
			s_row.chosen = IsUnderPointerOrFocus(ImGui::GetCursorScreenPos());
			if (s_row.chosen)
				s_chosenHelp = std::move(s_help);
			s_help.clear();
		}
		const auto fill = s_row.chosen ? ImGui::GetColorU32(Theme::colors::Accent()) :
			ImGui::GetColorU32(s_row.index % 2 != 0 ? ImGuiCol_TableRowBgAlt : ImGuiCol_TableRowBg);
		if (s_row.chosen)
			Theme::PushInverted();
		if (!ImGui::BeginTable(
				"##DearModdingUI.FieldRow",
				2,
				ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX))
		{
			ImGui::PopID();
			Close();
			return false;
		}
		ImGui::TableSetupColumn("##Label", ImGuiTableColumnFlags_WidthStretch, 3.0f);
		ImGui::TableSetupColumn("##Value", ImGuiTableColumnFlags_WidthStretch, 2.0f);
		s_row.window = window;
		s_row.tableId = ImGui::GetCurrentTable()->ID;
		ImGui::TableNextRow();
		ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, fill);
		(void)ImGui::TableSetColumnIndex(0);

		const auto labelOrigin = ImGui::GetCursorScreenPos();
		if (s_row.layout == Layout::kFullSpan)
		{
			s_row.fullSpanMaxX = ImGui::GetCurrentTable()->Columns[1].WorkMaxX;
			s_row.savedWorkRectMaxX = window->WorkRect.Max.x;
			window->WorkRect.Max.x = s_row.fullSpanMaxX;
			const auto clip = window->ClipRect;
			ImGui::PushClipRect(clip.Min, { s_row.fullSpanMaxX, clip.Max.y }, false);
			s_row.fullSpanClipPushed = true;
		}
		const auto wrapWidth =
			(std::max)(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize());
		s_row.labelHeight = LabelBlockHeight(wrapWidth);
		if (s_row.labelHeight > 0.0f)
		{
			s_row.labelRect = {
				labelOrigin,
				{ labelOrigin.x + wrapWidth, labelOrigin.y + s_row.labelHeight }
			};
			ImGui::Dummy({ 0.0f, s_row.labelHeight });
		}
		if (s_row.layout == Layout::kLabelValue)
			(void)ImGui::TableSetColumnIndex(1);

		s_row.buttonExtent = ImGui::GetFrameHeight();
		s_row.resetWidth = ResetButtonWidth(Localization::Text(kResetText), s_row.buttonExtent);
		// The row around this table already pads it.
		ImGui::PushStyleVarY(ImGuiStyleVar_CellPadding, 0.0f);
		const auto opened = ImGui::BeginTable(
				"##DearModdingUI.FieldRowControls",
				2,
				ImGuiTableFlags_SizingStretchProp,
				s_row.layout == Layout::kFullSpan ?
					ImVec2{
						(std::max)(s_row.fullSpanMaxX - ImGui::GetCursorScreenPos().x, 0.0f),
						0.0f
					} :
					ImVec2{});
		if (!opened)
		{
			ImGui::PopStyleVar();
			RestoreFullSpanContent();
			ImGui::EndTable();
			ImGui::PopID();
			Close();
			return false;
		}
		ImGui::TableSetupColumn("##Value", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("##Reset", ImGuiTableColumnFlags_WidthFixed, s_row.resetWidth);
		ImGui::TableNextRow(ImGuiTableRowFlags_None, s_row.buttonExtent);
		ImGui::PopStyleVar();
		(void)ImGui::TableSetColumnIndex(0);
		if (HostLabelsRow())
			ImGui::SetNextItemWidth(-FLT_MIN);
		// The value cell is a frame line, so text centers beside frame controls.
		if (s_row.layout == Layout::kLabelValue)
			ImGui::AlignTextToFramePadding();
		s_row.open = true;
		return true;
	}

	void SetFeedback(DMUI_Severity a_severity, std::string_view a_message) noexcept
	{
		if (!s_row.open)
			return;
		try
		{
			s_feedback.assign(a_message);
			s_row.feedbackSeverity = a_severity;
		}
		catch (...)
		{
			s_feedback.clear();
		}
	}

	bool End() noexcept
	{
		if (!s_row.open)
			return false;
		if (s_row.layout == Layout::kCompact)
			return EndCompact();

		const auto* controls = ImGui::GetCurrentTable();
		const auto controlContentRect = TableRowContentRect(controls, 0);
		const auto controlContentEnd = ImGui::GetCursorScreenPos();
		// Leaving the value cell is what gives the row its height.
		(void)ImGui::TableSetColumnIndex(1);
		const auto controlsMaxY = controls->RowPosY2;
		const auto resetContentRect = TableRowContentRect(controls, 1);
		const auto* row = ImGui::GetCurrentContext()->Tables.GetByKey(s_row.tableId);
		const auto labelWidth =
			(std::max)(row->Columns[0].WorkMaxX - row->Columns[0].WorkMinX, 1.0f);
		const auto containerWidth =
			(std::max)(row->Columns[1].WorkMaxX - row->Columns[0].WorkMinX, 1.0f);
		const auto feedback = FieldFeedback::ResolveLayout({
			s_feedback,
			s_row.feedbackSeverity,
			s_row.layout == Layout::kLabelValue,
			labelWidth,
			controlContentRect.GetWidth(),
			containerWidth
		});
		(void)ImGui::TableSetColumnIndex(0);
		if (FieldFeedback::RequiredExtent(feedback, FieldFeedback::Region::kControl) > 0.0f)
		{
			PlaceRowContent(controlContentEnd);
			FieldFeedback::Draw(feedback, FieldFeedback::Region::kControl);
		}
		(void)ImGui::TableSetColumnIndex(1);
		auto resetPressed = false;
		if (s_row.changed)
		{
			resetPressed = DrawResetButton(
				"##DearModdingUI.FieldRowReset",
				{
					resetContentRect.Min.x,
					// Full-span rows can be page-tall; keep Reset on the first line.
					s_row.layout == Layout::kFullSpan ?
						resetContentRect.Min.y :
						RowContentY(
							resetContentRect.Min.y,
							resetContentRect.GetHeight(),
							s_row.buttonExtent)
				},
				{ s_row.resetWidth, s_row.buttonExtent },
				Localization::Text(kResetText),
				Localization::Text(
					"$DMUI_Controls_ResetSettingTooltip",
					"Reset this setting to its default."));
			resetPressed |= ControllerNavigation::ResetFocusedRow(
				true,
				{ s_row.labelRect.Min.x, resetContentRect.Min.y },
				{ resetContentRect.Max.x, (std::max)(controlsMaxY, resetContentRect.Max.y) });
		}
		ImGui::EndTable();
		RestoreFullSpanContent();

		const auto* table = ImGui::GetCurrentTable();
		(void)ImGui::TableSetColumnIndex(0);
		const auto labelExtent =
			FieldFeedback::RequiredExtent(feedback, FieldFeedback::Region::kLabel);
		if (labelExtent > 0.0f)
			ImGui::Dummy({ 0.0f, labelExtent });
		const auto containerExtent =
			FieldFeedback::RequiredExtent(feedback, FieldFeedback::Region::kContainer);
		const auto contentMaxY = (std::max)(s_row.labelRect.Max.y, controlsMaxY);
		const auto clip = s_row.window->ClipRect;
		if (containerExtent > 0.0f)
		{
			const auto first = TableRowContentRect(table, 0);
			PlaceRowContent({ first.Min.x, contentMaxY });
			ImGui::PushClipRect(clip.Min, { first.Min.x + feedback.width, clip.Max.y }, false);
			FieldFeedback::Draw(feedback, FieldFeedback::Region::kContainer);
			ImGui::PopClipRect();
		}
		if (HostLabelsRow())
		{
			auto labelRect = s_row.layout == Layout::kFullSpan ?
				s_row.labelRect :
				TableRowContentRect(table, 0);
			if (containerExtent > 0.0f)
				labelRect.Max.y = contentMaxY;
			if (s_row.layout == Layout::kFullSpan)
			{
				ImGui::PushClipRect(clip.Min, { s_row.fullSpanMaxX, clip.Max.y }, false);
				DrawLabel(labelRect, feedback);
				ImGui::PopClipRect();
			}
			else
				DrawLabel(labelRect, feedback);
		}
		ImGui::EndTable();
		ImGui::PopID();

		const ImRect bounds{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
		if (s_row.highlight)
			DrawHighlight();
		// Rows of one run share a rule, as rows of one table would.
		if (s_row.index > 0)
			s_row.window->DrawList->AddLine(
				bounds.Min,
				{ bounds.Max.x, bounds.Min.y },
				ImGui::GetColorU32(ImGuiCol_TableBorderLight));
		if (IsMenuRow())
			s_row.window->StateStorage.SetFloat(s_row.heightKey, bounds.GetHeight());
		s_run = { s_row.window, ImGui::GetFrameCount(), bounds.Max.y, s_row.index + 1 };
		Close();
		return resetPressed;
	}
}
