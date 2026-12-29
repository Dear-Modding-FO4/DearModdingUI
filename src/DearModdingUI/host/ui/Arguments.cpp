#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/IconResolver.h>

namespace DearModdingUI::UI
{
	Translated::Translated(std::string_view a_text) :
		m_view(a_text),
		m_iconTitle(a_text)
	{
		const auto* found = Localization::FindTranslation(PageClientId(), a_text);
		if (!found)
			return;
		m_view = *found;
		m_changed = true;
		if (const auto* english = Localization::FindEnglish(PageClientId(), a_text))
			m_iconTitle = *english;
	}

	char32_t ResolveIcon(std::string_view a_name, std::string_view a_title)
	{
		return a_name == "none" ?
			char32_t{} :
			ResolveIconSelection(a_name, a_title).GlyphOr({});
	}
}
