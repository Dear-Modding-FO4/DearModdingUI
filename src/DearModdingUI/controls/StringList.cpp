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
#include <climits>
#include <cstring>
#include <string>
#include <unordered_map>

namespace DearModdingUI
{
	namespace
	{
		constexpr size_t kInitialCapacity{ 64 };

		struct AddState
		{
			// Always ends in a terminator, which a growing buffer keeps.
			std::string text;
			// The text was replaced, so the input shows it.
			bool reload{};
		};

		// The text input writes into, and may grow, an AddState's own string.
		class AddBuffer
		{
		public:
			explicit AddBuffer(AddState& a_state) noexcept :
				m_state(a_state)
			{
				auto& text = m_state.text;
				if (text.empty())
					text.assign(kInitialCapacity, '\0');
				m_native = Support::MakeSized<DMUI_TextBuffer>();
				m_native.data = text.data();
				m_native.capacity = text.size();
				m_native.resize = &Resize;
				m_native.userData = &text;
			}

			[[nodiscard]] DMUI_TextBuffer& Native() noexcept { return m_native; }
			[[nodiscard]] const char* Text() const noexcept { return m_state.text.c_str(); }

			void Clear() noexcept
			{
				std::ranges::fill(m_state.text, '\0');
				m_state.reload = true;
			}

		private:
			static DMUI_Result DMUI_CALL Resize(
				void* a_userData,
				size_t a_minimumCapacity,
				char** a_data,
				size_t* a_capacity) noexcept
			{
				auto& text = *static_cast<std::string*>(a_userData);
				if (a_minimumCapacity > static_cast<size_t>(INT_MAX))
					return DMUI_RESULT_BUFFER_TOO_SMALL;
				try
				{
					if (a_minimumCapacity > text.size())
						text.resize((std::max)(a_minimumCapacity, text.size() * 2), '\0');
				}
				catch (...)
				{
					return DMUI_RESULT_RESOURCE_EXHAUSTED;
				}
				*a_data = text.data();
				*a_capacity = text.size();
				return DMUI_RESULT_OK;
			}

			AddState& m_state;
			DMUI_TextBuffer m_native{};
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
		AddBuffer buffer{ add };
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
			buffer.Clear();
			result.event = DMUI_STRING_LIST_EVENT_ADDED;
			result.added = added.c_str();
		}
		return result;
	}
}
