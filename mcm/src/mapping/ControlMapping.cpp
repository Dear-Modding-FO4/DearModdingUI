#include "ControlMapping.h"

#include "../support/SliderNormalization.h"

#include <cctype>
#include <cmath>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>

namespace DearModdingUI::MCM::detail
{
	namespace
	{
		[[nodiscard]] std::optional<double> DoubleValue(
			const Scalar& a_value) noexcept
		{
			return std::visit(
				[](const auto& a_scalar) -> std::optional<double> {
					using T = std::remove_cvref_t<decltype(a_scalar)>;
					if constexpr (
						std::same_as<T, int64_t> ||
						std::same_as<T, uint64_t> ||
						std::same_as<T, double>)
						return static_cast<double>(a_scalar);
					else
						return std::nullopt;
				},
				a_value);
		}

		[[nodiscard]] std::optional<int64_t> SignedValue(
			const Scalar& a_value) noexcept
		{
			return std::visit(
				[](const auto& a_scalar) -> std::optional<int64_t> {
					using T = std::remove_cvref_t<decltype(a_scalar)>;
					if constexpr (std::same_as<T, int64_t>)
					{
						return a_scalar;
					}
					else if constexpr (std::same_as<T, uint64_t>)
					{
						if (a_scalar <= static_cast<uint64_t>(
								(std::numeric_limits<int64_t>::max)()))
							return static_cast<int64_t>(a_scalar);
						return std::nullopt;
					}
					else if constexpr (std::same_as<T, double>)
					{
						if (std::isfinite(a_scalar) &&
							std::trunc(a_scalar) == a_scalar &&
							a_scalar >= -0x1p63 &&
							a_scalar < 0x1p63)
							return static_cast<int64_t>(a_scalar);
						return std::nullopt;
					}
					else
					{
						return std::nullopt;
					}
				},
				a_value);
		}

		[[nodiscard]] std::optional<int64_t> SignedBound(
			const std::optional<double>& a_value) noexcept
		{
			if (!a_value ||
				!std::isfinite(*a_value) ||
				std::trunc(*a_value) != *a_value ||
				*a_value < -0x1p63 ||
				*a_value >= 0x1p63)
				return std::nullopt;
			return static_cast<int64_t>(*a_value);
		}

		// Exactly one conversion of a_conversions; "%%" is a literal.
		[[nodiscard]] bool IsPrintfFormat(
			std::string_view a_format,
			std::string_view a_conversions) noexcept
		{
			constexpr std::string_view kFlags{ "-+ #0" };
			constexpr std::string_view kLength{ "hljztL" };
			const auto skip = [&](auto a_accept) {
				return [&, a_accept](size_t& a_index) {
					while (a_index < a_format.size() &&
						a_accept(a_format[a_index]))
						++a_index;
				};
			};
			const auto skipFlags = skip([&](char a_c) { return kFlags.contains(a_c); });
			const auto skipDigits = skip([](char a_c) {
				return std::isdigit(static_cast<unsigned char>(a_c)) != 0;
			});
			const auto skipLength = skip([&](char a_c) { return kLength.contains(a_c); });

			auto converted = false;
			for (size_t index = 0; index < a_format.size(); ++index)
			{
				if (a_format[index] != '%')
					continue;
				if (++index == a_format.size())
					return false;
				if (a_format[index] == '%')
					continue;
				if (converted)
					return false;
				skipFlags(index);
				skipDigits(index);
				if (index < a_format.size() && a_format[index] == '.')
				{
					++index;
					skipDigits(index);
				}
				skipLength(index);
				if (index == a_format.size() ||
					!a_conversions.contains(a_format[index]))
					return false;
				converted = true;
			}
			return converted;
		}

		[[nodiscard]] bool AcceptFormat(
			const std::string& a_format,
			std::string_view a_conversions,
			const std::string& a_location,
			Diagnostics& a_diagnostics)
		{
			if (IsPrintfFormat(a_format, a_conversions))
				return true;
			a_diagnostics.Add(
				DiagnosticSeverity::kWarning,
				a_location + ".valueOptions.format",
				"format is not a printf format for this value and was ignored");
			return false;
		}
	}

	bool UsesSignedNumbers(const Control& a_control)
	{
		return a_control.valueOptions &&
			a_control.valueOptions->sourceType &&
			a_control.valueOptions->sourceType->value ==
				SourceValueKind::kInt;
	}

	bool HasValidIntegerSliderParameters(
		const Control& a_control) noexcept
	{
		if (a_control.type != ControlType::kSlider ||
			!UsesSignedNumbers(a_control) ||
			!a_control.valueOptions)
			return true;
		const auto& options = *a_control.valueOptions;
		if (options.sliderDefaultsApplied)
			return true;
		const auto minimum = SignedBound(options.minimum);
		const auto maximum = SignedBound(options.maximum);
		const auto step = SignedBound(options.step);
		return minimum && maximum && step && *step > 0;
	}

