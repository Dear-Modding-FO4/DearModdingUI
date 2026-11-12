#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace DearModdingUI
{
	struct FaqRowEntry
	{
		std::string_view question;
		std::string_view answer;
		// Keeps the entry's open state; the entry's position when empty.
		std::string_view id;
	};

	// The host keeps each entry's open state by a_id and the entry's id.
	void DrawFaq(
		const char* a_id,
		std::span<const FaqRowEntry> a_entries) noexcept;

	[[nodiscard]] inline std::string BuildFaqExpansionKey(
		std::string_view a_id,
		std::string_view a_entryId)
	{
		std::string key{ a_id };
		key.push_back('\x1F');
		key.append(a_entryId);
		return key;
	}
}
