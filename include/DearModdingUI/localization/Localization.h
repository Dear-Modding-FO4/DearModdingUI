#pragma once

#include <Support/Message.h>

#include <optional>
#include <string>
#include <string_view>

namespace DearModdingUI::Localization
{
	// Owner of the host's own translation files.
	inline constexpr std::string_view kHostOwner{ "DearModdingUI" };

	// Only a whole "$KEY" is a key; text merely containing '$' is literal.
	[[nodiscard]] bool IsTextKey(std::string_view a_text) noexcept;

	// The game reads its INIs after kPostPostLoad; call once they are loaded.
	void EnableGameLanguage() noexcept;

	// Uses a_language instead of the game's sLanguage; for the preview.
	void SetLanguage(std::string_view a_language) noexcept;

	// The active language code, or empty until it is known.
	[[nodiscard]] std::string Language() noexcept;

	// From <owner>_<language>.txt, then <owner>_en.txt, then the host's own
	// two; null if none. What it points to lives for the process.
	[[nodiscard]] const std::string* FindTranslation(
		std::string_view a_owner,
		std::string_view a_key) noexcept;

	// The same from the English files only, whatever the active language.
	[[nodiscard]] const std::string* FindEnglish(
		std::string_view a_owner,
		std::string_view a_key) noexcept;

	// Unknown keys and literal text stay unchanged.
	void Translate(std::string& a_text, std::string_view a_owner);
	[[nodiscard]] std::string English(std::string_view a_text, std::string_view a_owner);

	// a_english must be static; it is returned when no translation exists.
	[[nodiscard]] const char* Text(std::string_view a_key, const char* a_english) noexcept;

	// Shown translated on screen, English in reports.
	[[nodiscard]] inline const char* Text(const Support::Phrase& a_phrase, bool a_localized = true) noexcept
	{
		return a_localized ? Text(a_phrase.key, a_phrase.english) : a_phrase.english;
	}

	// The host's own translations in the active language.
	[[nodiscard]] const Support::TextCatalog& Catalog() noexcept;

	[[nodiscard]] inline std::string Render(const Support::Message& a_message, bool a_localized = true)
	{
		return a_message.Render(a_localized ? Catalog() : Support::EnglishCatalog());
	}

	// A malformed translated template falls back to the English one.
	template <class... Args>
	[[nodiscard]] std::string Format(
		std::string_view a_key,
		const char* a_english,
		const Args&... a_args)
	{
		return Render(Support::Message{ Support::Phrase{ a_key, a_english }, a_args... });
	}

	template <class... Args>
	[[nodiscard]] std::string Format(
		const Support::Phrase& a_phrase,
		bool a_localized,
		const Args&... a_args)
	{
		return Render(Support::Message{ a_phrase, a_args... }, a_localized);
	}
}
