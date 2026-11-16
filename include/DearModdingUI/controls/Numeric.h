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

	// Bounds a_type can hold, in order; null for a bound that is not set.
	[[nodiscard]] bool ValidNumericBounds(
		DMUI_NumericType a_type,
		const DMUI_NumericValue* a_minimum,
		const DMUI_NumericValue* a_maximum) noexcept;

	// A value of a_type as memory holds it; the size is zero for an unknown type.
	[[nodiscard]] size_t NumericSize(DMUI_NumericType a_type) noexcept;
	[[nodiscard]] DMUI_NumericValue LoadNumeric(DMUI_NumericType a_type, const void* a_memory) noexcept;
	void StoreNumeric(DMUI_NumericType a_type, void* a_memory, const DMUI_NumericValue& a_value) noexcept;
	// Negative, zero, or positive as a_left is below, equal to, or above a_right.
	[[nodiscard]] int CompareNumeric(
		DMUI_NumericType a_type,
		const DMUI_NumericValue& a_left,
		const DMUI_NumericValue& a_right) noexcept;

	// Fills the available width; needs a descriptor that passed its Validate.
	[[nodiscard]] DMUI_NumericResult DrawNumeric(
		const DMUI_NumericDescriptor& a_numeric);
	[[nodiscard]] DMUI_VectorResult DrawVector(
		const DMUI_VectorDescriptor& a_vector);
}
