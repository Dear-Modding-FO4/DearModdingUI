#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/FieldRow.h>
#include <DearModdingUI/controls/Section.h>
#include <DearModdingUI/host/PageFilter.h>
#include <DearModdingUI/host/Status.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

// Hand-written rows and the sections around them.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		constexpr uint32_t kKnownFieldFlags{ DMUI_FIELD_CHANGED | DMUI_FIELD_RESTART_REQUIRED };
		constexpr uint32_t kKnownSectionFlags{
			DMUI_SECTION_HAS_COUNT | DMUI_SECTION_COLLAPSIBLE | DMUI_SECTION_COLLAPSED
		};

		// Set when a row closes, for the endField that closed it.
		thread_local bool s_resetPressed{};

		void CloseRow(uint64_t) noexcept
		{
			s_resetPressed = FieldRow::End();
		}

		void CloseSection(uint64_t) noexcept
		{
			EndSection();
		}
	}

	DMUI_Result DMUI_CALL BeginField(
		DMUI_ClientHandle a_client,
		const DMUI_FieldDescriptor* a_field,
		uint32_t* a_visible) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto hasVisible = Clear(a_visible);
		const auto field = Support::ReadSized(a_field);
		if (!hasVisible || !field || (field->flags & ~kKnownFieldFlags) != 0 ||
			(field->layout != DMUI_FIELD_LAYOUT_LABEL_VALUE &&
				field->layout != DMUI_FIELD_LAYOUT_FULL_SPAN))
			return OpenHiddenScope(Scope::kField, DMUI_RESULT_INVALID_ARGUMENT);

		const auto id = ReadString(field->id, kMaxIdBytes, false);
		const auto label = ReadString(field->label, kMaxLabelBytes, true);
		const auto help = ReadString(field->help, kMaxLabelBytes, true);
		if (!id || !label || !help ||
			(field->layout == DMUI_FIELD_LAYOUT_LABEL_VALUE && label->empty()))
			return OpenHiddenScope(Scope::kField, DMUI_RESULT_INVALID_DESCRIPTOR);
		// A row holds controls, never another row.
		if (call.draw && FieldRow::IsOpen())
			return OpenHiddenScope(Scope::kField, DMUI_RESULT_UNBALANCED_SCOPE);

		return GuardedBegin(Scope::kField, [&] {
			const Translated labelText{ *label };
			const Translated helpText{ *help };
			const auto changed = (field->flags & DMUI_FIELD_CHANGED) != 0;
			const auto fate =
				JudgeRow(call, { *id, labelText.View(), helpText.View(), {}, changed });
			if (fate == RowFate::kHide)
				return OpenHiddenScope(Scope::kField);
			// On a filtered page a row brings the headers of its sections.
			if (call.probe)
				FlushSectionHeaders();
			if (fate == RowFate::kReveal)
				ImGui::SetScrollHereY(0.5f);
			if (!FieldRow::Begin({
					.id = id->data(),
					.label = labelText.CStr(),
					.help = helpText.CStr(),
					.layout = field->layout == DMUI_FIELD_LAYOUT_FULL_SPAN ?
						FieldRow::Layout::kFullSpan :
						FieldRow::Layout::kLabelValue,
					.changed = changed,
					.restartRequired = (field->flags & DMUI_FIELD_RESTART_REQUIRED) != 0,
					.highlight = fate == RowFate::kReveal || PageFilter::IsHighlighted(*id)
				}))
				return OpenHiddenScope(Scope::kField);
			const auto opened = OpenRowScope(&CloseRow);
			*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
			return opened;
		});
	}

	DMUI_Result DMUI_CALL SetFieldFeedback(
		DMUI_ClientHandle a_client,
		const DMUI_FieldFeedback* a_feedback) noexcept
	{
		const auto call = Enter(a_client);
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
		if (!FieldRow::IsOpen())
			return DMUI_RESULT_UNBALANCED_SCOPE;
		return Guarded([&] {
			const Translated text{ *message };
			FieldRow::SetFeedback(feedback->severity, text.View());
			return DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL EndField(
		DMUI_ClientHandle a_client,
		uint32_t* a_resetPressed) noexcept
	{
		const auto call = Enter(a_client);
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

	DMUI_Result DMUI_CALL BeginSection(
		DMUI_ClientHandle a_client,
		const DMUI_SectionDescriptor* a_section,
		uint32_t* a_visible) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto hasVisible = Clear(a_visible);
		const auto section = Support::ReadSized(a_section);
		if (!hasVisible || !section || (section->flags & ~kKnownSectionFlags) != 0)
			return OpenHiddenScope(Scope::kSection, DMUI_RESULT_INVALID_ARGUMENT);
		const auto id = ReadString(section->id, kMaxIdBytes, false);
		const auto title = ReadString(section->title, kMaxLabelBytes, true);
		const auto icon = ReadString(section->icon, kMaxIconBytes, true);
		if (!id || !title || !icon)
			return OpenHiddenScope(Scope::kSection, DMUI_RESULT_INVALID_DESCRIPTOR);
		if (!call.draw && !call.probe)
			return OpenHiddenScope(Scope::kSection);
		// A section holds rows, so it cannot start inside one.
		if (call.draw && FieldRow::IsOpen())
			return OpenHiddenScope(Scope::kSection, DMUI_RESULT_UNBALANCED_SCOPE);

		return GuardedBegin(Scope::kSection, [&] {
			const Translated titleText{ *title };
			SectionSpec spec;
			spec.id = id->data();
			spec.title = titleText.CStr();
			// An untitled section gets an icon only when it names one.
			if (!title->empty() || !icon->empty())
				spec.glyph = ResolveIcon(*icon, titleText.IconTitle());
			if ((section->flags & DMUI_SECTION_HAS_COUNT) != 0)
				spec.count = section->count;
			spec.collapsible = (section->flags & DMUI_SECTION_COLLAPSIBLE) != 0;
			spec.startCollapsed = (section->flags & DMUI_SECTION_COLLAPSED) != 0;
			// A probed section reports visible, so the page reaches the rows in it.
			DMUI_Result opened{};
			bool* open{};
			if (call.probe && IsFiltering())
			{
				BeginSectionDeferred(spec);
				opened = OpenScope(Scope::kSection, &CloseSection);
			}
			else if (call.probe)
				opened = OpenProbeScope(Scope::kSection, &CloseSection, ProbeSection(spec));
			else if (DearModdingUI::BeginSection(spec, &open))
				opened = OpenScope(Scope::kSection, &CloseSection);
			else if (IsRevealing())
				opened = OpenProbeScope(Scope::kSection, &CloseSection, open);
			else
				return OpenHiddenScope(Scope::kSection, DMUI_RESULT_OK, &CloseSection);
			*a_visible = opened == DMUI_RESULT_OK ? 1u : 0u;
			return opened;
		});
	}
}
