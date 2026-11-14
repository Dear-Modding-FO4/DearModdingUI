#include <DearModdingUI/host/FieldRegistry.h>
#include <DearModdingUI/controls/ColorEdit.h>
#include <DearModdingUI/controls/KeyCapture.h>
#include <DearModdingUI/controls/Numeric.h>
#include <Support/BoundedString.h>
#include <Support/Revision.h>
#include <Support/SizedStruct.h>
#include <Support/Utf8.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace DearModdingUI
{
	namespace
	{
		inline constexpr size_t kMaxIdBytes{ 256 };
		inline constexpr size_t kMaxLabelBytes{ 1024 };
		inline constexpr size_t kMaxHelpBytes{ 16384 };
		inline constexpr size_t kMaxDefaultTextBytes{ 1u << 20 };
		inline constexpr DMUI_FieldDeclarationFlags kAcceptedFlags{
			DMUI_FIELD_DECLARATION_HAS_ACCEPTED_MINIMUM |
			DMUI_FIELD_DECLARATION_HAS_ACCEPTED_MAXIMUM
		};
		inline constexpr DMUI_FieldDeclarationFlags kKnownFlags{
			DMUI_FIELD_DECLARATION_RESTART_REQUIRED | kAcceptedFlags
		};

		struct Registry
		{
			std::mutex lock;
			std::unordered_map<DMUI_ClientHandle, std::shared_ptr<const ClientFields>> lists;
			Support::Revision revision;
		};

		[[nodiscard]] Registry& GetRegistry() noexcept
		{
			static Registry registry;
			return registry;
		}

		// UTF-8 within a_limit, null only when optional.
		[[nodiscard]] std::optional<std::string_view> ReadString(
			const char* a_text,
			size_t a_limit,
			bool a_optional) noexcept
		{
			const auto text = Support::ReadBoundedString(a_text, a_limit, a_optional);
			return text && (text->empty() || Support::IsValidUtf8(text->data(), text->size())) ?
				text :
				std::nullopt;
		}

		// Points a_pointer at a copy the field owns; null stays null.
		[[nodiscard]] bool Rebind(DeclaredField& a_field, const char*& a_pointer, size_t a_limit)
		{
			const auto text = ReadString(a_pointer, a_limit, true);
			if (!text)
				return false;
			if (a_pointer)
				a_pointer = a_field.strings.emplace_back(*text).c_str();
			return true;
		}

		[[nodiscard]] std::string_view View(const char* a_text) noexcept
		{
			return a_text ? std::string_view{ a_text } : std::string_view{};
		}

		template <Support::SizedStruct Descriptor>
		[[nodiscard]] std::optional<Descriptor> ReadDescriptor(const void* a_source) noexcept
		{
			return Support::ReadSized(static_cast<const Descriptor*>(a_source));
		}

		// Whether the pair is out of order in the descriptor's numeric type.
		[[nodiscard]] bool Reversed(
			DMUI_NumericType a_type,
			const DMUI_NumericValue& a_minimum,
			const DMUI_NumericValue& a_maximum) noexcept
		{
			switch (a_type)
			{
			case DMUI_NUMERIC_TYPE_S8:
			case DMUI_NUMERIC_TYPE_S16:
			case DMUI_NUMERIC_TYPE_S32:
			case DMUI_NUMERIC_TYPE_S64:
				return a_minimum.i > a_maximum.i;
			case DMUI_NUMERIC_TYPE_U8:
			case DMUI_NUMERIC_TYPE_U16:
			case DMUI_NUMERIC_TYPE_U32:
			case DMUI_NUMERIC_TYPE_U64:
				return a_minimum.u > a_maximum.u;
			default:
				return a_minimum.f > a_maximum.f;
			}
		}

		[[nodiscard]] bool Finite(DMUI_NumericType a_type, const DMUI_NumericValue& a_value) noexcept
		{
			return (a_type != DMUI_NUMERIC_TYPE_FLOAT && a_type != DMUI_NUMERIC_TYPE_DOUBLE) ||
				std::isfinite(a_value.f);
		}

		// Run after the descriptor passed its own validation, so a_type is known.
		[[nodiscard]] DMUI_Result ReadAccepted(
			DeclaredField& a_field,
			const DMUI_FieldDeclaration& a_declaration,
			DMUI_NumericType a_type) noexcept
		{
			const auto hasMinimum =
				(a_declaration.flags & DMUI_FIELD_DECLARATION_HAS_ACCEPTED_MINIMUM) != 0;
			const auto hasMaximum =
				(a_declaration.flags & DMUI_FIELD_DECLARATION_HAS_ACCEPTED_MAXIMUM) != 0;
			if ((hasMinimum && !Finite(a_type, a_declaration.acceptedMinimum)) ||
				(hasMaximum && !Finite(a_type, a_declaration.acceptedMaximum)) ||
				(hasMinimum && hasMaximum &&
					Reversed(a_type, a_declaration.acceptedMinimum, a_declaration.acceptedMaximum)))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (hasMinimum)
				a_field.acceptedMinimum = a_declaration.acceptedMinimum;
			if (hasMaximum)
				a_field.acceptedMaximum = a_declaration.acceptedMaximum;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadToggle(DeclaredField& a_field, const void* a_source)
		{
			auto toggle = ReadDescriptor<DMUI_ToggleDescriptor>(a_source);
			if (!toggle)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!Rebind(a_field, toggle->label, kMaxLabelBytes))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			toggle->id = a_field.id.c_str();
			a_field.descriptor = *toggle;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadNumeric(
			DeclaredField& a_field,
			const DMUI_FieldDeclaration& a_declaration)
		{
			auto numeric = ReadDescriptor<DMUI_NumericDescriptor>(a_declaration.descriptor);
			if (!numeric)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!Rebind(a_field, numeric->format, kMaxNumericFormatBytes) ||
				!Rebind(a_field, numeric->unit, kMaxNumericUnitBytes))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (const auto valid = ValidateNumeric(*numeric, View(numeric->format), View(numeric->unit));
				valid != DMUI_RESULT_OK)
				return valid;
			if (const auto accepted = ReadAccepted(a_field, a_declaration, numeric->type);
				accepted != DMUI_RESULT_OK)
				return accepted;
			numeric->id = a_field.id.c_str();
			a_field.descriptor = *numeric;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadVector(
			DeclaredField& a_field,
			const DMUI_FieldDeclaration& a_declaration)
		{
			auto vector = ReadDescriptor<DMUI_VectorDescriptor>(a_declaration.descriptor);
			if (!vector)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!Rebind(a_field, vector->format, kMaxNumericFormatBytes) ||
				!Rebind(a_field, vector->unit, kMaxNumericUnitBytes))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (const auto valid = ValidateVector(*vector, View(vector->format), View(vector->unit));
				valid != DMUI_RESULT_OK)
				return valid;
			if (const auto accepted = ReadAccepted(a_field, a_declaration, vector->type);
				accepted != DMUI_RESULT_OK)
				return accepted;
			vector->id = a_field.id.c_str();
			a_field.descriptor = *vector;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadChoice(DeclaredField& a_field, const void* a_source)
		{
			auto choice = ReadDescriptor<DMUI_ChoiceDescriptor>(a_source);
			if (!choice)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!Rebind(a_field, choice->unmatchedLabel, kMaxLabelBytes))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			const auto options =
				Support::SizedList<DMUI_ChoiceOption>::Read(choice->options, choice->optionCount);
			if (!options)
				return DMUI_RESULT_INVALID_ARGUMENT;
			a_field.options.reserve(options->View().size());
			for (auto option : options->View())
			{
				if (!Rebind(a_field, option.label, kMaxLabelBytes) ||
					!Rebind(a_field, option.tooltip, kMaxLabelBytes))
					return DMUI_RESULT_INVALID_DESCRIPTOR;
				a_field.options.push_back(option);
			}
			choice->id = a_field.id.c_str();
			choice->options = a_field.options.empty() ? nullptr : a_field.options.data();
			a_field.descriptor = *choice;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadColor(DeclaredField& a_field, const void* a_source)
		{
			auto color = ReadDescriptor<DMUI_ColorEditDescriptor>(a_source);
			if (!color)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (const auto valid = ValidateColorEdit(*color); valid != DMUI_RESULT_OK)
				return valid;
			if (!Rebind(a_field, color->presetsLabel, kMaxLabelBytes))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			const auto presets =
				Support::SizedList<DMUI_ColorPreset>::Read(color->presets, color->presetCount);
			if (!presets)
				return DMUI_RESULT_INVALID_ARGUMENT;
			a_field.presets.reserve(presets->View().size());
			for (auto preset : presets->View())
			{
				if (!Rebind(a_field, preset.name, kMaxLabelBytes) ||
					!Rebind(a_field, preset.tooltip, kMaxLabelBytes))
					return DMUI_RESULT_INVALID_DESCRIPTOR;
				a_field.presets.push_back(preset);
			}
			color->id = a_field.id.c_str();
			color->presets = a_field.presets.empty() ? nullptr : a_field.presets.data();
			a_field.descriptor = *color;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadKeyCapture(DeclaredField& a_field, const void* a_source)
		{
			auto capture = ReadDescriptor<DMUI_KeyCaptureDescriptor>(a_source);
			if (!capture)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!Rebind(a_field, capture->binding, kMaxIdBytes) ||
				!Rebind(a_field, capture->displayText, kMaxLabelBytes) ||
				!Rebind(a_field, capture->tooltip, kMaxLabelBytes) ||
				!Rebind(a_field, capture->warning, kMaxLabelBytes))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			if (const auto valid = ValidateKeyCapture(*capture); valid != DMUI_RESULT_OK)
				return valid;
			capture->id = a_field.id.c_str();
			a_field.descriptor = *capture;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadText(
			DeclaredField& a_field,
			const DMUI_FieldDeclaration& a_declaration)
		{
			auto text = ReadDescriptor<DMUI_TextInputOptions>(a_declaration.descriptor);
			if (!text)
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!Rebind(a_field, text->hint, kMaxLabelBytes))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			const auto defaultText = ReadString(a_declaration.defaultText, kMaxDefaultTextBytes, true);
			if (!defaultText)
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			a_field.defaultText.assign(*defaultText);
			// The styler is the client's code and cannot outlive the declaration.
			text->styleSpans = nullptr;
			text->styleUserData = nullptr;
			a_field.descriptor = *text;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result ReadControl(
			DeclaredField& a_field,
			const DMUI_FieldDeclaration& a_declaration)
		{
			switch (a_declaration.kind)
			{
			case DMUI_FIELD_KIND_TOGGLE:
				return ReadToggle(a_field, a_declaration.descriptor);
			case DMUI_FIELD_KIND_NUMERIC:
				return ReadNumeric(a_field, a_declaration);
			case DMUI_FIELD_KIND_CHOICE:
				return ReadChoice(a_field, a_declaration.descriptor);
			case DMUI_FIELD_KIND_COLOR:
				return ReadColor(a_field, a_declaration.descriptor);
			case DMUI_FIELD_KIND_VECTOR:
				return ReadVector(a_field, a_declaration);
			case DMUI_FIELD_KIND_KEY_CAPTURE:
				return ReadKeyCapture(a_field, a_declaration.descriptor);
			case DMUI_FIELD_KIND_TEXT:
				return ReadText(a_field, a_declaration);
			default:
				return DMUI_RESULT_INVALID_ARGUMENT;
			}
		}

		[[nodiscard]] DMUI_Result ReadSections(
			DeclaredField& a_field,
			const DMUI_FieldDeclaration& a_declaration)
		{
			const auto sections = Support::SizedList<DMUI_FieldSection>::Read(
				a_declaration.sections, a_declaration.sectionCount);
			if (!sections)
				return DMUI_RESULT_INVALID_ARGUMENT;
			for (const auto& section : sections->View())
			{
				const auto id = ReadString(section.id, kMaxIdBytes, false);
				const auto title = ReadString(section.title, kMaxLabelBytes, true);
				if (!id || !title)
					return DMUI_RESULT_INVALID_DESCRIPTOR;
				a_field.sections.push_back({ std::string{ *id }, std::string{ *title } });
			}
			return DMUI_RESULT_OK;
		}

		// Fills a_field from one declaration; nothing outside it is touched.
		[[nodiscard]] DMUI_Result ReadField(
			DeclaredField& a_field,
			const DMUI_FieldDeclaration& a_declaration)
		{
			const auto numeric = a_declaration.kind == DMUI_FIELD_KIND_NUMERIC ||
				a_declaration.kind == DMUI_FIELD_KIND_VECTOR;
			if ((a_declaration.flags & ~kKnownFlags) != 0 ||
				(!numeric && (a_declaration.flags & kAcceptedFlags) != 0))
				return DMUI_RESULT_INVALID_ARGUMENT;

			const auto id = ReadString(a_declaration.id, kMaxIdBytes, false);
			const auto label = ReadString(a_declaration.label, kMaxLabelBytes, false);
			const auto help = ReadString(a_declaration.help, kMaxHelpBytes, true);
			const auto pageId = ReadString(a_declaration.pageId, kMaxIdBytes, false);
			const auto searchWords = ReadString(a_declaration.searchWords, kMaxHelpBytes, true);
			if (!id || !label || !help || !pageId || !searchWords)
				return DMUI_RESULT_INVALID_DESCRIPTOR;

			a_field.kind = a_declaration.kind;
			a_field.flags = a_declaration.flags;
			a_field.id.assign(*id);
			a_field.label.assign(*label);
			a_field.help.assign(*help);
			a_field.pageId.assign(*pageId);
			a_field.searchWords.assign(*searchWords);
			if (const auto sections = ReadSections(a_field, a_declaration);
				sections != DMUI_RESULT_OK)
				return sections;
			return ReadControl(a_field, a_declaration);
		}

		[[nodiscard]] DMUI_Result Build(
			DMUI_ClientHandle a_client,
			std::string_view a_clientId,
			const DMUI_FieldDeclaration* a_fields,
			uint32_t a_count,
			std::shared_ptr<const ClientFields>& a_built)
		{
			const auto declarations =
				Support::SizedList<DMUI_FieldDeclaration>::Read(a_fields, a_count);
			if (!declarations)
				return DMUI_RESULT_INVALID_ARGUMENT;

			auto list = std::make_shared<ClientFields>();
			list->client = a_client;
			list->clientId.assign(a_clientId);
			std::unordered_set<std::string_view> ids;
			for (const auto& declaration : declarations->View())
			{
				auto& field = list->fields.emplace_back();
				if (const auto result = ReadField(field, declaration); result != DMUI_RESULT_OK)
					return result;
				if (!ids.insert(field.id).second)
					return DMUI_RESULT_DUPLICATE_FIELD;
			}
			a_built = std::move(list);
			return DMUI_RESULT_OK;
		}
	}

	const DeclaredField* ClientFields::Find(std::string_view a_id) const noexcept
	{
		const auto found = std::ranges::find(fields, a_id, &DeclaredField::id);
		return found != fields.end() ? &*found : nullptr;
	}

	namespace FieldRegistry
	{
		DMUI_Result Declare(
			DMUI_ClientHandle a_client,
			std::string_view a_clientId,
			const DMUI_FieldDeclaration* a_fields,
			uint32_t a_count) noexcept
		{
			try
			{
				std::shared_ptr<const ClientFields> built;
				if (const auto result = Build(a_client, a_clientId, a_fields, a_count, built);
					result != DMUI_RESULT_OK)
					return result;

				auto& registry = GetRegistry();
				std::shared_ptr<const ClientFields> replaced;
				{
					const std::scoped_lock lock{ registry.lock };
					auto& slot = registry.lists[a_client];
					replaced = std::move(slot);
					if (built->fields.empty())
						registry.lists.erase(a_client);
					else
						slot = std::move(built);
					registry.revision.Advance();
				}
				return DMUI_RESULT_OK;
			}
			catch (...)
			{
				return DMUI_RESULT_RESOURCE_EXHAUSTED;
			}
		}

		std::shared_ptr<const ClientFields> Fields(DMUI_ClientHandle a_client) noexcept
		{
			auto& registry = GetRegistry();
			const std::scoped_lock lock{ registry.lock };
			const auto found = registry.lists.find(a_client);
			return found != registry.lists.end() ? found->second : nullptr;
		}

		std::vector<std::shared_ptr<const ClientFields>> All() noexcept
		{
			try
			{
				auto& registry = GetRegistry();
				const std::scoped_lock lock{ registry.lock };
				std::vector<std::shared_ptr<const ClientFields>> all;
				all.reserve(registry.lists.size());
				for (const auto& [client, list] : registry.lists)
					all.push_back(list);
				return all;
			}
			catch (...)
			{
				return {};
			}
		}

		uint64_t Revision() noexcept
		{
			return GetRegistry().revision.Current();
		}
	}
}
