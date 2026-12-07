#include <DearModdingUI/controls/SettingsTable.h>

#include <DearModdingUI/SettingsActions.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/FieldFeedback.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/host/ControllerNavigation.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <new>
#include <string>

namespace DearModdingUI::SettingsTable
{
	namespace
	{
		constexpr Support::Phrase kResetText{ "$DMUI_Controls_Reset", "Reset" };

		struct RenderState
		{
			BracketState bracket;
			ImGuiID tableId{ 0 };
			ImGuiID controlsId{ 0 };
			ImGuiWindow* window{ nullptr };
			int tableIdDepth{ 0 };
			int rowIdDepth{ 0 };
			int controlsIdDepth{ 0 };
			float labelHeight{ 0.0f };
			float buttonExtent{ 0.0f };
			float resetWidth{ 0.0f };
			float fullSpanMaxX{ 0.0f };
			float savedWorkRectMaxX{ 0.0f };
			ImRect labelRect;
			std::string label;
			std::string description;
			std::string feedback;
			DMUI_FieldFeedbackSeverity feedbackSeverity{
				DMUI_FIELD_FEEDBACK_SEVERITY_INFO
			};
			RowLayout layout{ RowLayout::kLabelValue };
			bool fullSpanClipPushed{ false };
			bool standalone{ false };
		};

		thread_local RenderState s_state;
		thread_local DMUI_ClientHandle s_callbackClient{
			DMUI_INVALID_CLIENT_HANDLE
		};
		thread_local uint32_t s_callbackDepth{ 0 };
		thread_local bool s_settingsAllowed{ false };
		thread_local ImGuiErrorRecoveryState s_callbackRecovery;
		thread_local bool s_hasCallbackRecovery{ false };

		[[nodiscard]] bool HasDrawingContext() noexcept
		{
			const auto* context = ImGui::GetCurrentContext();
			return context && context->CurrentWindow;
		}

		[[nodiscard]] bool HasExpectedTable(
			ImGuiID a_tableId,
			int a_idDepth) noexcept
		{
			const auto* context = ImGui::GetCurrentContext();
			return context &&
				context->CurrentTable &&
				context->CurrentTable->ID == a_tableId &&
				context->CurrentWindow == s_state.window &&
				context->CurrentWindow->IDStack.Size == a_idDepth;
		}

		[[nodiscard]] float LabelBlockHeight(
			const char* a_label,
			const char* a_description,
			float a_wrapWidth) noexcept
		{
			// An empty label is still one line tall in ImGui; label-less rows reserve no header.
			if ((!a_label || a_label[0] == '\0') && (!a_description || a_description[0] == '\0'))
				return 0.0f;
			float labelHeight{};
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubheading };
				labelHeight = ImGui::CalcTextSize(
					a_label,
					nullptr,
					false,
					a_wrapWidth).y;
			}
			if (!a_description || a_description[0] == '\0')
				return labelHeight;

