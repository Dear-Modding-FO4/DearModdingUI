#include "ActionDecoding.h"

#include "JsonReading.h"
#include "../support/TypedText.h"

#include <nlohmann/json.hpp>

#include <utility>

namespace DearModdingUI::MCM::detail
{
	namespace
	{
		// MCM passes {value} in the type its source stores. Globals are floats.
		[[nodiscard]] SourceValueKind ValueKind(
			const std::optional<SourceType>& a_source) noexcept
		{
			if (!a_source)
				return SourceValueKind::kNone;
			return a_source->family == SourceFamily::kGlobal &&
					a_source->value == SourceValueKind::kNone ?
				SourceValueKind::kFloat :
				a_source->value;
		}

		[[nodiscard]] std::optional<ActionArgument> DecodeActionArgument(
			const nlohmann::json& a_value,
			SourceValueKind a_valueKind,
			std::string a_location,
			Diagnostics& a_diagnostics)
		{
			if (!a_value.is_string())
			{
				auto scalar = ReadJsonScalar(
					a_value,
					std::move(a_location),
					a_diagnostics);
				if (!scalar)
					return std::nullopt;
				return std::visit(
					[](auto a_scalar) -> ActionArgument {
						return std::move(a_scalar);
					},
					std::move(*scalar));
			}

			auto value = a_value.get<std::string>();
			auto type = SourceValueKind::kNone;
			if (value.size() >= 3 && value.front() == '{' &&
				value[2] == '}')
			{
				switch (value[1])
				{
				case 'i':
					type = SourceValueKind::kInt;
					break;
				case 'f':
					type = SourceValueKind::kFloat;
					break;
				case 'b':
					type = SourceValueKind::kBool;
					break;
				case 's':
					type = SourceValueKind::kString;
					break;
				default:
					break;
				}
				if (type != SourceValueKind::kNone)
					value.erase(0, 3);
			}
			if (value == "{value}")
				return ActionArgument{ ValueArgument{
					type == SourceValueKind::kNone ? a_valueKind : type } };
			if (value.find("{value}") != std::string::npos)
			{
				return ActionArgument{
					ValueTemplateArgument{ std::move(value), type }
				};
			}
			if (auto parsed = ParseTypedText(type, value))
				return std::visit(
					[](auto a_scalar) -> ActionArgument { return a_scalar; },
					std::move(*parsed));
			a_diagnostics.Add(
				DiagnosticSeverity::kWarning,
				std::move(a_location),
				"invalid typed action argument");
			return std::nullopt;
		}

		// Empty when an argument is unreadable; the function must not run without it.
		[[nodiscard]] std::optional<std::vector<ActionArgument>> DecodeActionArguments(
			const nlohmann::json& a_action,
			SourceValueKind a_valueKind,
			const std::string& a_location,
			Diagnostics& a_diagnostics)
		{
			std::vector<ActionArgument> result;
			const auto params = a_action.find("params");
			if (params == a_action.end())
				return result;
			if (!params->is_array())
			{
				a_diagnostics.Add(
					DiagnosticSeverity::kError,
					a_location + ".params",
					"expected an array");
				return std::nullopt;
			}
			for (size_t index = 0; index < params->size(); ++index)
			{
				auto argument = DecodeActionArgument(
					(*params)[index],
					a_valueKind,
					a_location + ".params[" + std::to_string(index) + "]",
					a_diagnostics);
				if (!argument)
					return std::nullopt;
				result.push_back(std::move(*argument));
			}
			return result;
		}
	}

	std::optional<Action> DecodeAction(
		const nlohmann::json& a_action,
		const std::optional<SourceType>& a_source,
		const std::string& a_location,
		Diagnostics& a_diagnostics)
	{
		if (!a_action.is_object())
		{
			a_diagnostics.Add(
				DiagnosticSeverity::kError,
				a_location,
				"expected an action object");
			return std::nullopt;
		}
		const auto type = ReadJsonString(
			a_action,
			"type",
			a_location,
			true,
			a_diagnostics);
		if (!type)
			return std::nullopt;
		auto arguments =
			DecodeActionArguments(a_action, ValueKind(a_source), a_location, a_diagnostics);
		if (!arguments)
			return std::nullopt;
		const auto readString = [&](
			std::string_view a_name,
			bool a_required = false) {
			return ReadJsonString(
				a_action,
				a_name,
				a_location,
				a_required,
				a_diagnostics);
		};
		if (*type == "CallFunction")
		{
			return Action{ CallFunctionAction{
				readString("form", true).value_or(std::string{}),
				readString("scriptName"),
				readString("function", true).value_or(std::string{}),
				std::move(*arguments)
			} };
		}
		if (*type == "CallGlobalFunction")
		{
			return Action{ CallGlobalFunctionAction{
				readString("script", true).value_or(std::string{}),
				readString("function", true).value_or(std::string{}),
				std::move(*arguments)
			} };
		}
		if (*type == "CallExternalFunction")
		{
			return Action{ CallExternalFunctionAction{
				readString("plugin", true).value_or(std::string{}),
				readString("function", true).value_or(std::string{}),
				std::move(*arguments)
			} };
		}
		if (*type == "RunConsoleCommand")
		{
			return Action{ RunConsoleCommandAction{
				readString("command", true).value_or(std::string{})
			} };
		}
		if (*type == "SendEvent")
		{
			auto event = readString("event");
			if (!event)
				event = readString("eventName", true);
			return Action{ SendEventAction{
				event.value_or(std::string{}),
				std::move(*arguments)
			} };
		}
		a_diagnostics.Add(
			DiagnosticSeverity::kWarning,
			a_location + ".type",
			"unknown MCM action type '" + *type + "'");
		return std::nullopt;
	}
}
