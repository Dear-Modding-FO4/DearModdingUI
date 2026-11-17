#include "../Harness.h"
#include "../support/ImGuiTestContext.h"

#include <DearModdingUI/controls/TextInput.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	namespace Support = DearModdingUI::Support;

	namespace
	{
		constexpr ImVec2 kFieldPosition{ 20.0f, 20.0f };

		class EditorHarness
		{
		public:
			explicit EditorHarness(std::string_view a_text) :
				m_storage(256, '\0')
			{
				Assign(a_text);
			}

			void Assign(std::string_view a_text)
			{
				std::ranges::fill(m_storage, '\0');
				std::memcpy(m_storage.data(), a_text.data(), a_text.size());
			}

			[[nodiscard]] std::string Text() const
			{
				return m_storage.data();
			}

			DMUI_TextInputState Frame(DMUI_TextInputFlags a_flags, size_t a_cursor = 0)
			{
				m_imgui.BeginWindow(
					"##TextEditor",
					{ 0.0f, 0.0f },
					{ 640.0f, 240.0f },
					ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings,
					ImGuiCond_Always);
				ImGui::SetCursorScreenPos(kFieldPosition);
				ImGui::SetNextItemWidth(400.0f);
				auto buffer = Support::MakeSized<DMUI_TextBuffer>();
				buffer.data = m_storage.data();
				buffer.capacity = m_storage.size();
				auto options = Support::MakeSized<DMUI_TextInputOptions>();
				options.flags = a_flags;
				options.cursor = a_cursor;
				auto state = Support::MakeSized<DMUI_TextInputState>();
				m_result = DrawTextEditor("Console", buffer, options, state);
				m_imgui.EndWindow(true);
				return state;
			}

			[[nodiscard]] DMUI_Result Result() const noexcept { return m_result; }

		private:
			support::ImGuiTestContext m_imgui;
			std::vector<char> m_storage;
			DMUI_Result m_result{ DMUI_RESULT_OK };
		};

		[[nodiscard]] bool Has(const DMUI_TextInputState& a_state, uint32_t a_event) noexcept
		{
			return (a_state.events & a_event) != 0;
		}

		[[nodiscard]] DMUI_TextInputState Focus(EditorHarness& a_editor, DMUI_TextInputFlags a_flags)
		{
			(void)a_editor.Frame(a_flags | DMUI_TEXT_INPUT_REQUEST_FOCUS);
			(void)a_editor.Frame(a_flags | DMUI_TEXT_INPUT_REQUEST_FOCUS);
			return a_editor.Frame(a_flags);
		}
	}

	void run_text_editor_checks(Runner& runner)
	{
		runner.test("text editor reload applies client text before typed input", [] {
			EditorHarness editor{ "abc" };
			(void)Focus(editor, 0);
			editor.Assign("hello world");
			ImGui::GetIO().AddInputCharactersUTF8("X");
			const auto reloaded = editor.Frame(DMUI_TEXT_INPUT_RELOAD, 5);
			require(editor.Result() == DMUI_RESULT_OK && editor.Text() == "helloX world",
				"reload did not precede this frame's typed input");
			require(Has(reloaded, DMUI_TEXT_INPUT_EVENT_EDITED) &&
					reloaded.cursor == 6 && reloaded.selectionStart == 6 &&
					reloaded.selectionEnd == 6,
				"reload did not report the edit or the placed cursor");

			editor.Assign("\xC3\xA9");
			(void)editor.Frame(DMUI_TEXT_INPUT_RELOAD, 1);
			require(editor.Result() == DMUI_RESULT_INVALID_ARGUMENT,
				"reload accepted a cursor inside a UTF-8 sequence");
		});
	}
}
