#pragma once

#include "Scopes.h"

#include <DearModdingUI/API.h>
#include <Support/BoundedString.h>
#include <Support/SizedStruct.h>
#include <Support/Utf8.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <string>
#include <string_view>

// What every UI call does with the client's arguments.
namespace DearModdingUI::UI
{
	inline constexpr size_t kMaxIdBytes{ 256 };
	inline constexpr size_t kMaxLabelBytes{ 1024 };
	inline constexpr size_t kMaxIconBytes{ 128 };
	inline constexpr size_t kMaxTextBytes{ 1u << 20 };
	inline constexpr size_t kMaxClipboardBytes{ 1u << 24 };

	// Runs a_body, which may throw, and reports what it threw as a result.
	template <class Body>
	[[nodiscard]] DMUI_Result Guarded(Body&& a_body) noexcept
	{
		try
		{
			return a_body();
		}
		catch (const std::bad_alloc&)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
		catch (...)
		{
			return DMUI_RESULT_CALLBACK_FAILED;
		}
	}

	// A begin that throws still opens its scope, hidden, so its end balances.
	template <class Body>
	[[nodiscard]] DMUI_Result GuardedBegin(Scope a_kind, Body&& a_body) noexcept
	{
		try
		{
			return a_body();
		}
		catch (const std::bad_alloc&)
		{
			return OpenHiddenScope(a_kind, DMUI_RESULT_RESOURCE_EXHAUSTED);
		}
		catch (...)
		{
			return OpenHiddenScope(a_kind, DMUI_RESULT_CALLBACK_FAILED);
		}
	}

	// UTF-8 within a_limit, null only when optional; else INVALID_DESCRIPTOR.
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

	// Text of a stated length, which may be null when empty.
	[[nodiscard]] inline std::optional<std::string_view> ReadText(
		const char* a_text,
		size_t a_length,
		size_t a_limit) noexcept
	{
		if (a_length == 0)
			return std::string_view{};
		if (!a_text || a_length > a_limit || !Support::IsValidUtf8(a_text, a_length))
			return std::nullopt;
		return std::string_view{ a_text, a_length };
	}

	// An optional options struct: null is every default, a short one is nothing.
	template <Support::SizedStruct T>
	[[nodiscard]] std::optional<T> ReadOptions(const T* a_options) noexcept
	{
		if (!a_options)
			return Support::MakeSized<T>();
		return Support::ReadSized(a_options);
	}

	[[nodiscard]] inline bool IsFinite(const DMUI_Vec2& a_value) noexcept
	{
		return std::isfinite(a_value.x) && std::isfinite(a_value.y);
	}

	// Sets a flag the client reads back to zero; false for a null pointer.
	[[nodiscard]] inline bool Clear(uint32_t* a_out) noexcept
	{
		if (!a_out)
			return false;
		*a_out = 0;
		return true;
	}

	// Resolves a whole "$key": the drawing client's translation, then the host's.
	class Translated
	{
	public:
		explicit Translated(std::string_view a_text);

		Translated(const Translated&) = delete;
		Translated& operator=(const Translated&) = delete;

		[[nodiscard]] std::string_view View() const noexcept { return m_view; }
		// Only for text that was NUL-terminated as passed; never null.
		[[nodiscard]] const char* CStr() const noexcept
		{
			if (!m_owned.empty())
				return m_owned.c_str();
			return m_view.data() ? m_view.data() : "";
		}

		// The English of a "$key", so the icon ignores the language.
		[[nodiscard]] std::string_view IconTitle() const noexcept
		{
			return m_english.empty() ? m_original : std::string_view{ m_english };
		}

	private:
		std::string m_owned;
		std::string m_english;
		std::string_view m_original;
		std::string_view m_view;
	};

	// "none" is no icon; an empty or unknown name is picked from a_title.
	[[nodiscard]] char32_t ResolveIcon(std::string_view a_name, std::string_view a_title);
}
