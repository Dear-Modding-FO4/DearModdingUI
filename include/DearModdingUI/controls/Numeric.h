#pragma once

#include <DearModdingUI/API.h>

#include <cstddef>
#include <string_view>

namespace DearModdingUI
{
	inline constexpr size_t kMaxNumericFormatBytes{ 63 };
	inline constexpr size_t kMaxNumericUnitBytes{ 31 };

	// A bad format is INVALID_DESCRIPTOR; any other failure is INVALID_ARGUMENT.
	[[nodiscard]] DMUI_Result ValidateNumeric(
		const DMUI_NumericDescriptor& a_numeric,
		std::string_view a_format,
		std::string_view a_unit);
	[[nodiscard]] DMUI_Result ValidateVector(
		const DMUI_VectorDescriptor& a_vector,
		std::string_view a_format,
		std::string_view a_unit);

	// Fills the available width; needs a descriptor that passed its Validate.
	[[nodiscard]] DMUI_NumericResult DrawNumeric(
		const DMUI_NumericDescriptor& a_numeric);
	[[nodiscard]] DMUI_VectorResult DrawVector(
		const DMUI_VectorDescriptor& a_vector);
}
