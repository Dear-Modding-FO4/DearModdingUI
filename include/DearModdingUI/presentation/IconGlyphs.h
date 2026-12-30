#pragma once

#include <cstdint>
#include <limits>
#include <type_traits>

namespace DearModdingUI
{
	namespace PhosphorGlyph
	{
		inline constexpr char32_t kFirstPrivateUse{ 0xE000 };
		inline constexpr char32_t kLastPrivateUse{ 0xEE82 };
		inline constexpr char32_t kQuestion{ 0xE3E8 };
		inline constexpr char32_t kArrowsClockwise{ 0xE094 };
		inline constexpr char32_t kCaretDown{ 0xE136 };
		inline constexpr char32_t kCaretUp{ 0xE13C };
		inline constexpr char32_t kClipboardText{ 0xE198 };
		inline constexpr char32_t kGear{ 0xE270 };
		inline constexpr char32_t kTrash{ 0xE4A6 };
		inline constexpr char32_t kX{ 0xE4F6 };
		inline constexpr char32_t kXCircle{ 0xE4F8 };
		inline constexpr char32_t kPuzzlePiece{ 0xE596 };
		inline constexpr char32_t kTerminalWindow{ 0xEAE8 };
		inline constexpr char32_t kSquaresFour{ 0xE464 };
		inline constexpr char32_t kFiles{ 0xE710 };
	}

	// Logos Phosphor lacks, from the embedded BrandIcons.ttf.
	namespace BrandGlyph
	{
		inline constexpr char32_t kNexusMods{ 0xEF00 };
	}

	[[nodiscard]] constexpr bool IsValidUnicodeScalar(
		char32_t a_glyph) noexcept
	{
		return a_glyph != char32_t{} &&
			a_glyph <= char32_t{ 0x10FFFF } &&
			(a_glyph < char32_t{ 0xD800 } ||
				a_glyph > char32_t{ 0xDFFF });
	}

	template <class Character>
	[[nodiscard]] constexpr bool IsRepresentableIconGlyph(
		char32_t a_glyph) noexcept
	{
		using Value = std::remove_cv_t<Character>;
		static_assert(std::is_integral_v<Value>);
		return IsValidUnicodeScalar(a_glyph) &&
			a_glyph <= static_cast<char32_t>(
				(std::numeric_limits<Value>::max)());
	}
}
