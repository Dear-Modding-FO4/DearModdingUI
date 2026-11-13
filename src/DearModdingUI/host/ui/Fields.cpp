#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/FieldFeedback.h>
#include <DearModdingUI/controls/SettingsTable.h>
#include <DearModdingUI/host/Status.h>
#include <Support/SizedStruct.h>

// Hand-written rows: the first opens a table that the next non-field call ends.
namespace DearModdingUI::UI
{
	namespace
	{
		constexpr uint32_t kKnownFlags{ DMUI_FIELD_CHANGED | DMUI_FIELD_RESTART_REQUIRED };
		// Bits of a field scope's data.
		constexpr uint64_t kRowOpen{ 1 };
		constexpr uint64_t kResetShown{ 2 };

		thread_local DMUI_ClientHandle s_owner{ DMUI_INVALID_CLIENT_HANDLE };
		thread_local bool s_tableOpen{};
		thread_local bool s_rowOpen{};
		thread_local bool s_resetPressed{};

		void CloseRow(uint64_t a_data) noexcept
		{
			if ((a_data & kRowOpen) == 0)
				return;
			const auto resetShown = (a_data & kResetShown) != 0;
			bool reset{};
			(void)SettingsTable::EndRow(s_owner, { resetShown, resetShown }, reset);
			s_rowOpen = false;
			s_resetPressed = reset;
		}

		[[nodiscard]] DMUI_Result OpenHiddenField(DMUI_Result a_result) noexcept
		{
			return OpenHiddenScope(Scope::kField, a_result);
		}
	}

	void EndFieldTable() noexcept
	{
		if (!s_tableOpen || s_rowOpen)
			return;
		(void)SettingsTable::End(s_owner);
		s_tableOpen = false;
	}

	namespace Bindings
	{
		DMUI_Result DMUI_CALL BeginField(
			DMUI_ClientHandle a_client,
			const DMUI_FieldDescriptor* a_field,
			uint32_t* a_visible) noexcept
		{
			const auto call = EnterField(a_client);
			if (call.Refused())
				return call.result;
			const auto hasVisible = Clear(a_visible);
			const auto field = Support::ReadSized(a_field);
			if (!hasVisible || !field || (field->flags & ~kKnownFlags) != 0 ||
				(field->layout != DMUI_FIELD_LAYOUT_LABEL_VALUE &&
					field->layout != DMUI_FIELD_LAYOUT_FULL_SPAN))
				return OpenHiddenField(DMUI_RESULT_INVALID_ARGUMENT);

			const auto id = ReadString(field->id, kMaxIdBytes, false);
			const auto label = ReadString(field->label, kMaxLabelBytes, true);
			const auto help = ReadString(field->help, kMaxLabelBytes, true);
			if (!id || !label || !help ||
				(field->layout == DMUI_FIELD_LAYOUT_LABEL_VALUE && label->empty()))
				return OpenHiddenField(DMUI_RESULT_INVALID_DESCRIPTOR);
			if (!call.draw)
				return OpenHiddenField(DMUI_RESULT_OK);

			return Guarded([&] {
				const Translated labelText{ *label };
				const Translated helpText{ *help };
				if (!s_tableOpen)
				{
					const auto table =
						SettingsTable::Begin(a_client, "##DearModdingUI.ClientFields");
					if (table.result != DMUI_RESULT_OK || !table.visible)
						return OpenHiddenField(table.result);
					s_owner = a_client;
					s_tableOpen = true;
				}
				const auto row = SettingsTable::BeginRow(
					s_owner,
					id->data(),
					labelText.CStr(),
					helpText.CStr(),
					field->layout == DMUI_FIELD_LAYOUT_FULL_SPAN ?
						SettingsTable::RowLayout::kFullSpan :
						SettingsTable::RowLayout::kLabelValue);
				if (row.result != DMUI_RESULT_OK || !row.visible)
					return OpenHiddenField(row.result);
				s_rowOpen = true;
				const auto opened = OpenScope(
					Scope::kField,
					&CloseRow,
					kRowOpen | ((field->flags & DMUI_FIELD_CHANGED) != 0 ? kResetShown : 0));
				*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
				return opened;
			});
		}

		DMUI_Result DMUI_CALL SetFieldFeedback(
			DMUI_ClientHandle a_client,
			const DMUI_FieldFeedback* a_feedback) noexcept
		{
			const auto call = EnterField(a_client);
			if (call.Refused())
				return call.result;
			const auto feedback = Support::ReadSized(a_feedback);
			if (!feedback || !IsValidStatusSeverity(feedback->severity))
				return DMUI_RESULT_INVALID_ARGUMENT;
			const auto message = ReadString(
				feedback->message, DMUI_FIELD_FEEDBACK_MAX_MESSAGE_BYTES, true);
			if (!message)
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (!call.draw)
				return DMUI_RESULT_OK;
			if (!s_rowOpen)
				return DMUI_RESULT_UNBALANCED_SCOPE;
			return Guarded([&] {
				const Translated text{ *message };
				return SettingsTable::SetFieldFeedback(s_owner, feedback->severity, text.View());
			});
		}

		DMUI_Result DMUI_CALL EndField(
			DMUI_ClientHandle a_client,
			uint32_t* a_resetPressed) noexcept
		{
			const auto call = EnterField(a_client);
			if (call.Refused())
				return call.result;
			const auto hasOut = Clear(a_resetPressed);
			s_resetPressed = false;
			const auto closed = CloseInnermostScope(Scope::kField);
			if (closed != DMUI_RESULT_OK)
				return closed;
			// The field ends either way, so a bad pointer cannot unbalance the page.
			if (!hasOut)
				return DMUI_RESULT_INVALID_ARGUMENT;
			*a_resetPressed = s_resetPressed ? 1u : 0u;
			return DMUI_RESULT_OK;
		}
	}
}
