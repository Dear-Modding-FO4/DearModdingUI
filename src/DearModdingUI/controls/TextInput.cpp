#include <DearModdingUI/controls/TextInput.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/TextRuns.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/host/RenderExecution.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace ImStb
{
#include <imgui/imstb_textedit.h>
}

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cstring>
#include <new>
#include <optional>
#include <span>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		struct InputSnapshot
		{
			std::vector<char> text;
			ImStb::STB_TexteditState stb{};
			ImVec2 scroll{};
			int textLength{};
			int bufferCapacity{};
			float cursorAnimation{};
			bool cursorFollow{};
			bool cursorCenterY{};
			bool selectedAllMouseLock{};
			bool editedBefore{};
			bool editedThisFrame{};
			bool wantReloadUserBuffer{};
			ImS8 lastMoveDirection{};
			int reloadSelectionStart{};
			int reloadSelectionEnd{};
			bool captured{};
		};

		struct InputCall
		{
			DMUI_TextBuffer& buffer;
			char* originalData{};
			size_t originalCapacity{};
			size_t originalLength{};
			size_t maxBytes{};
			std::vector<char> original;
			InputSnapshot snapshot;
			ImGuiID id{};
			char* deactivatedText{};
			size_t deactivatedTextSize{};
			DMUI_Result failure{ DMUI_RESULT_OK };
			uint32_t keyEvents{};
			bool activeEditedBefore{};
			bool activeEditedThisFrame{};
			bool anyEditedThisFrame{};
			ImGuiDeactivatedItemData deactivatedItem{};
		};

		[[nodiscard]] bool CaptureState(
			InputCall& a_call,
			ImGuiInputTextState& a_state) noexcept
		{
			if (a_call.snapshot.captured)
				return true;
			if (a_state.ID != a_call.id || a_state.TextLen < 0 ||
				!a_state.Stb || !a_state.TextA.Data)
				return false;
			const auto length = static_cast<size_t>(a_state.TextLen);
			if (length + 1 > a_call.snapshot.text.size() ||
				length + 1 > static_cast<size_t>(a_state.TextA.Size))
				return false;

			std::memcpy(
				a_call.snapshot.text.data(),
				a_state.TextA.Data,
				length + 1);
			a_call.snapshot.stb = *a_state.Stb;
			a_call.snapshot.scroll = a_state.Scroll;
			a_call.snapshot.textLength = a_state.TextLen;
			a_call.snapshot.bufferCapacity = a_state.BufCapacity;
			a_call.snapshot.cursorAnimation = a_state.CursorAnim;
			a_call.snapshot.cursorFollow = a_state.CursorFollow;
			a_call.snapshot.cursorCenterY = a_state.CursorCenterY;
			a_call.snapshot.selectedAllMouseLock =
				a_state.SelectedAllMouseLock;
			a_call.snapshot.editedBefore = a_state.EditedBefore;
			a_call.snapshot.editedThisFrame = a_state.EditedThisFrame;
			a_call.snapshot.wantReloadUserBuffer =
				a_state.WantReloadUserBuf;
			a_call.snapshot.lastMoveDirection =
				a_state.LastMoveDirectionLR;
			a_call.snapshot.reloadSelectionStart =
				a_state.ReloadSelectionStart;
			a_call.snapshot.reloadSelectionEnd =
				a_state.ReloadSelectionEnd;
			a_call.snapshot.captured = true;
			return true;
		}

		void RestoreState(InputCall& a_call) noexcept
		{
			auto* state = ImGui::GetInputTextState(a_call.id);
			if (state && a_call.snapshot.captured && state->Stb &&
				state->TextA.Data &&
				static_cast<size_t>(a_call.snapshot.textLength) + 1 <=
					static_cast<size_t>(state->TextA.Size))
			{
				std::memcpy(
					state->TextA.Data,
					a_call.snapshot.text.data(),
					static_cast<size_t>(a_call.snapshot.textLength) + 1);
				*state->Stb = a_call.snapshot.stb;
				state->TextLen = a_call.snapshot.textLength;
				state->TextSrc = state->TextA.Data;
				state->BufCapacity = a_call.snapshot.bufferCapacity;
				state->Scroll = a_call.snapshot.scroll;
				state->CursorAnim = a_call.snapshot.cursorAnimation;
				state->CursorFollow = a_call.snapshot.cursorFollow;
				state->CursorCenterY = a_call.snapshot.cursorCenterY;
				state->SelectedAllMouseLock =
					a_call.snapshot.selectedAllMouseLock;
				state->EditedBefore = a_call.snapshot.editedBefore;
				state->EditedThisFrame = a_call.snapshot.editedThisFrame;
				state->WantReloadUserBuf =
					a_call.snapshot.wantReloadUserBuffer;
				state->LastMoveDirectionLR =
					a_call.snapshot.lastMoveDirection;
				state->ReloadSelectionStart =
					a_call.snapshot.reloadSelectionStart;
				state->ReloadSelectionEnd =
					a_call.snapshot.reloadSelectionEnd;
			}

			if (a_call.deactivatedText &&
				a_call.originalLength + 1 <=
					a_call.deactivatedTextSize)
			{
				std::memcpy(
					a_call.deactivatedText,
					a_call.original.data(),
					a_call.originalLength + 1);
			}

			std::memcpy(
				a_call.originalData,
				a_call.original.data(),
				a_call.originalLength + 1);
		}

		void RejectResize(
			InputCall& a_call,
			ImGuiInputTextCallbackData& a_data,
			DMUI_Result a_result) noexcept
		{
			a_call.failure = a_result;
			RestoreState(a_call);
			a_data.Buf = a_call.originalData;
			a_data.BufSize = static_cast<int>(a_call.originalCapacity);
			a_data.BufTextLen = static_cast<int>(a_call.originalLength);
		}

		int InputCallback(ImGuiInputTextCallbackData* a_data) noexcept
		{
			auto& call = *static_cast<InputCall*>(a_data->UserData);
			if (a_data->EventFlag == ImGuiInputTextFlags_CallbackHistory)
			{
				call.keyEvents |= a_data->EventKey == ImGuiKey_UpArrow ?
					DMUI_TEXT_INPUT_EVENT_HISTORY_PREVIOUS :
					DMUI_TEXT_INPUT_EVENT_HISTORY_NEXT;
				return 0;
			}
			if (a_data->EventFlag == ImGuiInputTextFlags_CallbackCompletion)
			{
				call.keyEvents |= DMUI_TEXT_INPUT_EVENT_COMPLETION;
				return 0;
			}
			if (a_data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
			{
				// A paste past the limit keeps what fits, cut at a character.
				if (call.maxBytes != 0 &&
					static_cast<size_t>(a_data->BufTextLen) > call.maxBytes)
				{
					const auto* kept = ImTextFindValidUtf8CodepointEnd(
						a_data->Buf,
						a_data->Buf + a_data->BufTextLen,
						a_data->Buf + call.maxBytes);
					const auto keptLength = static_cast<int>(kept - a_data->Buf);
					a_data->DeleteChars(keptLength, a_data->BufTextLen - keptLength);
				}
				return 0;
			}
			if (a_data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
			{
				auto* state = ImGui::GetInputTextState(call.id);
				if (!state || !CaptureState(call, *state))
				{
					call.failure = DMUI_RESULT_RESOURCE_EXHAUSTED;
					return 1;
				}
				return 0;
			}

			if (a_data->EventFlag != ImGuiInputTextFlags_CallbackResize)
				return 0;
			if (call.failure != DMUI_RESULT_OK)
			{
				RejectResize(call, *a_data, call.failure);
				return 0;
			}

			const auto minimumCapacity =
				static_cast<size_t>(a_data->BufSize);
			if (minimumCapacity == 0 ||
				minimumCapacity > static_cast<size_t>(INT_MAX))
			{
				RejectResize(
					call,
					*a_data,
					DMUI_RESULT_BUFFER_TOO_SMALL);
				return 0;
			}
			if (minimumCapacity <= call.buffer.capacity)
			{
				a_data->Buf = call.buffer.data;
				a_data->BufSize =
					static_cast<int>(call.buffer.capacity);
				return 0;
			}

			char* resizedData = call.buffer.data;
			size_t resizedCapacity = call.buffer.capacity;
			DMUI_Result result{};
			{
				const RenderExecution::ClientGuard guard{
					DMUI_INVALID_CLIENT_HANDLE,
					false
				};
				result = call.buffer.resize(
					call.buffer.userData,
					minimumCapacity,
					&resizedData,
					&resizedCapacity);
			}
			if (result != DMUI_RESULT_OK)
			{
				RejectResize(call, *a_data, result);
				return 0;
			}
			if (!resizedData || resizedCapacity < minimumCapacity ||
				resizedCapacity > static_cast<size_t>(INT_MAX) ||
				std::memcmp(
					resizedData,
					call.original.data(),
					call.originalLength + 1) != 0)
			{
				RejectResize(
					call,
					*a_data,
					DMUI_RESULT_CALLBACK_FAILED);
				return 0;
			}

			call.buffer.data = resizedData;
			call.buffer.capacity = resizedCapacity;
			a_data->Buf = resizedData;
			a_data->BufSize = static_cast<int>(resizedCapacity);
			return 0;
		}

		struct InputOutcome
		{
			bool returned{};
			uint32_t keyEvents{};
		};

		struct InputShape
		{
			// Null for none; a multi-line input has no hint.
			const char* hint{};
			uint32_t lines{};
			size_t maxBytes{};
		};

		[[nodiscard]] DMUI_Result DrawTextInputImpl(
			const char* a_label,
			const InputShape& a_shape,
			DMUI_TextBuffer& a_buffer,
			ImGuiInputTextFlags a_flags,
			InputOutcome& a_outcome)
		{
			a_outcome = {};
			if (!a_label)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!a_buffer.data || a_buffer.capacity == 0 ||
				a_buffer.capacity > static_cast<size_t>(INT_MAX))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!ImGui::GetCurrentContext())
				return DMUI_RESULT_HOST_NOT_READY;

			const auto* terminator = static_cast<const char*>(
				std::memchr(a_buffer.data, '\0', a_buffer.capacity));
			if (!terminator)
				return DMUI_RESULT_INVALID_ARGUMENT;
			const auto length =
				static_cast<size_t>(terminator - a_buffer.data);

			auto& context = *ImGui::GetCurrentContext();
			const auto id = ImGui::GetID(a_label);
			auto* state = ImGui::GetInputTextState(id);
			const auto stateLength =
				state && state->TextLen >= 0 ?
					static_cast<size_t>(state->TextLen) :
					0;
			const auto snapshotCapacity =
				(std::max)(length, stateLength) + 1;
			InputCall call{
				.buffer = a_buffer,
				.originalData = a_buffer.data,
				.originalCapacity = a_buffer.capacity,
				.originalLength = length,
				.maxBytes = a_shape.maxBytes,
				.original = std::vector<char>{
					a_buffer.data,
					a_buffer.data + length + 1
				},
				.snapshot = {
					.text = std::vector<char>(snapshotCapacity)
				},
				.id = id,
				.deactivatedText =
					context.InputTextDeactivatedState.ID == id ?
						context.InputTextDeactivatedState.TextA.Data :
						nullptr,
				.deactivatedTextSize =
					context.InputTextDeactivatedState.ID == id ?
						static_cast<size_t>(
							context.InputTextDeactivatedState.TextA.Size) :
						0,
				.activeEditedBefore =
					context.ActiveIdHasBeenEditedBefore,
				.activeEditedThisFrame =
					context.ActiveIdHasBeenEditedThisFrame,
				.anyEditedThisFrame =
					context.AnyIdHasBeenEditedThisFrame,
				.deactivatedItem = context.DeactivatedItemData
			};
			// Read-only fields never resize, and ImGui leaves their edit buffer unfilled.
			if (state && !(a_flags & ImGuiInputTextFlags_ReadOnly) &&
				!CaptureState(call, *state))
				return DMUI_RESULT_INVALID_ARGUMENT;

			auto flags = a_flags;
			if (a_buffer.resize)
			{
				flags |=
					ImGuiInputTextFlags_CallbackResize |
					ImGuiInputTextFlags_CallbackCharFilter;
			}
			if (a_shape.maxBytes != 0)
				flags |= ImGuiInputTextFlags_CallbackEdit;
			constexpr ImGuiInputTextFlags callbackFlags =
				ImGuiInputTextFlags_CallbackResize |
				ImGuiInputTextFlags_CallbackHistory |
				ImGuiInputTextFlags_CallbackCompletion |
				ImGuiInputTextFlags_CallbackEdit;
			const auto callback =
				(flags & callbackFlags) != 0 ? InputCallback : nullptr;
			void* const userData = callback ? &call : nullptr;

			const auto changed = a_shape.lines > 1 ?
				ImGui::InputTextMultiline(
					a_label,
					a_buffer.data,
					a_buffer.capacity,
					{
						0.0f,
						static_cast<float>(a_shape.lines) * ImGui::GetTextLineHeight() +
							ImGui::GetStyle().FramePadding.y * 2.0f
					},
					flags,
					callback,
					userData) :
				ImGui::InputTextWithHint(
					a_label,
					a_shape.hint ? a_shape.hint : "",
					a_buffer.data,
					a_buffer.capacity,
					flags,
					callback,
					userData);
			if (call.failure != DMUI_RESULT_OK)
			{
				RestoreState(call);
				a_buffer.data = call.originalData;
				a_buffer.capacity = call.originalCapacity;
				context.LastItemData.StatusFlags &=
					~(ImGuiItemStatusFlags_Edited |
						ImGuiItemStatusFlags_EditedInternal);
				context.AnyIdHasBeenEditedThisFrame =
					call.anyEditedThisFrame;
				context.DeactivatedItemData = call.deactivatedItem;
				if (context.ActiveId == id)
				{
					context.ActiveIdHasBeenEditedBefore =
						call.activeEditedBefore;
					context.ActiveIdHasBeenEditedThisFrame =
						call.activeEditedThisFrame;
				}
				return call.failure;
			}

			a_outcome = { changed, call.keyEvents };
			return DMUI_RESULT_OK;
		}

		constexpr uint32_t kKnownFlags{
			DMUI_TEXT_INPUT_HISTORY_KEYS |
			DMUI_TEXT_INPUT_COMPLETION_KEY |
			DMUI_TEXT_INPUT_CAPTURE_CANCEL |
			DMUI_TEXT_INPUT_KEEP_FOCUS_ON_SUBMIT |
			DMUI_TEXT_INPUT_REQUEST_FOCUS |
			DMUI_TEXT_INPUT_RELOAD
		};
		constexpr uint32_t kSingleLineFlags{
			DMUI_TEXT_INPUT_HISTORY_KEYS | DMUI_TEXT_INPUT_COMPLETION_KEY
		};

		struct StyledText
		{
			std::optional<TextRuns::SpanList> spans;
			DMUI_Result failure{ DMUI_RESULT_OK };
		};

		[[nodiscard]] StyledText RequestSpans(
			const DMUI_TextInputOptions& a_options,
			const char* a_text,
			size_t a_length)
		{
			StyledText styled;
			const DMUI_TextSpan* spans{};
			uint32_t count{};
			{
				const RenderExecution::ClientGuard guard{ DMUI_INVALID_CLIENT_HANDLE, false };
				styled.failure = a_options.styleSpans(
					a_options.styleUserData, a_text, a_length, &spans, &count);
			}
			if (styled.failure != DMUI_RESULT_OK)
				return styled;
			styled.spans = TextRuns::SpanList::Read(spans, count);
			if (!styled.spans ||
				TextRuns::Validate(
					TextRuns::Consumer::kTextField,
					{ a_text, a_length },
					styled.spans->View()) != DMUI_RESULT_OK)
			{
				styled.spans.reset();
				styled.failure = DMUI_RESULT_INVALID_ARGUMENT;
			}
			return styled;
		}

		// The input drew its text invisibly; this draws it where the input did.
		void DrawStyledText(
			ImGuiID a_id,
			const char* a_text,
			size_t a_length,
			std::span<const DMUI_TextSpan> a_spans)
		{
			if (ImGui::GetCurrentWindow()->SkipItems)
				return;
			const auto min = ImGui::GetItemRectMin();
			const auto max = ImGui::GetItemRectMax();
			const auto* state = ImGui::GetInputTextState(a_id);
			const auto scroll =
				state && ImGui::GetCurrentContext()->ActiveId == a_id ? state->Scroll.x : 0.0f;
			const auto padding = ImGui::GetStyle().FramePadding;
			std::vector<TextRuns::Run> runs;
			TextRuns::AppendRuns(
				TextRuns::Consumer::kTextField,
				a_text,
				a_spans,
				0,
				a_length,
				0.0f,
				TextRuns::Resolve(TextRuns::Consumer::kTextField, nullptr),
				runs);
			TextRuns::Paint(
				*ImGui::GetWindowDrawList(),
				{ min.x + padding.x - scroll, min.y + padding.y },
				ImGui::GetFontSize(),
				runs,
				{},
				{ min.x, min.y, max.x, max.y });
		}

		[[nodiscard]] DMUI_Result DrawTextEditorImpl(
			const char* a_label,
			DMUI_TextBuffer& a_buffer,
			const DMUI_TextInputOptions& a_options,
			DMUI_TextInputState& a_state)
		{
			a_state = Support::MakeSized<DMUI_TextInputState>();
			const auto has = [&a_options](uint32_t a_flag) {
				return (a_options.flags & a_flag) != 0;
			};
			const auto multiline = a_options.lines > 1;
			if (!a_label || (a_options.flags & ~kKnownFlags) != 0 ||
				(multiline &&
					((a_options.flags & kSingleLineFlags) != 0 || a_options.styleSpans)))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!a_buffer.data || a_buffer.capacity == 0 ||
				a_buffer.capacity > static_cast<size_t>(INT_MAX) ||
				!std::memchr(a_buffer.data, '\0', a_buffer.capacity))
				return DMUI_RESULT_INVALID_ARGUMENT;
			// A cursor past the end is clamped later; one inside a character is not.
			if (const auto length = ::strnlen(a_buffer.data, a_buffer.capacity);
				has(DMUI_TEXT_INPUT_RELOAD) && a_options.cursor < length &&
				!TextRuns::IsUtf8Boundary(a_buffer.data, length, a_options.cursor))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!ImGui::GetCurrentContext())
				return DMUI_RESULT_HOST_NOT_READY;

			auto& context = *ImGui::GetCurrentContext();
			const auto id = ImGui::GetID(a_label);
			const auto wasActive = context.ActiveId == id;
			if (has(DMUI_TEXT_INPUT_REQUEST_FOCUS) && !wasActive)
				ImGui::SetKeyboardFocusHere();
			if (has(DMUI_TEXT_INPUT_RELOAD) && wasActive)
			{
				if (auto* const state = ImGui::GetInputTextState(id))
				{
					// ImGui reloads before applying keys, so typing lands at the new cursor.
					const auto cursor = static_cast<int>(
						(std::min)(a_options.cursor, static_cast<size_t>(INT_MAX)));
					state->WantReloadUserBuf = true;
					state->ReloadSelectionStart = cursor;
					state->ReloadSelectionEnd = cursor;
				}
			}

			uint32_t events{};
			if (has(DMUI_TEXT_INPUT_CAPTURE_CANCEL) && wasActive &&
				ImGui::IsKeyPressed(ImGuiKey_Escape, false))
			{
				events |= DMUI_TEXT_INPUT_EVENT_CANCELED;
				// The host would otherwise clear the active field after this frame.
				(void)ConsumeMenuEscapeTarget(MenuEscapeTarget::kInteraction);
				// InputText would otherwise revert or deactivate.
				HoldEscapePress();
			}

			ImGuiInputTextFlags flags = multiline ?
				ImGuiInputTextFlags_None :
				ImGuiInputTextFlags_EnterReturnsTrue;
			if (has(DMUI_TEXT_INPUT_HISTORY_KEYS))
				flags |= ImGuiInputTextFlags_CallbackHistory;
			if (has(DMUI_TEXT_INPUT_COMPLETION_KEY))
				flags |= ImGuiInputTextFlags_CallbackCompletion;

			// The setting is process-wide, so it must be restored even when drawing throws.
			struct KeepActiveScope
			{
				bool& value;
				bool saved;
				~KeepActiveScope() { value = saved; }
			};
			auto& io = ImGui::GetIO();
			const KeepActiveScope keepActive{
				io.ConfigInputTextEnterKeepActive,
				io.ConfigInputTextEnterKeepActive
			};
			io.ConfigInputTextEnterKeepActive = has(DMUI_TEXT_INPUT_KEEP_FOCUS_ON_SUBMIT);

			const InputShape shape{ a_options.hint, a_options.lines, a_options.maxBytes };
			const auto styled = a_options.styleSpans != nullptr;
			InputOutcome outcome;
			StyledText style;
			{
				std::optional<Theme::FontGuard> font;
				if (styled)
				{
					font.emplace(Theme::FontRole::kMonospace);
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{});
				}
				const auto result = DrawTextInputImpl(a_label, shape, a_buffer, flags, outcome);
				if (styled)
					ImGui::PopStyleColor();
				if (result != DMUI_RESULT_OK)
					return result;

				events |= outcome.keyEvents;
				if (outcome.returned && !multiline)
					events |= DMUI_TEXT_INPUT_EVENT_SUBMITTED;
				if (ImGui::IsItemEdited())
					events |= DMUI_TEXT_INPUT_EVENT_EDITED;
				if (ImGui::IsItemDeactivated())
					events |= DMUI_TEXT_INPUT_EVENT_FOCUS_LOST;

				if (styled)
				{
					const auto length = std::strlen(a_buffer.data);
					style = RequestSpans(a_options, a_buffer.data, length);
					DrawStyledText(
						id,
						a_buffer.data,
						length,
						style.spans ? style.spans->View() : std::span<const DMUI_TextSpan>{});
				}
			}
			a_state.events = events;
			if (context.ActiveId != id)
				return style.failure;

			// Owning Tab keeps keyboard tabbing from leaving the field on the next press.
			if (has(DMUI_TEXT_INPUT_COMPLETION_KEY))
				ImGui::SetKeyOwner(ImGuiKey_Tab, id);
			a_state.active = 1u;
			if (const auto* state = ImGui::GetInputTextState(id); state && state->Stb)
			{
				const auto& stb = *state->Stb;
				// stb leaves stale equal bounds when nothing is selected.
				const auto selected = stb.select_start != stb.select_end;
				const auto first = selected ? (std::min)(stb.select_start, stb.select_end) : stb.cursor;
				const auto last = selected ? (std::max)(stb.select_start, stb.select_end) : stb.cursor;
				a_state.cursor = static_cast<size_t>(stb.cursor);
				a_state.selectionStart = static_cast<size_t>(first);
				a_state.selectionEnd = static_cast<size_t>(last);
			}
			if (context.PlatformImeData.WantVisible)
			{
				// InputText reports the IME anchor one pixel left of the caret.
				const auto& ime = context.PlatformImeData;
				a_state.caretPosition = { ime.InputPos.x + 1.0f, ime.InputPos.y };
				a_state.lineHeight = ime.InputLineHeight;
			}
			return style.failure;
		}

		[[nodiscard]] bool HasText(const DMUI_TextBuffer& a_buffer) noexcept
		{
			return a_buffer.data && a_buffer.capacity != 0 && a_buffer.data[0] != '\0';
		}

		// Adds no item to the layout and leaves the input as the last item.
		[[nodiscard]] bool DrawClearButton(ImGuiID a_input, const ImRect& a_bounds) noexcept
		{
			auto& context = *ImGui::GetCurrentContext();
			const auto input = context.LastItemData;
			const auto id = ImHashStr("Clear", 0, a_input);
			auto pressed = false;
			if (ImGui::ItemAdd(a_bounds, id, nullptr, ImGuiItemFlags_NoNav))
			{
				auto hovered = false;
				auto held = false;
				pressed = ImGui::ButtonBehavior(a_bounds, id, &hovered, &held);
				if (hovered)
					ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
				DrawChromeButtonFace(
					id,
					a_bounds,
					PhosphorGlyph::kX,
					"x",
					ImGui::GetColorU32(ImGuiCol_Text),
					hovered,
					held,
					ImGui::GetFontSize() * 0.8f);
			}
			context.LastItemData = input;
			return pressed;
		}

		// Runs the input inside the search look; true when the text was cleared.
		template <class DrawInput>
		[[nodiscard]] bool DrawInSearchFrame(
			const char* a_label,
			DMUI_TextBuffer& a_buffer,
			DrawInput&& a_draw)
		{
			auto& context = *ImGui::GetCurrentContext();
			const auto& style = ImGui::GetStyle();
			const auto iconSize = Theme::kSearchIconSize * Theme::SearchScale();
			const ImVec2 padding{
				style.FramePadding.x + iconSize + style.ItemInnerSpacing.x, style.FramePadding.y
			};
			const auto id = a_label ? ImGui::GetID(a_label) : 0;

			// Honor a caller width like every other item; default to full width.
			if ((context.NextItemData.HasFlags & ImGuiNextItemDataFlags_HasWidth) == 0)
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
			const auto origin = ImGui::GetCursorScreenPos();
			const auto right = origin.x + ImGui::CalcItemWidth();
			const auto height = ImGui::GetFrameHeight();
			const ImRect clear{ { right - height, origin.y }, { right, origin.y + height } };
			// Only this spot, because an overlapped item drops a click on first contact.
			if (HasText(a_buffer) && ImGui::IsMouseHoveringRect(clear.Min, clear.Max))
				ImGui::SetNextItemAllowOverlap();
			{
				struct PaddingScope
				{
					explicit PaddingScope(const ImVec2& a_padding) noexcept
					{
						ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, a_padding);
					}
					~PaddingScope() { ImGui::PopStyleVar(); }
				} scope{ padding };
				a_draw();
			}
			const ImRect frame{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
			if (id == 0 || ImGui::GetItemID() != id || !ImGui::IsItemVisible())
				return false;
			DrawSearchIcon(
				ImGui::GetWindowDrawList(),
				{ { frame.Min.x + style.FramePadding.x, frame.Min.y },
					{ frame.Min.x + style.FramePadding.x + iconSize, frame.Max.y } },
				iconSize,
				IconColor(ImGui::GetColorU32(ImGuiCol_Text), Theme::kSearchIconAlpha));
			if (!HasText(a_buffer) || !DrawClearButton(id, clear))
				return false;
			a_buffer.data[0] = '\0';
			// The click took focus from the field; the next frame gives it back.
			context.NavNextActivateId = id;
			context.NavNextActivateFlags = ImGuiActivateFlags_PreferInput;
			return true;
		}

		constexpr size_t kStringSlack{ 63 };

		DMUI_Result DMUI_CALL ResizeString(
			void* a_userData,
			size_t a_minimumCapacity,
			char** a_data,
			size_t* a_capacity) noexcept
		{
			auto& text = *static_cast<std::string*>(a_userData);
			// ImGui indexes the buffer with int.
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
	}

	StringBuffer::StringBuffer(std::string& a_text) :
		m_text(a_text)
	{
		// The capacity counts a terminator, which a string's size does not.
		if (!a_text.contains('\0'))
			a_text.resize(a_text.size() + kStringSlack + 1, '\0');
		m_native = Support::MakeSized<DMUI_TextBuffer>();
		m_native.data = a_text.data();
		m_native.capacity = a_text.size();
		m_native.resize = &ResizeString;
		m_native.userData = &a_text;
	}

	DMUI_Result DrawSearchField(
		const char* a_label,
		const char* a_hint,
		DMUI_TextBuffer& a_buffer,
		bool& a_changed) noexcept
	{
		a_changed = false;
		if (!ImGui::GetCurrentContext())
			return DMUI_RESULT_HOST_NOT_READY;
		// The press clears the text, so the host must leave the field active.
		if (a_label && ImGui::GetCurrentContext()->ActiveId == ImGui::GetID(a_label) &&
			HasText(a_buffer) && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
			(void)ConsumeMenuEscapeTarget(MenuEscapeTarget::kInteraction);
		DMUI_Result result{};
		const auto cleared = DrawInSearchFrame(a_label, a_buffer, [&]() noexcept {
			try
			{
				InputOutcome outcome;
				result = DrawTextInputImpl(
					a_label, { .hint = a_hint }, a_buffer, ImGuiInputTextFlags_EscapeClearsAll, outcome);
				a_changed = outcome.returned;
			}
			catch (const std::bad_alloc&)
			{
				result = DMUI_RESULT_RESOURCE_EXHAUSTED;
			}
		});
		a_changed = a_changed || (cleared && result == DMUI_RESULT_OK);
		return result;
	}

	DMUI_Result DrawTextEditor(
		const char* a_label,
		DMUI_TextBuffer& a_buffer,
		const DMUI_TextInputOptions& a_options,
		DMUI_TextInputState& a_state) noexcept
	{
		try
		{
			if (a_options.style != DMUI_TEXT_INPUT_STYLE_SEARCH || !ImGui::GetCurrentContext())
				return DrawTextEditorImpl(a_label, a_buffer, a_options, a_state);
			DMUI_Result result{};
			const auto cleared = DrawInSearchFrame(
				a_label,
				a_buffer,
				[&] { result = DrawTextEditorImpl(a_label, a_buffer, a_options, a_state); });
			if (cleared && result == DMUI_RESULT_OK)
				a_state.events |= DMUI_TEXT_INPUT_EVENT_EDITED;
			return result;
		}
		catch (const std::bad_alloc&)
		{
			a_state = Support::MakeSized<DMUI_TextInputState>();
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}
}
