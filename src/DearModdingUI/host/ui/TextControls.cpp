#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/Faq.h>
#include <DearModdingUI/controls/LinkRow.h>
#include <DearModdingUI/controls/TextInput.h>
#include <DearModdingUI/controls/TextRuns.h>
#include <DearModdingUI/controls/TextViewer.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/presentation/Units.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <string>
#include <vector>

// Controls that carry text of their own: views, inputs, link rows, and FAQs.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		constexpr size_t kMaxAnswerBytes{ 16384 };
	}

	DMUI_Result DMUI_CALL TextView(
		DMUI_ClientHandle a_client,
		const DMUI_TextViewDescriptor* a_view,
		DMUI_TextViewState* a_state) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto view = Support::ReadSized(a_view);
		auto state = Support::ReadSized(a_state);
		if (!view || !state)
			return DMUI_RESULT_INVALID_ARGUMENT;
		if (!ReadString(view->id, kMaxIdBytes, false))
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&] {
			const auto spans = TextRuns::SpanList::Read(view->spans, view->spanCount);
			if (!spans)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!call.draw)
			{
				// Nothing happened to the view this frame.
				state->events = 0;
				state->spanIndex = DMUI_TEXT_VIEW_NO_OFFSET;
				state->userId = 0;
				return Support::WriteSized(a_state, *state) ?
					DMUI_RESULT_OK :
					DMUI_RESULT_INVALID_ARGUMENT;
			}
			if (!Theme::FontsReady())
				return DMUI_RESULT_HOST_NOT_READY;
			view->spans = spans->View().data();
			// A view with no height of its own fills a column's cell.
			if (const auto fill = FillHeight(); view->heightUnits == 0.0f && fill > 0.0f)
				view->heightUnits = fill / UnitsToPixels(1.0f);
			const auto result = DrawTextView(a_client, *view, *state);
			if (result != DMUI_RESULT_OK)
				return result;
			return Support::WriteSized(a_state, *state) ?
				DMUI_RESULT_OK :
				DMUI_RESULT_INVALID_ARGUMENT;
		});
	}

	DMUI_Result DMUI_CALL TextInput(
		DMUI_ClientHandle a_client,
		const char* a_id,
		DMUI_TextBuffer* a_buffer,
		const DMUI_TextInputOptions* a_options,
		DMUI_TextInputState* a_state) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		// The state is rewritten whatever happens next.
		if (!Support::WriteSized(a_state, Support::MakeSized<DMUI_TextInputState>()))
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto buffer = Support::ReadSized(a_buffer);
		auto options = ReadOptions(a_options);
		if (!buffer || !options)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(a_id, kMaxIdBytes, false);
		const auto hint = ReadString(options->hint, kMaxLabelBytes, true);
		if (!id || !hint)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (!call.draw)
			return DMUI_RESULT_OK;

		return Guarded([&] {
			const Translated hintText{ *hint };
			options->hint = hint->empty() ? nullptr : hintText.CStr();
			auto state = Support::MakeSized<DMUI_TextInputState>();
			ImGui::PushID(id->data());
			const auto result = DrawTextEditor("##TextInput", *buffer, *options, state);
			ImGui::PopID();
			// The host may have grown the storage the client lent.
			a_buffer->data = buffer->data;
			a_buffer->capacity = buffer->capacity;
			(void)Support::WriteSized(a_state, state);
			return result;
		});
	}

	DMUI_Result DMUI_CALL LinkRow(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_LinkDescriptor* a_links,
		uint32_t a_count) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto id = ReadString(a_id, kMaxIdBytes, false);
		if (!id)
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&] {
			const auto links = Support::SizedList<DMUI_LinkDescriptor>::Read(a_links, a_count);
			if (!links)
				return DMUI_RESULT_INVALID_ARGUMENT;
			struct Strings
			{
				std::string label;
				std::string tooltip;
			};
			// Reserved up front so the views into it stay put.
			std::vector<Strings> strings;
			strings.reserve(a_count);
			std::vector<LinkRowEntry> entries;
			entries.reserve(a_count);
			for (const auto& link : links->View())
			{
				if ((link.action != DMUI_LINK_ACTION_COPY_TARGET &&
						link.action != DMUI_LINK_ACTION_OPEN_EXTERNAL) ||
					!link.external)
					return DMUI_RESULT_INVALID_ARGUMENT;
				const auto label = ReadString(link.label, kMaxLabelBytes, false);
				const auto tooltip = ReadString(link.tooltip, kMaxLabelBytes, true);
				const auto icon = ReadString(link.icon, kMaxIconBytes, true);
				if (!label || !tooltip || !icon)
					return DMUI_RESULT_INVALID_DESCRIPTOR;
				const auto external = Support::ReadSized(link.external);
				if (!external)
					return DMUI_RESULT_INVALID_ARGUMENT;
				ExternalOpenRequest request;
				if (link.enabled != 0)
				{
					const auto valid = ValidateExternalOpenDescriptor(&*external, request);
					if (valid != DMUI_RESULT_OK)
						return valid;
					if (link.action == DMUI_LINK_ACTION_COPY_TARGET &&
						request.targetKind == DMUI_EXTERNAL_TARGET_NONE)
						return DMUI_RESULT_INVALID_DESCRIPTOR;
				}
				const Translated labelText{ *label };
				const Translated tooltipText{ *tooltip };
				const auto& kept = strings.emplace_back(
					std::string{ labelText.View() },
					std::string{ tooltipText.View() });
				entries.push_back({
					kept.label,
					std::move(request),
					kept.tooltip,
					ResolveIcon(*icon, labelText.IconTitle()),
					link.enabled != 0,
					link.action
				});
			}
			return call.draw ? DrawLinkRow(id->data(), entries) : DMUI_RESULT_OK;
		});
	}

	DMUI_Result DMUI_CALL Faq(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_FaqEntry* a_entries,
		uint32_t a_count) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto id = ReadString(a_id, kMaxIdBytes, false);
		if (!id)
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&] {
			const auto entries = Support::SizedList<DMUI_FaqEntry>::Read(a_entries, a_count);
			if (!entries)
				return DMUI_RESULT_INVALID_ARGUMENT;
			struct Strings
			{
				std::string question;
				std::string answer;
				std::string id;
			};
			// Reserved up front so the views into it stay put.
			std::vector<Strings> strings;
			strings.reserve(a_count);
			std::vector<FaqRowEntry> rows;
			rows.reserve(a_count);
			for (const auto& entry : entries->View())
			{
				const auto entryId = ReadString(entry.id, kMaxIdBytes, false);
				const auto question = ReadString(entry.question, kMaxLabelBytes, false);
				const auto answer = ReadString(entry.answer, kMaxAnswerBytes, false);
				if (!entryId || !question || !answer)
					return DMUI_RESULT_INVALID_DESCRIPTOR;
				const Translated questionText{ *question };
				const Translated answerText{ *answer };
				const auto& kept = strings.emplace_back(
					std::string{ questionText.View() },
					std::string{ answerText.View() },
					std::string{ *entryId });
				rows.push_back({ kept.question, kept.answer, kept.id });
			}
			if (call.draw)
				DrawFaq(id->data(), rows);
			return DMUI_RESULT_OK;
		});
	}
}
