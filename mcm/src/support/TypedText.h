#pragma once

#include <DearModdingUI/MCM/Compatibility.h>

#include <charconv>
#include <cmath>

namespace DearModdingUI::MCM::detail
{
	template <class T, class... Format>
	[[nodiscard]] std::optional<T> ParseNumber(std::string_view a_text, Format... a_format) noexcept
	{
		T value{};
		const auto* end = a_text.data() + a_text.size();
		const auto parsed = std::from_chars(a_text.data(), end, value, a_format...);
		return parsed.ec == std::errc{} && parsed.ptr == end ? std::optional{ value } : std::nullopt;
	}

	// ActionScript's int() truncates decimals and reads hexadecimal form ids.
	[[nodiscard]] inline std::optional<int64_t> ParseInteger(std::string_view a_text) noexcept
	{
		if (a_text.starts_with("0x") || a_text.starts_with("0X"))
		{
			const auto value = ParseNumber<uint32_t>(a_text.substr(2), 16);
			return value ? std::optional{ static_cast<int64_t>(*value) } : std::nullopt;
		}
		if (const auto value = ParseNumber<int64_t>(a_text))
			return value;
		const auto value = ParseNumber<double>(a_text);
		return value && *value >= -0x1p63 && *value < 0x1p63 ?
			std::optional{ static_cast<int64_t>(*value) } : std::nullopt;
	}

	[[nodiscard]] inline std::optional<Scalar> ParseTypedText(
		SourceValueKind a_kind, std::string_view a_text)
	{
		switch (a_kind)
		{
		case SourceValueKind::kBool:
			if (a_text == "true" || a_text == "false")
				return Scalar{ a_text == "true" };
			if (const auto value = ParseInteger(a_text))
				return Scalar{ *value != 0 };
			return std::nullopt;
		case SourceValueKind::kInt:
			if (const auto value = ParseInteger(a_text))
				return Scalar{ *value };
			return std::nullopt;
		case SourceValueKind::kFloat:
			if (const auto value = ParseNumber<double>(a_text); value && std::isfinite(*value))
				return Scalar{ *value };
			return std::nullopt;
		case SourceValueKind::kString:
		case SourceValueKind::kNone:
			break;
		}
		return Scalar{ std::string{ a_text } };
	}
}
