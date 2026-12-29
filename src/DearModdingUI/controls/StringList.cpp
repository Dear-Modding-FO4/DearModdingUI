#include <DearModdingUI/controls/StringList.h>

#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/TextInput.h>
#include <DearModdingUI/controls/Tooltip.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/IconGlyphs.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <cfloat>
#include <string>
#include <unordered_map>

namespace DearModdingUI
{
	namespace
	{
		struct AddState
		{
			std::string text;
			// The text was replaced, so the input shows it.
			bool reload{};
		};

		// True when the row's remove button is pressed.
		[[nodiscard]] bool DrawItem(const char* a_item)
		{
			const auto& style = ImGui::GetStyle();
			const auto height = ImGui::GetFrameHeight();
			const auto origin = ImGui::GetCursorScreenPos();
			const auto textWidth =
				(std::max)(ImGui::GetContentRegionAvail().x - height - style.ItemSpacing.x, 1.0f);
			ImGui::PushClipRect(origin, { origin.x + textWidth, origin.y + height }, true);
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(a_item);
			ImGui::PopClipRect();
			if (ImGui::CalcTextSize(a_item).x > textWidth)
				Tooltip::Item(a_item);

			const auto pressed = DrawCompactChromeButton(
				"Remove",
				{ origin.x + textWidth + style.ItemSpacing.x, origin.y },
				{ height, height },
				PhosphorGlyph::kTrash,
				"x",
				Localization::Text("$DMUI_Controls_RemoveItem", "Remove"),
				ImGui::GetColorU32(Theme::StatusTextColor(DMUI_SEVERITY_ERROR)));
			ImGui::SetCursorScreenPos(origin);
			ImGui::Dummy({ textWidth + style.ItemSpacing.x + height, height });
			return pressed;
		}
	}

	DMUI_Result ValidateStringList(const DMUI_StringListDescriptor& a_list) noexcept
	{
		return a_list.itemCount != 0 && !a_list.items ?
			DMUI_RESULT_INVALID_ARGUMENT :
			DMUI_RESULT_OK;
	}

	DMUI_StringListResult DrawStringList(const DMUI_StringListDescriptor& a_list)
	{
		static std::unordered_map<ImGuiID, AddState> adds;
		static std::string added;

		auto result = Support::MakeSized<DMUI_StringListResult>();
		ImGui::PushID(a_list.id);
		const auto id = ImGui::GetID("Add");
		for (uint32_t index = 0; index < a_list.itemCount; ++index)
		{
			ImGui::PushID(static_cast<int>(index));
			const auto* item = a_list.items[index];
			if (DrawItem(item ? item : "") && result.event == DMUI_STRING_LIST_EVENT_NONE)
			{
				result.event = DMUI_STRING_LIST_EVENT_REMOVED;
				result.index = index;
			}
			ImGui::PopID();
		}

		auto& add = adds[id];
		StringBuffer buffer{ add.text };
		auto options = Support::MakeSized<DMUI_TextInputOptions>();
		options.hint = a_list.addHint && a_list.addHint[0] != '\0' ? a_list.addHint : nullptr;
		options.flags = DMUI_TEXT_INPUT_KEEP_FOCUS_ON_SUBMIT |
			(add.reload ? DMUI_TEXT_INPUT_RELOAD : 0u);
		add.reload = false;
		options.maxBytes = a_list.maxBytes;
		auto state = Support::MakeSized<DMUI_TextInputState>();
		ImGui::SetNextItemWidth(-FLT_MIN);
		const auto drawn = DrawTextEditor("##Add", buffer.Native(), options, state);
		ImGui::PopID();
		// The buffer is left as it was on a failure, so the next frame retries.
		if (drawn == DMUI_RESULT_OK && (state.events & DMUI_TEXT_INPUT_EVENT_SUBMITTED) != 0 &&
			buffer.Text()[0] != '\0' && result.event == DMUI_STRING_LIST_EVENT_NONE)
		{
			added = buffer.Text();
			add.text.clear();
			add.reload = true;
			result.event = DMUI_STRING_LIST_EVENT_ADDED;
			result.added = added.c_str();
		}
		return result;
	}
}
