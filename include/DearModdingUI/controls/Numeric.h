#pragma once

#include <DearModdingUI/API.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace DearModdingUI
{
	inline constexpr size_t kMaxNumericFormatBytes{ 63 };
	inline constexpr size_t kMaxNumericUnitBytes{ 31 };

	// Numbers, flags, and finiteness; the strings are not checked.
	[[nodiscard]] DMUI_Result ValidateNumeric(
		const DMUI_NumericDescriptor& a_numeric) noexcept;
	[[nodiscard]] DMUI_Result ValidateVector(
		const DMUI_VectorDescriptor& a_vector) noexcept;

	// Rebuilds a printf-style format with one conversion for the argument width
	// ImGui formats, and appends the escaped unit. Empty when the format is
	// malformed or does not fit the type.
	[[nodiscard]] std::optional<std::string> BuildNumericFormat(
		std::string_view a_format,
		std::string_view a_unit,
		DMUI_NumericType a_type);

	// Draws at the cursor across the width given. The descriptor must have
	// passed its Validate and have a format BuildNumericFormat accepts; a null
	// format or unit is none.
	[[nodiscard]] DMUI_NumericResult DrawNumeric(
		const DMUI_NumericDescriptor& a_numeric);
	[[nodiscard]] DMUI_VectorResult DrawVector(
		const DMUI_VectorDescriptor& a_vector);
}
