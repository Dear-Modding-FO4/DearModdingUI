#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/IconResolver.h>

namespace DearModdingUI::UI
{
	Translated::Translated(std::string_view a_text) :
		m_original(a_text),
		m_view(a_text)
	{
		if (!Localization::IsTextKey(a_text))
			return;
		const auto owner = PageClientId();
		const auto* found = Localization::FindTranslation(owner, a_text);
		if (!found)
			found = Localization::FindTranslation(Localization::kHostOwner, a_text);
		if (!found || found->empty())
			return;
		m_owned = *found;
		m_view = m_owned;
		const auto* english = Localization::FindEnglish(owner, a_text);
		if (!english)
			english = Localization::FindEnglish(Localization::kHostOwner, a_text);
		if (english)
			m_english = *english;
	}

	char32_t ResolveIcon(std::string_view a_name, std::string_view a_title)
	{
		return a_name == "none" ?
			char32_t{} :
			ResolveIconSelection(a_name, a_title).GlyphOr({});
	}
}
