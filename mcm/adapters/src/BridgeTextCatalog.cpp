#include <DearModdingUI/MCM/BridgeTextCatalog.h>

#include <DearModdingUI/Client.h>

namespace DearModdingUI::MCM
{
	namespace
	{
		constexpr const char* kHostOwner{ "DearModdingUI" };

		// Other results may succeed on a later frame, so they are not cached.
		[[nodiscard]] bool IsFinalMiss(DMUI_Result a_result) noexcept
		{
			return a_result == DMUI_RESULT_TEXT_NOT_FOUND ||
				a_result == DMUI_RESULT_UNSUPPORTED_ABI ||
				a_result == DMUI_RESULT_HOST_NOT_INITIALIZED;
		}
	}

	std::optional<std::string_view> BridgeTextCatalog::Find(
		std::string_view a_key) const noexcept
	{
		try
		{
			const std::scoped_lock lock{ mutex_ };
			auto found = entries_.find(a_key);
			if (found == entries_.end())
			{
				const std::string key{ a_key };
				auto text = dmui::ResolveText(kHostOwner, key);
				if (!text && !IsFinalMiss(text.error()))
					return std::nullopt;
				found = entries_.emplace(
					key,
					text ?
						std::optional<std::string>{ std::move(*text) } :
						std::nullopt).first;
			}
			if (!found->second)
				return std::nullopt;
			return std::string_view{ *found->second };
		}
		catch (...)
		{
			return std::nullopt;
		}
	}

	// Bridge text has no plurals; resolveText may answer with English.
	Support::PluralCategory BridgeTextCatalog::Plural(
		uint64_t a_count) const noexcept
	{
		return Support::EnglishCatalog().Plural(a_count);
	}
}
