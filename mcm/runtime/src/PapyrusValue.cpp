#include <DearModdingUI/MCM/PapyrusValue.h>

#include <DearModdingUI/MCM/GlobalValue.h>

#include <RE/B/BSScriptUtil.h>

#include <charconv>
#include <cmath>
#include <limits>
#include <utility>

namespace DearModdingUI::MCM
{
	namespace
	{
		// Choices over non-string sources hold their option index as text.
		[[nodiscard]] std::optional<double> NumberOf(const dmui::SettingValue& a_value) noexcept
		{
			return std::visit(
				[]<class T>(const T& a_held) -> std::optional<double> {
					if constexpr (std::same_as<T, std::string>)
					{
						double parsed{};
						const auto* const end = a_held.data() + a_held.size();
						const auto result = std::from_chars(a_held.data(), end, parsed);
						if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(parsed))
							return std::nullopt;
						return parsed;
					}
					else
						return static_cast<double>(a_held);
				},
				a_value);
		}
	}

	PapyrusResultCallback::PapyrusResultCallback(
		Function a_function,
		CancelFunction a_cancel) :
		function_(std::move(a_function)),
		cancel_(std::move(a_cancel))
	{}

	void PapyrusResultCallback::CallQueued() {}
	void PapyrusResultCallback::CallCanceled()
	{
		if (cancel_)
			cancel_();
		else
			function_({});
	}
	void PapyrusResultCallback::StartMultiDispatch() {}
	void PapyrusResultCallback::EndMultiDispatch() {}

	void PapyrusResultCallback::operator()(RE::BSScript::Variable a_result)
	{
		function_(std::move(a_result));
	}

	std::optional<RE::BSScript::Variable> ToPapyrus(
		const dmui::SettingValue& a_value,
		SourceValueKind a_kind)
	{
		RE::BSScript::Variable result;
		if (a_kind == SourceValueKind::kString)
		{
			const auto* text = std::get_if<std::string>(&a_value);
			if (!text)
				return std::nullopt;
			result = RE::BSFixedString{ *text };
			return result;
		}

		// MCM converts between a control's value and the stored number or switch.
		const auto number = NumberOf(a_value);
		if (!number)
			return std::nullopt;
		switch (a_kind)
		{
		case SourceValueKind::kBool:
			result = *number != 0.0;
			return result;
		case SourceValueKind::kInt:
			if (std::trunc(*number) != *number ||
				*number < (std::numeric_limits<int32_t>::min)() ||
				*number > (std::numeric_limits<int32_t>::max)())
				return std::nullopt;
			result = static_cast<int32_t>(*number);
			return result;
		case SourceValueKind::kFloat:
			if (std::abs(*number) > (std::numeric_limits<float>::max)())
				return std::nullopt;
			result = static_cast<float>(*number);
			return result;
		default:
			return std::nullopt;
		}
	}

	std::optional<dmui::SettingValue> FromPapyrus(
		const RE::BSScript::Variable& a_value,
		const dmui::SettingValue& a_target)
	{
		if (a_value.is<RE::BSFixedString>())
			return std::holds_alternative<std::string>(a_target) ?
				std::optional{ dmui::SettingValue{ std::string{
					RE::BSScript::get<RE::BSFixedString>(a_value).c_str() } } } :
				std::nullopt;
		if (a_value.is<bool>())
			return GlobalToSettingValue(RE::BSScript::get<bool>(a_value) ? 1.0f : 0.0f, a_target);
		if (a_value.is<float>())
			return GlobalToSettingValue(RE::BSScript::get<float>(a_value), a_target);
		if (!a_value.is<int32_t>())
			return std::nullopt;
		const auto value = RE::BSScript::get<int32_t>(a_value);
		return std::visit(
			[value]<class T>(const T&) -> std::optional<dmui::SettingValue> {
				if constexpr (std::same_as<T, bool>)
					return value != 0;
				else if constexpr (std::same_as<T, std::string>)
					return std::to_string(value);
				else if constexpr (std::same_as<T, uint64_t>)
					return value >= 0 ?
						std::optional{ dmui::SettingValue{ static_cast<uint64_t>(value) } } :
						std::nullopt;
				else
					return static_cast<T>(value);
			},
			a_target);
	}
}