	void MapCheckboxDefault(
		const Control& a_control,
		MappedRow& a_row,
		Diagnostics& a_diagnostics)
	{
		auto value = false;
		if (a_control.valueOptions &&
			a_control.valueOptions->defaultValue)
		{
			const auto& declared =
				*a_control.valueOptions->defaultValue;
			if (const auto boolean = std::get_if<bool>(&declared))
			{
				value = *boolean;
			}
			else if (const auto number = DoubleValue(declared);
				number && (*number == 0.0 || *number == 1.0))
			{
				value = *number != 0.0;
			}
			else
			{
				a_diagnostics.Add(
					DiagnosticSeverity::kWarning,
					a_control.location + ".valueOptions.default",
					"checkbox default is not boolean");
			}
		}
		a_row.defaultValue = value;
		a_row.control = ToggleControl{};
	}

	void MapDoubleControl(
		const Control& a_control,
		MappedRow& a_row,
		Diagnostics& a_diagnostics,
		bool a_normalizeSlider)
	{
		DoubleControl mapped;
		if (a_control.valueOptions)
		{
			const auto& options = *a_control.valueOptions;
			mapped.minimum = options.minimum;
			mapped.maximum = options.maximum;
			if (options.format &&
				AcceptFormat(
					*options.format,
					"fFeEgG",
					a_control.location,
					a_diagnostics))
				mapped.format = *options.format;
			if (options.step &&
				std::isfinite(*options.step) &&
				*options.step > 0.0 &&
				(!options.minimum || std::isfinite(*options.minimum)))
			{
				if (a_normalizeSlider && options.minimum && options.maximum)
				{
					a_row.sliderNormalization =
						DoubleSliderNormalization{
							*options.minimum,
							*options.maximum,
							*options.step
						};
				}
				else
				{
					mapped.quantization = NumericQuantization<double>{
						*options.step,
						a_control.type == ControlType::kSlider ?
							0.0 :
							options.minimum.value_or(0.0)
					};
				}
			}
			else if (options.step)
			{
				a_diagnostics.Add(
					DiagnosticSeverity::kWarning,
					a_control.location + ".valueOptions.step",
					"numeric setting has a non-positive or non-finite step or origin");
			}
			if (options.defaultValue)
			{
				if (const auto value = DoubleValue(*options.defaultValue))
					a_row.defaultValue = *value;
				else
				{
					a_diagnostics.Add(
						DiagnosticSeverity::kWarning,
						a_control.location + ".valueOptions.default",
						"numeric default is not a number");
					a_row.defaultValue = 0.0;
				}
			}
			else
			{
				a_row.defaultValue = 0.0;
			}
		}
		else
		{
			a_row.defaultValue = 0.0;
		}
		if (a_row.sliderNormalization)
			a_row.defaultValue = NormalizeSliderValue(
				*a_row.sliderNormalization,
				a_row.defaultValue);
		a_row.control = std::move(mapped);
	}

	void MapSignedControl(
		const Control& a_control,
		MappedRow& a_row,
		Diagnostics& a_diagnostics,
		bool a_normalizeSlider)
	{
		SignedControl mapped;
		if (a_control.valueOptions)
		{
			const auto& options = *a_control.valueOptions;
			const auto minimum = SignedBound(options.minimum);
			const auto maximum = SignedBound(options.maximum);
			mapped.minimum = minimum;
			mapped.maximum = maximum;
			if (options.minimum && !minimum)
			{
				a_diagnostics.Add(
					DiagnosticSeverity::kWarning,
					a_control.location + ".valueOptions.min",
					"integer setting has a non-integral or out-of-range minimum");
			}
			if (options.maximum && !maximum)
			{
				a_diagnostics.Add(
					DiagnosticSeverity::kWarning,
					a_control.location + ".valueOptions.max",
					"integer setting has a non-integral or out-of-range maximum");
			}
			if (options.format &&
				AcceptFormat(
					*options.format,
					"diuxX",
					a_control.location,
					a_diagnostics))
				mapped.format = *options.format;
			auto step = SignedBound(options.step);
			if (a_control.type == ControlType::kSlider &&
				options.sliderDefaultsApplied)
				step = int64_t{ 1 };
			if (step && *step > 0 && (!options.minimum || minimum))
			{
				if (a_normalizeSlider && minimum && maximum)
				{
					a_row.sliderNormalization =
						SignedSliderNormalization{
							*minimum,
							*maximum,
							*step
						};
				}
				else
				{
					mapped.quantization = NumericQuantization<int64_t>{
						*step,
						a_control.type == ControlType::kSlider ?
							0 :
							minimum.value_or(0)
					};
				}
			}
			else if (options.step)
			{
				a_diagnostics.Add(
					DiagnosticSeverity::kWarning,
					a_control.location + ".valueOptions.step",
					"integer setting has an invalid step or quantization origin");
			}
			if (options.defaultValue)
			{
				if (const auto value = SignedValue(*options.defaultValue))
					a_row.defaultValue = *value;
				else
				{
					a_diagnostics.Add(
						DiagnosticSeverity::kWarning,
						a_control.location + ".valueOptions.default",
						"integer default is not an integral 64-bit value");
					a_row.defaultValue = int64_t{};
				}
			}
			else
			{
				a_row.defaultValue = int64_t{};
			}
		}
		else
		{
			a_row.defaultValue = int64_t{};
		}
		if (a_row.sliderNormalization)
			a_row.defaultValue = NormalizeSliderValue(
				*a_row.sliderNormalization,
				a_row.defaultValue);
		a_row.control = std::move(mapped);
	}
}
