#pragma once

// Generated from schema/ui-contract.json; do not edit.

#include <DearModdingUI/CUIAPI.h>

namespace DearModdingUI::UI::Bindings
{
	[[nodiscard]] DMUI_Result DMUI_CALL BeginField(
		DMUI_ClientHandle a_client,
		const DMUI_FieldDescriptor* a_field,
		uint32_t* a_visible) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL SetFieldFeedback(
		DMUI_ClientHandle a_client,
		const DMUI_FieldFeedback* a_feedback) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL EndField(
		DMUI_ClientHandle a_client,
		uint32_t* a_resetPressed) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Field(
		DMUI_ClientHandle a_client,
		const char* a_id,
		void* a_value,
		uint32_t a_valueSize,
		const DMUI_FieldOptions* a_options,
		DMUI_FieldResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL BeginSection(
		DMUI_ClientHandle a_client,
		const DMUI_SectionDescriptor* a_section,
		uint32_t* a_visible) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Toggle(
		DMUI_ClientHandle a_client,
		const DMUI_ToggleDescriptor* a_toggle,
		DMUI_ToggleResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Numeric(
		DMUI_ClientHandle a_client,
		const DMUI_NumericDescriptor* a_numeric,
		DMUI_NumericResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Choice(
		DMUI_ClientHandle a_client,
		const DMUI_ChoiceDescriptor* a_choice,
		DMUI_ChoiceResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL ColorEdit(
		DMUI_ClientHandle a_client,
		const DMUI_ColorEditDescriptor* a_color,
		DMUI_ColorEditResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL KeyCapture(
		DMUI_ClientHandle a_client,
		const DMUI_KeyCaptureDescriptor* a_capture,
		DMUI_KeyCaptureResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Vector(
		DMUI_ClientHandle a_client,
		const DMUI_VectorDescriptor* a_vector,
		DMUI_VectorResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL StringList(
		DMUI_ClientHandle a_client,
		const DMUI_StringListDescriptor* a_list,
		DMUI_StringListResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL TextInput(
		DMUI_ClientHandle a_client,
		const char* a_id,
		DMUI_TextBuffer* a_buffer,
		const DMUI_TextInputOptions* a_options,
		DMUI_TextInputState* a_state) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Button(
		DMUI_ClientHandle a_client,
		const DMUI_ButtonDescriptor* a_button,
		uint32_t* a_pressed) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Text(
		DMUI_ClientHandle a_client,
		const char* a_text,
		size_t a_textLength,
		const DMUI_TextSpan* a_spans,
		uint32_t a_spanCount,
		const DMUI_TextOptions* a_options) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Selectable(
		DMUI_ClientHandle a_client,
		const char* a_label,
		uint32_t a_selected,
		const DMUI_SelectableOptions* a_options,
		uint32_t* a_pressed) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL ProgressBar(
		DMUI_ClientHandle a_client,
		float a_fraction,
		const DMUI_ProgressBarOptions* a_options) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Spinner(
		DMUI_ClientHandle a_client,
		const DMUI_SpinnerDescriptor* a_spinner) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Image(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image,
		const DMUI_ImageDrawOptions* a_options,
		uint32_t* a_drawn) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Plot(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_PlotDescriptor* a_plot) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Separator(
		DMUI_ClientHandle a_client) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Spacing(
		DMUI_ClientHandle a_client) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL TextView(
		DMUI_ClientHandle a_client,
		const DMUI_TextViewDescriptor* a_view,
		DMUI_TextViewState* a_state) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL LinkRow(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_LinkDescriptor* a_links,
		uint32_t a_count) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Faq(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_FaqEntry* a_entries,
		uint32_t a_count) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL BeginPanel(
		DMUI_ClientHandle a_client,
		const DMUI_PanelDescriptor* a_panel,
		uint32_t* a_visible) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL BeginLayout(
		DMUI_ClientHandle a_client,
		const DMUI_LayoutDescriptor* a_layout,
		uint32_t* a_visible) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL BeginTable(
		DMUI_ClientHandle a_client,
		const DMUI_TableDescriptor* a_table,
		DMUI_TableResult* a_result,
		uint32_t* a_visible) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL NextCell(
		DMUI_ClientHandle a_client,
		const DMUI_CellOptions* a_options) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL BeginTooltip(
		DMUI_ClientHandle a_client,
		const DMUI_TooltipOptions* a_options,
		uint32_t* a_visible) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL BeginPopup(
		DMUI_ClientHandle a_client,
		const DMUI_PopupDescriptor* a_popup,
		uint32_t* a_open,
		uint32_t* a_visible) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL BeginDisabled(
		DMUI_ClientHandle a_client,
		uint32_t a_disabled) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL PushID(
		DMUI_ClientHandle a_client,
		const void* a_bytes,
		size_t a_length) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL PushFont(
		DMUI_ClientHandle a_client,
		DMUI_FontRole a_role) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL IsHovered(
		DMUI_ClientHandle a_client,
		const DMUI_HoverOptions* a_options,
		uint32_t* a_hovered) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL SetDefaultFocus(
		DMUI_ClientHandle a_client) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Shortcut(
		DMUI_ClientHandle a_client,
		const char* a_chord,
		DMUI_UIShortcutFlags a_flags,
		uint32_t* a_pressed) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL SetClipboardText(
		DMUI_ClientHandle a_client,
		const char* a_text,
		size_t a_textLength) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL GetStyleMetrics(
		DMUI_ClientHandle a_client,
		DMUI_StyleMetrics* a_metrics) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL GetThemeTokens(
		DMUI_ClientHandle a_client,
		DMUI_ThemeTokens* a_tokens) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL GetPointerState(
		DMUI_ClientHandle a_client,
		DMUI_PointerState* a_state) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL GetTime(
		DMUI_ClientHandle a_client,
		DMUI_TimeInfo* a_time) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL MeasureText(
		DMUI_ClientHandle a_client,
		const char* a_text,
		size_t a_textLength,
		float a_wrapWidth,
		DMUI_Vec2* a_size) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Canvas(
		DMUI_ClientHandle a_client,
		const DMUI_CanvasDescriptor* a_canvas,
		DMUI_CanvasResult* a_result) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL Draw(
		DMUI_ClientHandle a_client,
		DMUI_DrawTarget a_target,
		const void* a_commands,
		size_t a_byteCount) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL End(
		DMUI_ClientHandle a_client,
		DMUI_UIScopeKind a_kind) noexcept;
	[[nodiscard]] DMUI_Result DMUI_CALL AcquireImGui(
		DMUI_ClientHandle a_client,
		const DMUI_ImGuiRequest* a_request,
		DMUI_ImGuiAccess* a_access) noexcept;

	[[nodiscard]] inline DMUI_UIAPI MakeAPI() noexcept
	{
		return {
			&BeginField,
			&SetFieldFeedback,
			&EndField,
			&Field,
			&BeginSection,
			&Toggle,
			&Numeric,
			&Choice,
			&ColorEdit,
			&KeyCapture,
			&Vector,
			&StringList,
			&TextInput,
			&Button,
			&Text,
			&Selectable,
			&ProgressBar,
			&Spinner,
			&Image,
			&Plot,
			&Separator,
			&Spacing,
			&TextView,
			&LinkRow,
			&Faq,
			&BeginPanel,
			&BeginLayout,
			&BeginTable,
			&NextCell,
			&BeginTooltip,
			&BeginPopup,
			&BeginDisabled,
			&PushID,
			&PushFont,
			&IsHovered,
			&SetDefaultFocus,
			&Shortcut,
			&SetClipboardText,
			&GetStyleMetrics,
			&GetThemeTokens,
			&GetPointerState,
			&GetTime,
			&MeasureText,
			&Canvas,
			&Draw,
			&End,
			&AcquireImGui
		};
	}
}
