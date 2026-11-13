#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/controls/Choice.h>
#include <DearModdingUI/controls/ColorEdit.h>
#include <DearModdingUI/controls/KeyCapture.h>
#include <DearModdingUI/controls/Numeric.h>
#include <DearModdingUI/controls/StringList.h>
#include <DearModdingUI/controls/Toggle.h>
#include <Support/SizedStruct.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The descriptor controls: a value in, the value after this frame's edit out.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		// What a call that drew nothing reports: the input, unchanged.
		[[nodiscard]] DMUI_ToggleResult Unchanged(const DMUI_ToggleDescriptor& a_toggle) noexcept
		{
			auto result = Support::MakeSized<DMUI_ToggleResult>();
			result.value = a_toggle.value;
			return result;
		}

		[[nodiscard]] DMUI_NumericResult Unchanged(const DMUI_NumericDescriptor& a_numeric) noexcept
		{
			auto result = Support::MakeSized<DMUI_NumericResult>();
			result.value = a_numeric.value;
			return result;
		}

		[[nodiscard]] DMUI_VectorResult Unchanged(const DMUI_VectorDescriptor& a_vector) noexcept
		{
			auto result = Support::MakeSized<DMUI_VectorResult>();
			std::ranges::copy(a_vector.values, result.values);
			return result;
		}

		[[nodiscard]] DMUI_ChoiceResult Unchanged(const DMUI_ChoiceDescriptor& a_choice) noexcept
		{
			auto result = Support::MakeSized<DMUI_ChoiceResult>();
			result.selected = a_choice.selected;
			return result;
		}

		[[nodiscard]] DMUI_ColorEditResult Unchanged(const DMUI_ColorEditDescriptor& a_color) noexcept
		{
			auto result = Support::MakeSized<DMUI_ColorEditResult>();
			result.rgba = a_color.rgba;
			return result;
		}

		[[nodiscard]] DMUI_KeyCaptureResult Unchanged(const DMUI_KeyCaptureDescriptor&) noexcept
		{
			return Support::MakeSized<DMUI_KeyCaptureResult>();
		}

		[[nodiscard]] DMUI_StringListResult Unchanged(const DMUI_StringListDescriptor&) noexcept
		{
			return Support::MakeSized<DMUI_StringListResult>();
		}

		// The descriptor as this build knows it, with the result already holding
		// the input; null for a short descriptor or result.
		template <Support::SizedStruct Descriptor, Support::SizedStruct Result>
		[[nodiscard]] std::optional<Descriptor> Open(
			const Descriptor* a_descriptor,
			Result* a_result) noexcept
		{
			auto descriptor = Support::ReadSized(a_descriptor);
			if (!descriptor || !Support::WriteSized(a_result, Unchanged(*descriptor)))
				return std::nullopt;
			return descriptor;
		}

		template <Support::SizedStruct Result>
		[[nodiscard]] DMUI_Result Finish(Result* a_target, const Result& a_result) noexcept
		{
			return Support::WriteSized(a_target, a_result) ?
				DMUI_RESULT_OK :
				DMUI_RESULT_INVALID_ARGUMENT;
		}

		// Null when empty, else the translation.
		[[nodiscard]] const char* Shown(
			std::string_view a_text,
			const Translated& a_translated) noexcept
		{
			return a_text.empty() ? nullptr : a_translated.CStr();
		}

		// A name and tooltip as drawn, kept apart from the client's strings.
		struct ShownText
		{
			std::string text;
			std::string tooltip;
			bool hasTooltip{};
		};

		[[nodiscard]] ShownText Translate(std::string_view a_text, std::string_view a_tooltip)
		{
			const Translated text{ a_text };
			const Translated tooltip{ a_tooltip };
			return { std::string{ text.View() }, std::string{ tooltip.View() }, !a_tooltip.empty() };
		}

		// Both strings of an entry that has a name and a tooltip.
		template <class Entry>
		[[nodiscard]] bool ReadNames(const Entry& a_entry, const char* a_name) noexcept
		{
			return ReadString(a_name, kMaxLabelBytes, true) &&
				ReadString(a_entry.tooltip, kMaxLabelBytes, true);
		}
	}

	DMUI_Result DMUI_CALL Toggle(
		DMUI_ClientHandle a_client,
		const DMUI_ToggleDescriptor* a_toggle,
		DMUI_ToggleResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto toggle = Open(a_toggle, a_result);
		if (!toggle)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(toggle->id, kMaxIdBytes, false);
		const auto label = ReadString(toggle->label, kMaxLabelBytes, true);
		if (!id || !label)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (!call.draw)
			return DMUI_RESULT_OK;

		return Guarded([&] {
			const Translated labelText{ *label };
			toggle->id = id->data();
			toggle->label = Shown(*label, labelText);
			return Finish(a_result, DrawToggle(*toggle));
		});
	}

	DMUI_Result DMUI_CALL Numeric(
		DMUI_ClientHandle a_client,
		const DMUI_NumericDescriptor* a_numeric,
		DMUI_NumericResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto numeric = Open(a_numeric, a_result);
		if (!numeric)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(numeric->id, kMaxIdBytes, false);
		const auto format = ReadString(numeric->format, kMaxNumericFormatBytes, true);
		const auto unit = ReadString(numeric->unit, kMaxNumericUnitBytes, true);
		if (!id || !format || !unit)
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&] {
			if (const auto valid = ValidateNumeric(*numeric); valid != DMUI_RESULT_OK)
				return valid;
			if (!BuildNumericFormat(*format, *unit, numeric->type))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (!call.draw)
				return DMUI_RESULT_OK;
			numeric->id = id->data();
			numeric->format = format->data();
			numeric->unit = unit->data();
			return Finish(a_result, DrawNumeric(*numeric));
		});
	}

	DMUI_Result DMUI_CALL Vector(
		DMUI_ClientHandle a_client,
		const DMUI_VectorDescriptor* a_vector,
		DMUI_VectorResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto vector = Open(a_vector, a_result);
		if (!vector)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(vector->id, kMaxIdBytes, false);
		const auto format = ReadString(vector->format, kMaxNumericFormatBytes, true);
		const auto unit = ReadString(vector->unit, kMaxNumericUnitBytes, true);
		if (!id || !format || !unit)
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&] {
			if (const auto valid = ValidateVector(*vector); valid != DMUI_RESULT_OK)
				return valid;
			if (!BuildNumericFormat(*format, *unit, vector->type))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (!call.draw)
				return DMUI_RESULT_OK;
			vector->id = id->data();
			vector->format = format->data();
			vector->unit = unit->data();
			return Finish(a_result, DrawVector(*vector));
		});
	}

	DMUI_Result DMUI_CALL Choice(
		DMUI_ClientHandle a_client,
		const DMUI_ChoiceDescriptor* a_choice,
		DMUI_ChoiceResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto choice = Open(a_choice, a_result);
		if (!choice)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(choice->id, kMaxIdBytes, false);
		const auto unmatched = ReadString(choice->unmatchedLabel, kMaxLabelBytes, true);
		if (!id || !unmatched)
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&] {
			const auto options =
				Support::SizedList<DMUI_ChoiceOption>::Read(choice->options, choice->optionCount);
			if (!options)
				return DMUI_RESULT_INVALID_ARGUMENT;
			for (const auto& option : options->View())
			{
				if (!ReadNames(option, option.label))
					return DMUI_RESULT_INVALID_DESCRIPTOR;
			}
			if (!call.draw)
				return DMUI_RESULT_OK;

			// Reserved up front so the pointers into it stay put.
			std::vector<ShownText> texts;
			texts.reserve(options->View().size());
			for (const auto& option : options->View())
				texts.push_back(Translate(option.label ? option.label : "",
					option.tooltip ? option.tooltip : ""));
			std::vector<DMUI_ChoiceOption> shown{ options->View().begin(), options->View().end() };
			for (size_t index = 0; index < shown.size(); ++index)
			{
				shown[index].label = texts[index].text.c_str();
				shown[index].tooltip = texts[index].hasTooltip ? texts[index].tooltip.c_str() : nullptr;
			}
			const Translated unmatchedText{ *unmatched };
			choice->id = id->data();
			choice->unmatchedLabel = Shown(*unmatched, unmatchedText);
			return Finish(a_result, DrawChoice(*choice, shown));
		});
	}

	DMUI_Result DMUI_CALL ColorEdit(
		DMUI_ClientHandle a_client,
		const DMUI_ColorEditDescriptor* a_color,
		DMUI_ColorEditResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto color = Open(a_color, a_result);
		if (!color)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(color->id, kMaxIdBytes, false);
		const auto label = ReadString(color->presetsLabel, kMaxLabelBytes, true);
		if (!id || !label)
			return DMUI_RESULT_INVALID_DESCRIPTOR;

		return Guarded([&] {
			if (const auto valid = ValidateColorEdit(*color); valid != DMUI_RESULT_OK)
				return valid;
			const auto presets =
				Support::SizedList<DMUI_ColorPreset>::Read(color->presets, color->presetCount);
			if (!presets)
				return DMUI_RESULT_INVALID_ARGUMENT;
			for (const auto& preset : presets->View())
			{
				if (!ReadNames(preset, preset.name))
					return DMUI_RESULT_INVALID_DESCRIPTOR;
			}
			if (!call.draw)
				return DMUI_RESULT_OK;

			// Reserved up front so the pointers into it stay put.
			std::vector<ShownText> texts;
			texts.reserve(presets->View().size());
			for (const auto& preset : presets->View())
				texts.push_back(Translate(preset.name ? preset.name : "",
					preset.tooltip ? preset.tooltip : ""));
			std::vector<DMUI_ColorPreset> shown{ presets->View().begin(), presets->View().end() };
			for (size_t index = 0; index < shown.size(); ++index)
			{
				shown[index].name = texts[index].text.c_str();
				shown[index].tooltip = texts[index].hasTooltip ? texts[index].tooltip.c_str() : nullptr;
			}
			const Translated labelText{ *label };
			color->id = id->data();
			color->presetsLabel = Shown(*label, labelText);
			return Finish(a_result, DrawColorEdit(*color, shown));
		});
	}

	DMUI_Result DMUI_CALL KeyCapture(
		DMUI_ClientHandle a_client,
		const DMUI_KeyCaptureDescriptor* a_capture,
		DMUI_KeyCaptureResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto capture = Open(a_capture, a_result);
		if (!capture)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(capture->id, kMaxIdBytes, false);
		const auto binding = ReadString(capture->binding, kMaxIdBytes, true);
		const auto displayText = ReadString(capture->displayText, kMaxLabelBytes, true);
		const auto tooltip = ReadString(capture->tooltip, kMaxLabelBytes, true);
		const auto warning = ReadString(capture->warning, kMaxLabelBytes, true);
		if (!id || !binding || !displayText || !tooltip || !warning)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (const auto valid = ValidateKeyCapture(*capture); valid != DMUI_RESULT_OK)
			return valid;
		if (!call.draw)
			return DMUI_RESULT_OK;

		return Guarded([&] {
			const Translated displayTextText{ *displayText };
			const Translated tooltipText{ *tooltip };
			const Translated warningText{ *warning };
			capture->id = id->data();
			capture->binding = binding->data();
			capture->displayText = Shown(*displayText, displayTextText);
			capture->tooltip = Shown(*tooltip, tooltipText);
			capture->warning = Shown(*warning, warningText);
			return Finish(a_result, DrawKeyCapture(*capture));
		});
	}

	DMUI_Result DMUI_CALL StringList(
		DMUI_ClientHandle a_client,
		const DMUI_StringListDescriptor* a_list,
		DMUI_StringListResult* a_result) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		auto list = Open(a_list, a_result);
		if (!list)
			return DMUI_RESULT_INVALID_ARGUMENT;
		const auto id = ReadString(list->id, kMaxIdBytes, false);
		const auto hint = ReadString(list->addHint, kMaxLabelBytes, true);
		if (!id || !hint)
			return DMUI_RESULT_INVALID_DESCRIPTOR;
		if (const auto valid = ValidateStringList(*list); valid != DMUI_RESULT_OK)
			return valid;
		for (uint32_t index = 0; index < list->itemCount; ++index)
		{
			if (!ReadString(list->items[index], kMaxLabelBytes, false))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
		}
		if (!call.draw)
			return DMUI_RESULT_OK;

		return Guarded([&] {
			const Translated hintText{ *hint };
			list->id = id->data();
			list->addHint = Shown(*hint, hintText);
			return Finish(a_result, DrawStringList(*list));
		});
	}
}