			float descriptionHeight{};
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				descriptionHeight = ImGui::CalcTextSize(
					a_description,
					nullptr,
					false,
					a_wrapWidth).y;
			}
			return labelHeight +
				ImGui::GetStyle().ItemSpacing.y +
				descriptionHeight;
		}

		[[nodiscard]] ImRect TableRowContentRect(
			const ImGuiTable* a_table,
			int a_column) noexcept
		{
			if (!a_table)
				return {};
			const auto origin = ImGui::GetCursorScreenPos();
			const auto width = (std::max)(
				ImGui::GetContentRegionAvail().x,
				0.0f);
			const auto cell = ImGui::TableGetCellBgRect(a_table, a_column);
			// Table rows follow ItemSize, so remove cell padding rather than Selectable spacing.
			const auto content = ResolveRowContentRect(
				RowContentRectKind::kTable,
				{
					origin.x,
					cell.Min.y,
					origin.x + width,
					cell.Max.y
				},
				a_table->RowCellPaddingY);
			return {
				{ content.minX, content.minY },
				{ content.maxX, content.maxY }
			};
		}

		void DrawLabel(
			const ImRect& a_contentRect,
			const FieldFeedback::LayoutPlan& a_feedback) noexcept
		{
			const auto totalHeight = s_state.labelHeight +
				FieldFeedback::RequiredExtent(
					a_feedback,
					FieldFeedback::Region::kLabel);
			PlaceRowContent({
				a_contentRect.Min.x,
				RowContentY(
					a_contentRect.Min.y,
					a_contentRect.GetHeight(),
					totalHeight)
			});
			// Wrap positions are window-local, unlike the content rectangle.
			ImGui::PushTextWrapPos(
				ImGui::GetCursorPosX() +
					(std::max)(
						a_contentRect.GetWidth(),
						ImGui::GetFontSize()));
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubheading };
				ImGui::TextUnformatted(s_state.label.c_str());
			}
			if (!s_state.description.empty())
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				ImGui::TextDisabled("%s", s_state.description.c_str());
			}
			ImGui::PopTextWrapPos();
			FieldFeedback::Draw(
				a_feedback,
				FieldFeedback::Region::kLabel);
		}

		[[nodiscard]] float ResetColumnWidth(float a_buttonExtent) noexcept
		{
			return SettingsActionButtonWidth(
				SettingsAction::kReset,
				Localization::Text(kResetText),
				a_buttonExtent);
		}

		void ClearRowState() noexcept
		{
			s_state.controlsId = 0;
			s_state.rowIdDepth = 0;
			s_state.controlsIdDepth = 0;
			s_state.labelHeight = 0.0f;
			s_state.buttonExtent = 0.0f;
			s_state.resetWidth = 0.0f;
			s_state.fullSpanMaxX = 0.0f;
			s_state.savedWorkRectMaxX = 0.0f;
			s_state.labelRect = {};
			s_state.label.clear();
			s_state.description.clear();
			s_state.feedback.clear();
			s_state.feedbackSeverity =
				DMUI_FIELD_FEEDBACK_SEVERITY_INFO;
			s_state.layout = RowLayout::kLabelValue;
			s_state.fullSpanClipPushed = false;
			s_state.standalone = false;
		}

		// Unlabeled full-span rows give the client the whole row layout.
		[[nodiscard]] bool HostLabelsRow() noexcept
		{
			return s_state.layout != RowLayout::kFullSpan ||
				s_state.labelHeight > 0.0f;
		}

		void RestoreFullSpanContent() noexcept
		{
			if (!s_state.fullSpanClipPushed || !s_state.window)
				return;
			ImGui::PopClipRect();
			s_state.window->WorkRect.Max.x = s_state.savedWorkRectMaxX;
			s_state.fullSpanClipPushed = false;
		}

		void ClearTableState() noexcept
		{
			s_state.tableId = 0;
			s_state.window = nullptr;
			s_state.tableIdDepth = 0;
		}

		void RecoverOpenBrackets() noexcept
		{
			const auto owner = s_state.bracket.Owner();
			const auto standalone = s_state.standalone;
			auto tableClosed = false;
			if (s_state.bracket.CurrentPhase() == Phase::kRow &&
				HasExpectedTable(
					s_state.controlsId,
					s_state.controlsIdDepth))
			{
				ImGui::EndTable();
				RestoreFullSpanContent();
				if (HasExpectedTable(s_state.tableId, s_state.rowIdDepth))
				{
					ImGui::PopID();
					ClearRowState();
					(void)s_state.bracket.EndRow(owner);
				}
			}

			if (s_state.bracket.CurrentPhase() == Phase::kTable &&
				HasExpectedTable(s_state.tableId, s_state.tableIdDepth))
			{
				ImGui::EndTable();
				ClearTableState();
				(void)s_state.bracket.EndTable(owner);
				tableClosed = true;
			}
			if (standalone && tableClosed)
				ImGui::PopID();
		}
	}

	ClientCallbackGuard::ClientCallbackGuard(
		DMUI_ClientHandle a_client,
		bool a_settingsAllowed) noexcept
	{
		if (s_callbackDepth == 0)
		{
			ResetBracketState();
			s_callbackClient = a_client;
			s_settingsAllowed = a_settingsAllowed;
			s_hasCallbackRecovery = HasDrawingContext();
			if (s_hasCallbackRecovery)
				ImGui::ErrorRecoveryStoreState(&s_callbackRecovery);
		}
		++s_callbackDepth;
	}

	ClientCallbackGuard::~ClientCallbackGuard() noexcept
	{
		if (s_callbackDepth == 0)
			return;
		--s_callbackDepth;
		if (s_callbackDepth == 0)
		{
			RecoverOpenBrackets();
			if (s_hasCallbackRecovery && HasDrawingContext())
				ImGui::ErrorRecoveryTryToRecoverState(&s_callbackRecovery);
			ResetBracketState();
			s_callbackClient = DMUI_INVALID_CLIENT_HANDLE;
			s_settingsAllowed = false;
			s_hasCallbackRecovery = false;
		}
	}

	bool AcceptsClient(DMUI_ClientHandle a_client) noexcept
	{
		return s_callbackDepth == 1 &&
			s_settingsAllowed &&
			a_client != DMUI_INVALID_CLIENT_HANDLE &&
			a_client == s_callbackClient;
	}

	bool AcceptsFieldClient(DMUI_ClientHandle a_client) noexcept
	{
		return s_callbackDepth == 1 &&
			a_client != DMUI_INVALID_CLIENT_HANDLE &&
			a_client == s_callbackClient;
	}

	BeginResult Begin(
		DMUI_ClientHandle a_owner,
		const char* a_id) noexcept
	{
		if (!a_id || a_id[0] == '\0')
			return { DMUI_RESULT_INVALID_ARGUMENT, false };
		if (!HasDrawingContext())
			return { DMUI_RESULT_HOST_NOT_READY, false };

		const auto transition = s_state.bracket.BeginTable(a_owner);
		if (transition != DMUI_RESULT_OK)
			return { transition, false };

		const auto visible = ImGui::BeginTable(
			a_id,
			2,
			ImGuiTableFlags_SizingStretchProp |
				ImGuiTableFlags_RowBg |
				ImGuiTableFlags_BordersInnerH |
				ImGuiTableFlags_PadOuterX);
		if (!visible)
		{
			(void)s_state.bracket.EndTable(a_owner);
			return { DMUI_RESULT_OK, false };
		}

		ImGui::TableSetupColumn(
			Localization::Text("$DMUI_Controls_SettingColumn", "Setting"),
			ImGuiTableColumnFlags_WidthStretch,
			3.0f);
		ImGui::TableSetupColumn(
			Localization::Text("$DMUI_Controls_ValueColumn", "Value"),
			ImGuiTableColumnFlags_WidthStretch,
			2.0f);
		s_state.tableId = ImGui::GetCurrentTable()->ID;
		s_state.window = ImGui::GetCurrentWindow();
		s_state.tableIdDepth = s_state.window->IDStack.Size;
		return { DMUI_RESULT_OK, true };
	}

	BeginResult BeginRow(
		DMUI_ClientHandle a_owner,
		const char* a_id,
		const char* a_label,
		const char* a_description,
		RowLayout a_layout) noexcept
	{
		if (!a_id || a_id[0] == '\0' || !a_label)
			return { DMUI_RESULT_INVALID_ARGUMENT, false };
		if (!HasExpectedTable(s_state.tableId, s_state.tableIdDepth))
			return { DMUI_RESULT_UNBALANCED_BRACKET, false };

		try
		{
			s_state.label = a_label;
			s_state.description = a_description ? a_description : "";
			s_state.layout = a_layout;
		}
		catch (const std::bad_alloc&)
		{
			ClearRowState();
			return { DMUI_RESULT_RESOURCE_EXHAUSTED, false };
		}
		catch (...)
		{
			ClearRowState();
			return { DMUI_RESULT_CALLBACK_FAILED, false };
		}

		const auto transition = s_state.bracket.BeginRow(a_owner);
		if (transition != DMUI_RESULT_OK)
		{
			ClearRowState();
			return { transition, false };
		}

		ImGui::PushID(a_id);
		s_state.rowIdDepth = s_state.window->IDStack.Size;
		ImGui::TableNextRow();
		(void)ImGui::TableSetColumnIndex(0);
		const auto labelOrigin = ImGui::GetCursorScreenPos();
		if (a_layout == RowLayout::kFullSpan)
		{
			ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(0, 0, 0, 0));
			const auto* table = ImGui::GetCurrentTable();
			const auto finalCell = ImGui::TableGetCellBgRect(table, 1);
			s_state.fullSpanMaxX =
				finalCell.Max.x - table->CellPaddingX;
			s_state.savedWorkRectMaxX = s_state.window->WorkRect.Max.x;
			s_state.window->WorkRect.Max.x = s_state.fullSpanMaxX;
			const auto clip = s_state.window->ClipRect;
			ImGui::PushClipRect(
				clip.Min,
				{ s_state.fullSpanMaxX, clip.Max.y },
				false);
			s_state.fullSpanClipPushed = true;
		}
		const auto wrapWidth = (std::max)(
			ImGui::GetContentRegionAvail().x,
			ImGui::GetFontSize());
		s_state.labelHeight = LabelBlockHeight(
			s_state.label.c_str(),
			s_state.description.c_str(),
			wrapWidth);
		if (s_state.labelHeight > 0.0f)
		{
			s_state.labelRect = {
				labelOrigin,
				{
					labelOrigin.x + wrapWidth,
					labelOrigin.y + s_state.labelHeight
				}
			};
			ImGui::Dummy({ 0.0f, s_state.labelHeight });
		}
		if (a_layout == RowLayout::kLabelValue)
			(void)ImGui::TableSetColumnIndex(1);

		s_state.buttonExtent = ImGui::GetFrameHeight();
		s_state.resetWidth = ResetColumnWidth(s_state.buttonExtent);
		const auto visible = ImGui::BeginTable(
			"##DearModdingUI.SettingsRowControls",
			2,
			ImGuiTableFlags_SizingStretchProp,
			a_layout == RowLayout::kFullSpan ?
				ImVec2{
					(std::max)(
						s_state.fullSpanMaxX -
							ImGui::GetCursorScreenPos().x,
						0.0f),
					0.0f
				} :
				ImVec2{});
		if (!visible)
		{
			RestoreFullSpanContent();
			ImGui::PopID();
			(void)s_state.bracket.EndRow(a_owner);
			ClearRowState();
			return { DMUI_RESULT_OK, false };
		}
		s_state.controlsId = ImGui::GetCurrentTable()->ID;
		s_state.controlsIdDepth = s_state.window->IDStack.Size;

		ImGui::TableSetupColumn(
			"##Value",
			ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn(
			"##Reset",
			ImGuiTableColumnFlags_WidthFixed,
			s_state.resetWidth);
		ImGui::TableNextRow(
			ImGuiTableRowFlags_None,
			s_state.buttonExtent + ImGui::GetStyle().CellPadding.y * 2.0f);
		(void)ImGui::TableSetColumnIndex(0);
		if (HostLabelsRow())
			ImGui::SetNextItemWidth(-FLT_MIN);
		// The value cell is a frame line, so client text centers beside frame controls.
		if (a_layout == RowLayout::kLabelValue)
			ImGui::AlignTextToFramePadding();
		return { DMUI_RESULT_OK, true };
	}

	DMUI_Result EndRow(
		DMUI_ClientHandle a_owner,
		const FieldEndOptions& a_options,
		bool& a_resetPressed) noexcept
	{
		a_resetPressed = false;
		if (s_state.bracket.CurrentPhase() != Phase::kRow ||
			s_state.bracket.Owner() != a_owner ||
			!HasExpectedTable(
				s_state.controlsId,
				s_state.controlsIdDepth))
			return DMUI_RESULT_UNBALANCED_BRACKET;
		const auto* controls = ImGui::GetCurrentTable();
		const auto controlsMaxY = controls->OuterRect.Max.y;
		const auto controlContentRect = TableRowContentRect(controls, 0);
		const auto controlContentEnd = ImGui::GetCursorScreenPos();
		(void)ImGui::TableSetColumnIndex(1);
		const auto resetContentRect = TableRowContentRect(controls, 1);
		const auto* outerTable =
			ImGui::GetCurrentContext()->Tables.GetByKey(s_state.tableId);
		if (!outerTable)
			return DMUI_RESULT_UNBALANCED_BRACKET;
		const auto labelWidth = (std::max)(
			outerTable->Columns[0].WorkMaxX -
				outerTable->Columns[0].WorkMinX,
			1.0f);
		const auto containerWidth = (std::max)(
			outerTable->Columns[1].WorkMaxX -
				outerTable->Columns[0].WorkMinX,
			1.0f);
		const auto feedback = FieldFeedback::ResolveLayout({
			s_state.feedback,
			s_state.feedbackSeverity,
			s_state.layout == RowLayout::kLabelValue,
			labelWidth,
			controlContentRect.GetWidth(),
			containerWidth
		});
		(void)ImGui::TableSetColumnIndex(0);
		if (FieldFeedback::RequiredExtent(
				feedback,
				FieldFeedback::Region::kControl) > 0.0f)
		{
			PlaceRowContent(controlContentEnd);
			FieldFeedback::Draw(
				feedback,
				FieldFeedback::Region::kControl);
		}
		(void)ImGui::TableSetColumnIndex(1);
		if (a_options.resetVisible)
		{
			a_resetPressed = DrawSettingsActionButton(
				"##DearModdingUI.SettingsRowReset",
				{
					resetContentRect.Min.x,
					// Full-span rows can be page-tall; keep Reset on the first line.
					s_state.layout == RowLayout::kFullSpan ?
						resetContentRect.Min.y :
						RowContentY(
							resetContentRect.Min.y,
							resetContentRect.GetHeight(),
							s_state.buttonExtent)
				},
				{ s_state.resetWidth, s_state.buttonExtent },
				SettingsAction::kReset,
				Localization::Text(kResetText),
				a_options.resetEnabled ?
					Localization::Text(
						"$DMUI_Controls_ResetSettingTooltip",
						"Reset this setting to its default.") :
					Localization::Text(
						"$DMUI_Controls_AlreadyDefaultTooltip",
						"This setting already uses its default."),
				a_options.resetEnabled);
			a_resetPressed |= ControllerNavigation::ResetFocusedRow(
				a_options.resetEnabled,
				{ s_state.labelRect.Min.x, resetContentRect.Min.y },
				{ resetContentRect.Max.x, (std::max)(controlsMaxY, resetContentRect.Max.y) });
		}
		ImGui::EndTable();
		RestoreFullSpanContent();

		if (!HasExpectedTable(s_state.tableId, s_state.rowIdDepth))
			return DMUI_RESULT_UNBALANCED_BRACKET;
		const auto* table = ImGui::GetCurrentTable();
		(void)ImGui::TableSetColumnIndex(0);
		const auto labelExtent = FieldFeedback::RequiredExtent(
			feedback,
			FieldFeedback::Region::kLabel);
		if (labelExtent > 0.0f)
		{
			ImGui::Dummy({ 0.0f, labelExtent });
		}
		const auto containerExtent = FieldFeedback::RequiredExtent(
			feedback,
			FieldFeedback::Region::kContainer);
		const auto contentMaxY =
			(std::max)(s_state.labelRect.Max.y, controlsMaxY);
		if (containerExtent > 0.0f)
		{
			const auto first = TableRowContentRect(table, 0);
			PlaceRowContent({
				first.Min.x,
				contentMaxY
			});
			const auto clip = s_state.window->ClipRect;
			ImGui::PushClipRect(
				clip.Min,
				{ first.Min.x + feedback.width, clip.Max.y },
				false);
			FieldFeedback::Draw(
				feedback,
				FieldFeedback::Region::kContainer);
			ImGui::PopClipRect();
		}
		if (HostLabelsRow())
		{
			auto labelRect =
				s_state.layout == RowLayout::kFullSpan ?
					s_state.labelRect :
					TableRowContentRect(table, 0);
			if (containerExtent > 0.0f)
				labelRect.Max.y = contentMaxY;
			if (s_state.layout == RowLayout::kFullSpan)
			{
				const auto clip = s_state.window->ClipRect;
				ImGui::PushClipRect(
					clip.Min,
					{ s_state.fullSpanMaxX, clip.Max.y },
					false);
				DrawLabel(labelRect, feedback);
				ImGui::PopClipRect();
			}
			else
				DrawLabel(labelRect, feedback);
		}
		ImGui::PopID();
		ClearRowState();
		return s_state.bracket.EndRow(a_owner);
	}

	BeginResult BeginField(
		DMUI_ClientHandle a_owner,
		const char* a_id,
		const char* a_label,
		const char* a_description,
		RowLayout a_layout) noexcept
	{
		if (!a_id || a_id[0] == '\0')
			return { DMUI_RESULT_INVALID_ARGUMENT, false };
		if (s_state.bracket.CurrentPhase() == Phase::kTable)
		{
			return BeginRow(
				a_owner,
				a_id,
				a_label ? a_label : "",
				a_description,
				a_layout);
		}

		ImGui::PushID(a_id);
		const auto table = Begin(
			a_owner,
			"##DearModdingUI.StandaloneField");
		if (table.result != DMUI_RESULT_OK || !table.visible)
		{
			ImGui::PopID();
			return table;
		}
		const auto row = BeginRow(
			a_owner,
			"##Field",
			a_label ? a_label : "",
			a_description,
			a_layout);
		if (row.result != DMUI_RESULT_OK || !row.visible)
		{
			(void)End(a_owner);
			ImGui::PopID();
			return row;
		}
		s_state.standalone = true;
		return row;
	}

	DMUI_Result SetFieldFeedback(
		DMUI_ClientHandle a_owner,
		DMUI_FieldFeedbackSeverity a_severity,
		std::string_view a_message) noexcept
	{
		if (s_state.bracket.CurrentPhase() != Phase::kRow ||
			s_state.bracket.Owner() != a_owner ||
			!HasExpectedTable(
				s_state.controlsId,
				s_state.controlsIdDepth))
			return DMUI_RESULT_UNBALANCED_BRACKET;
		if (!FieldFeedback::IsValidSeverity(a_severity))
			return DMUI_RESULT_INVALID_ARGUMENT;
		try
		{
			s_state.feedback.assign(a_message);
			s_state.feedbackSeverity = a_severity;
			return DMUI_RESULT_OK;
		}
		catch (const std::bad_alloc&)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
		catch (...)
		{
			return DMUI_RESULT_CALLBACK_FAILED;
		}
	}

	DMUI_Result EndField(
		DMUI_ClientHandle a_owner,
		const FieldEndOptions& a_options,
		bool& a_resetPressed) noexcept
	{
		if (s_state.bracket.CurrentPhase() != Phase::kRow)
			return DMUI_RESULT_UNBALANCED_BRACKET;
		const auto standalone = s_state.standalone;
		const auto rowResult = EndRow(
			a_owner,
			a_options,
			a_resetPressed);
		if (rowResult != DMUI_RESULT_OK)
			return rowResult;
		if (!standalone)
			return DMUI_RESULT_OK;
		const auto tableResult = End(a_owner);
		ImGui::PopID();
		return tableResult;
	}

	DMUI_Result End(DMUI_ClientHandle a_owner) noexcept
	{
		if (s_state.bracket.CurrentPhase() != Phase::kTable ||
			s_state.bracket.Owner() != a_owner ||
			!HasExpectedTable(s_state.tableId, s_state.tableIdDepth))
			return DMUI_RESULT_UNBALANCED_BRACKET;

		ImGui::EndTable();
		ClearTableState();
		return s_state.bracket.EndTable(a_owner);
	}

	void ResetBracketState() noexcept
	{
		s_state.bracket.Reset();
		ClearRowState();
		ClearTableState();
	}
}
