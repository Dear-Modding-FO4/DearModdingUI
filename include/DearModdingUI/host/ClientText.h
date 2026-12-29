#pragma once

#include <Support/BoundedString.h>
#include <Support/Utf8.h>

#include <cstddef>
#include <optional>
#include <string_view>

// How the host reads the text a client passes it.
namespace DearModdingUI
{
	inline constexpr size_t kMaxIdBytes{ 256 };
	inline constexpr size_t kMaxLabelBytes{ 1024 };
	inline constexpr size_t kMaxHelpBytes{ 16384 };

	// UTF-8 within a_limit, null only when optional.
	[[nodiscard]] inline std::optional<std::string_view> ReadString(
		const char* a_text,
		size_t a_limit,
		bool a_optional) noexcept
	{
		const auto text = Support::ReadBoundedString(a_text, a_limit, a_optional);
		return text && (text->empty() || Support::IsValidUtf8(text->data(), text->size())) ?
			text :
			std::nullopt;
	}

	[[nodiscard]] inline std::string_view TextOrEmpty(const char* a_text) noexcept
	{
		return a_text ? std::string_view{ a_text } : std::string_view{};
	}
}
