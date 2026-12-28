#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/FieldRow.h>
#include <DearModdingUI/controls/Numeric.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/FieldRegistry.h>
#include <Support/KeyCatalog.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <cstring>
#include <string_view>
#include <variant>

// field() draws a row and the kind's own control call inside it.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		constexpr DMUI_FieldOptionFlags kKnownFlags{
			DMUI_FIELD_OPTION_RESTART_REQUIRED | DMUI_FIELD_OPTION_VALUE_UNAVAILABLE |
			DMUI_FIELD_OPTION_NO_LABEL
		};
		constexpr char kControlId[]{ "Value" };

		struct Edit
		{
			DMUI_Result result{ DMUI_RESULT_OK };
			bool changed{};
			bool completed{};
		};

		template <class T>
		[[nodiscard]] T Load(const void* a_memory) noexcept
		{
			T value;
			std::memcpy(&value, a_memory, sizeof(T));
			return value;
		}

		template <class T>
		void Store(void* a_memory, T a_value) noexcept
		{
			std::memcpy(a_memory, &a_value, sizeof(T));
		}

		// Holds a number to the range the declaration accepts.
		[[nodiscard]] DMUI_NumericValue Accepted(
			const DeclaredField& a_field,
			DMUI_NumericType a_type,
			DMUI_NumericValue a_value) noexcept
		{
			if ((a_field.flags & DMUI_FIELD_DECLARATION_HAS_ACCEPTED_MINIMUM) != 0 &&
				CompareNumeric(a_type, a_value, a_field.acceptedMinimum) < 0)
				a_value = a_field.acceptedMinimum;
			if ((a_field.flags & DMUI_FIELD_DECLARATION_HAS_ACCEPTED_MAXIMUM) != 0 &&
				CompareNumeric(a_type, a_value, a_field.acceptedMaximum) > 0)
				a_value = a_field.acceptedMaximum;
			return a_value;
		}

		// A chord buffer may lack its terminator; this copy never does.
		struct Chord
		{
			explicit Chord(const void* a_memory) noexcept
			{
				std::memcpy(text, a_memory, DMUI_KEY_CHORD_CAPACITY - 1);
			}

			[[nodiscard]] static bool IsUnbound(std::string_view a_chord) noexcept
			{
				return a_chord.empty() || EqualsIgnoringCase(a_chord, "none");
			}

			char text[DMUI_KEY_CHORD_CAPACITY]{};
		};

		// The same keys in any order; a chord the host cannot read, as text.
		[[nodiscard]] bool SameChord(std::string_view a_left, std::string_view a_right) noexcept
		{
			const auto left = ParseHotkeyChord(a_left);
			const auto right = ParseHotkeyChord(a_right);
			return left.recognized && right.recognized ?
				left.chord == right.chord :
				EqualsIgnoringCase(a_left, a_right);
		}

		// Without ALPHA the alpha byte is not the field's to change.
		[[nodiscard]] uint32_t ColorMask(const DMUI_ColorEditDescriptor& a_color) noexcept
		{
			return (a_color.flags & DMUI_COLOR_EDIT_ALPHA) != 0 ? 0xFFFFFFFFu : 0xFFFFFF00u;
		}

		[[nodiscard]] bool Fits(const DMUI_ToggleDescriptor&, const void*, uint32_t a_size) noexcept
		{
			return a_size == sizeof(uint32_t);
		}
		[[nodiscard]] bool Differs(const DMUI_ToggleDescriptor& a_toggle, const DeclaredField&, const void* a_value) noexcept
		{
			return (Load<uint32_t>(a_value) != 0) != (a_toggle.value != 0);
		}
		[[nodiscard]] Edit Draw(DMUI_ClientHandle a_client, DMUI_ToggleDescriptor a_toggle, const DeclaredField&, void* a_value) noexcept
		{
			a_toggle.value = Load<uint32_t>(a_value);
			auto result = Support::MakeSized<DMUI_ToggleResult>();
			const auto drawn = Toggle(a_client, &a_toggle, &result);
			if (result.changed != 0)
				Store(a_value, result.value);
			return { drawn, result.changed != 0, result.completed != 0 };
		}
		void Reset(const DMUI_ToggleDescriptor& a_toggle, const DeclaredField&, void* a_value) noexcept
		{
			Store(a_value, a_toggle.value);
		}

		[[nodiscard]] bool Fits(const DMUI_NumericDescriptor& a_numeric, const void*, uint32_t a_size) noexcept
		{
			return a_size != 0 && a_size == NumericSize(a_numeric.type);
		}
		[[nodiscard]] bool Differs(const DMUI_NumericDescriptor& a_numeric, const DeclaredField&, const void* a_value) noexcept
		{
			return CompareNumeric(a_numeric.type, LoadNumeric(a_numeric.type, a_value), a_numeric.value) != 0;
		}
		[[nodiscard]] Edit Draw(DMUI_ClientHandle a_client, DMUI_NumericDescriptor a_numeric, const DeclaredField& a_field, void* a_value) noexcept
		{
			a_numeric.value = LoadNumeric(a_numeric.type, a_value);
			auto result = Support::MakeSized<DMUI_NumericResult>();
			const auto drawn = Numeric(a_client, &a_numeric, &result);
			auto changed = false;
			if (result.changed != 0)
			{
				const auto accepted = Accepted(a_field, a_numeric.type, result.value);
				StoreNumeric(a_numeric.type, a_value, accepted);
				// An edit held back to where the value was changed nothing.
				changed = CompareNumeric(a_numeric.type, accepted, a_numeric.value) != 0;
			}
			return { drawn, changed, result.completed != 0 };
		}
		void Reset(const DMUI_NumericDescriptor& a_numeric, const DeclaredField&, void* a_value) noexcept
		{
			StoreNumeric(a_numeric.type, a_value, a_numeric.value);
		}

		[[nodiscard]] bool Fits(const DMUI_VectorDescriptor& a_vector, const void*, uint32_t a_size) noexcept
		{
			return a_size != 0 && a_vector.componentCount >= 2 && a_vector.componentCount <= 4 &&
				a_size == NumericSize(a_vector.type) * a_vector.componentCount;
		}
		[[nodiscard]] void* Component(const DMUI_VectorDescriptor& a_vector, void* a_value, uint32_t a_index) noexcept
		{
			return static_cast<char*>(a_value) + NumericSize(a_vector.type) * a_index;
		}
		[[nodiscard]] bool Differs(const DMUI_VectorDescriptor& a_vector, const DeclaredField&, const void* a_value) noexcept
		{
			for (uint32_t index = 0; index < a_vector.componentCount; ++index)
			{
				const auto current = LoadNumeric(
					a_vector.type, Component(a_vector, const_cast<void*>(a_value), index));
				if (CompareNumeric(a_vector.type, current, a_vector.values[index]) != 0)
					return true;
			}
			return false;
		}
		[[nodiscard]] Edit Draw(DMUI_ClientHandle a_client, DMUI_VectorDescriptor a_vector, const DeclaredField& a_field, void* a_value) noexcept
		{
			for (uint32_t index = 0; index < a_vector.componentCount; ++index)
				a_vector.values[index] = LoadNumeric(a_vector.type, Component(a_vector, a_value, index));
			auto result = Support::MakeSized<DMUI_VectorResult>();
			const auto drawn = Vector(a_client, &a_vector, &result);
			auto changed = false;
			if (result.changed != 0)
			{
				for (uint32_t index = 0; index < a_vector.componentCount; ++index)
				{
					const auto accepted = Accepted(a_field, a_vector.type, result.values[index]);
					StoreNumeric(a_vector.type, Component(a_vector, a_value, index), accepted);
					changed = changed ||
						CompareNumeric(a_vector.type, accepted, a_vector.values[index]) != 0;
				}
			}
			return { drawn, changed, result.completed != 0 };
		}
		void Reset(const DMUI_VectorDescriptor& a_vector, const DeclaredField&, void* a_value) noexcept
		{
			for (uint32_t index = 0; index < a_vector.componentCount; ++index)
				StoreNumeric(a_vector.type, Component(a_vector, a_value, index), a_vector.values[index]);
		}

		[[nodiscard]] bool Fits(const DMUI_ChoiceDescriptor&, const void*, uint32_t a_size) noexcept
		{
			return a_size == sizeof(int32_t);
		}
		[[nodiscard]] bool Differs(const DMUI_ChoiceDescriptor& a_choice, const DeclaredField&, const void* a_value) noexcept
		{
			return Load<int32_t>(a_value) != a_choice.selected;
		}
		[[nodiscard]] Edit Draw(DMUI_ClientHandle a_client, DMUI_ChoiceDescriptor a_choice, const DeclaredField&, void* a_value) noexcept
		{
			a_choice.selected = Load<int32_t>(a_value);
			auto result = Support::MakeSized<DMUI_ChoiceResult>();
			const auto drawn = Choice(a_client, &a_choice, &result);
			if (result.changed != 0)
				Store(a_value, result.selected);
			return { drawn, result.changed != 0, result.completed != 0 };
		}
		void Reset(const DMUI_ChoiceDescriptor& a_choice, const DeclaredField&, void* a_value) noexcept
		{
			Store(a_value, a_choice.selected);
		}

		[[nodiscard]] bool Fits(const DMUI_ColorEditDescriptor&, const void*, uint32_t a_size) noexcept
		{
			return a_size == sizeof(uint32_t);
		}
		[[nodiscard]] bool Differs(const DMUI_ColorEditDescriptor& a_color, const DeclaredField&, const void* a_value) noexcept
		{
			return ((Load<uint32_t>(a_value) ^ a_color.rgba) & ColorMask(a_color)) != 0;
		}
		[[nodiscard]] Edit Draw(DMUI_ClientHandle a_client, DMUI_ColorEditDescriptor a_color, const DeclaredField&, void* a_value) noexcept
		{
			a_color.rgba = Load<uint32_t>(a_value);
			auto result = Support::MakeSized<DMUI_ColorEditResult>();
			const auto drawn = ColorEdit(a_client, &a_color, &result);
			if (result.changed != 0)
				Store(a_value, result.rgba);
			return { drawn, result.changed != 0, result.completed != 0 };
		}
		void Reset(const DMUI_ColorEditDescriptor& a_color, const DeclaredField&, void* a_value) noexcept
		{
			const auto mask = ColorMask(a_color);
			Store(a_value, (a_color.rgba & mask) | (Load<uint32_t>(a_value) & ~mask));
		}

		[[nodiscard]] bool Fits(const DMUI_KeyCaptureDescriptor&, const void*, uint32_t a_size) noexcept
		{
			return a_size == DMUI_KEY_CHORD_CAPACITY;
		}
		[[nodiscard]] bool Differs(const DMUI_KeyCaptureDescriptor& a_capture, const DeclaredField&, const void* a_value) noexcept
		{
			const Chord current{ a_value };
			const auto declared = TextOrEmpty(a_capture.binding);
			const auto unbound = Chord::IsUnbound(current.text);
			return unbound != Chord::IsUnbound(declared) ||
				(!unbound && !SameChord(current.text, declared));
		}
		[[nodiscard]] Edit Draw(DMUI_ClientHandle a_client, DMUI_KeyCaptureDescriptor a_capture, const DeclaredField&, void* a_value) noexcept
		{
			const Chord current{ a_value };
			a_capture.binding = current.text;
			auto result = Support::MakeSized<DMUI_KeyCaptureResult>();
			const auto drawn = KeyCapture(a_client, &a_capture, &result);
			if (result.changed != 0)
				std::memcpy(a_value, result.chord, DMUI_KEY_CHORD_CAPACITY);
			return { drawn, result.changed != 0, result.completed != 0 };
		}
		void Reset(const DMUI_KeyCaptureDescriptor& a_capture, const DeclaredField&, void* a_value) noexcept
		{
			char chord[DMUI_KEY_CHORD_CAPACITY]{};
			const auto binding = TextOrEmpty(a_capture.binding);
			std::memcpy(chord, binding.data(), (std::min)(binding.size(), sizeof(chord) - 1));
			std::memcpy(a_value, chord, sizeof(chord));
		}

		// A text field's value is the client's DMUI_TextBuffer.
		[[nodiscard]] bool Fits(const DMUI_TextInputOptions&, const void* a_value, uint32_t a_size) noexcept
		{
			const auto buffer = Support::ReadSized(static_cast<const DMUI_TextBuffer*>(a_value));
			return a_size >= Support::kIntroducedSize<DMUI_TextBuffer> && buffer && buffer->data &&
				buffer->capacity != 0;
		}
		[[nodiscard]] bool Differs(const DMUI_TextInputOptions&, const DeclaredField& a_field, const void* a_value) noexcept
		{
			const auto* buffer = static_cast<const DMUI_TextBuffer*>(a_value);
			return std::string_view{ buffer->data, ::strnlen(buffer->data, buffer->capacity) } !=
				a_field.defaultText;
		}
		[[nodiscard]] Edit Draw(DMUI_ClientHandle a_client, DMUI_TextInputOptions a_options, const DeclaredField&, void* a_value) noexcept
		{
			auto state = Support::MakeSized<DMUI_TextInputState>();
			const auto drawn = TextInput(
				a_client, kControlId, static_cast<DMUI_TextBuffer*>(a_value), &a_options, &state);
			constexpr uint32_t ended{ DMUI_TEXT_INPUT_EVENT_SUBMITTED | DMUI_TEXT_INPUT_EVENT_FOCUS_LOST };
			return { drawn, (state.events & DMUI_TEXT_INPUT_EVENT_EDITED) != 0, (state.events & ended) != 0 };
		}
		void Reset(const DMUI_TextInputOptions&, const DeclaredField& a_field, void* a_value) noexcept
		{
			auto* buffer = static_cast<DMUI_TextBuffer*>(a_value);
			const auto needed = a_field.defaultText.size() + 1;
			// A buffer that cannot grow keeps as much of the default as fits.
			if (needed > buffer->capacity && buffer->resize)
				(void)buffer->resize(buffer->userData, needed, &buffer->data, &buffer->capacity);
			const auto length = (std::min)(a_field.defaultText.size(), buffer->capacity - 1);
			std::memcpy(buffer->data, a_field.defaultText.data(), length);
			buffer->data[length] = 0;
		}

		template <class Descriptor>
		void SetControlId(Descriptor& a_descriptor) noexcept
		{
			if constexpr (requires { a_descriptor.id; })
				a_descriptor.id = kControlId;
		}

		struct Placement
		{
			DMUI_ClientHandle client;
			Call call;
			const DeclaredField& field;
			const DMUI_FieldOptions& options;
			// Empty keeps the declared label.
			std::string_view label;
			void* value;
			uint32_t valueSize;
			DMUI_FieldResult* result;
		};

		template <class Descriptor>
		[[nodiscard]] DMUI_Result Place(const Placement& a_place, const Descriptor& a_declared)
		{
			const auto& field = a_place.field;
			auto descriptor = a_declared;
			// A placement may bring its own descriptor of the declared kind.
			if (a_place.options.descriptor)
			{
				const auto given =
					Support::ReadSized(static_cast<const Descriptor*>(a_place.options.descriptor));
				if (!given)
					return DMUI_RESULT_INVALID_ARGUMENT;
				descriptor = *given;
			}
			SetControlId(descriptor);
			if (!Fits(descriptor, a_place.value, a_place.valueSize))
				return DMUI_RESULT_INVALID_ARGUMENT;

			const auto unavailable =
				(a_place.options.flags & DMUI_FIELD_OPTION_VALUE_UNAVAILABLE) != 0;
			const auto changed = !unavailable &&
				(field.flags & DMUI_FIELD_DECLARATION_NO_DEFAULT) == 0 &&
				Differs(descriptor, field, a_place.value);
			const Translated label{ a_place.label.empty() ? std::string_view{ field.label } : a_place.label };
			const Translated help{ field.help };
			// A row holds controls, never another row.
			if (FieldRow::IsOpen())
				return DMUI_RESULT_UNBALANCED_SCOPE;
			// A placed id is a row's id, which an id scope can hold only once.
			if (a_place.call.draw && !NotePlaced(field.id))
				return DMUI_RESULT_DUPLICATE_FIELD;

			// In a cell the field draws compact; a filtered page lists full rows.
			const auto container = InnermostContainer();
			const auto compact = a_place.call.draw &&
				(container == Scope::kLayout || container == Scope::kTable);
			const auto noLabel = (a_place.options.flags & DMUI_FIELD_OPTION_NO_LABEL) != 0;
			if (!BeginRow(a_place.call, { label.View(), help.View(), field.searchWords }, {
					.id = field.id.c_str(),
					.label = noLabel ? "" : label.CStr(),
					.help = help.CStr(),
					.layout = compact ? FieldRow::Layout::kCompact : FieldRow::Layout::kLabelValue,
					.changed = changed,
					.restartRequired =
						(field.flags & DMUI_FIELD_DECLARATION_RESTART_REQUIRED) != 0 ||
						(a_place.options.flags & DMUI_FIELD_OPTION_RESTART_REQUIRED) != 0
				}))
				return DMUI_RESULT_OK;

			Edit edit;
			if (a_place.options.feedback)
				edit.result = SetFieldFeedback(a_place.client, a_place.options.feedback);
			ImGui::BeginDisabled(unavailable);
			if (edit.result == DMUI_RESULT_OK)
				edit = Draw(a_place.client, descriptor, field, a_place.value);
			ImGui::EndDisabled();

			auto outcome = Support::MakeSized<DMUI_FieldResult>();
			if (FieldRow::End() && !unavailable)
			{
				Reset(descriptor, field, a_place.value);
				outcome.reset = 1u;
				edit.changed = edit.completed = true;
			}
			outcome.changed = edit.changed ? 1u : 0u;
			outcome.completed = edit.completed ? 1u : 0u;
			(void)Support::WriteSized(a_place.result, outcome);
			return edit.result;
		}
	}

	DMUI_Result DMUI_CALL Field(
		DMUI_ClientHandle a_client,
		const char* a_id,
		void* a_value,
		uint32_t a_valueSize,
		const DMUI_FieldOptions* a_options,
		DMUI_FieldResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto options = ReadOptions(a_options);
		if (!Support::WriteSized(a_result, Support::MakeSized<DMUI_FieldResult>()) ||
			!a_value || !options || (options->flags & ~kKnownFlags) != 0)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(a_id, kMaxIdBytes, false);
		const auto label = ReadString(options->label, kMaxLabelBytes, true);
		if (!id || !label)
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&]() -> DMUI_Result {
			// Holding the list keeps the field alive if the client replaces it.
			const auto fields = FieldRegistry::Fields(a_client);
			const auto* field = fields ? fields->Find(*id) : nullptr;
			if (!field)
				return DMUI_RESULT_FIELD_NOT_FOUND;
			if (!call.draw && !call.probe)
				return DMUI_RESULT_OK;
			const Placement place{
				a_client, call, *field, *options, *label, a_value, a_valueSize, a_result
			};
			return std::visit(
				[&](const auto& a_declared) { return Place(place, a_declared); }, field->descriptor);
		});
	}
}
