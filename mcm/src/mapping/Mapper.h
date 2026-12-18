#pragma once

#include <DearModdingUI/MCM/Compatibility.h>

namespace DearModdingUI::MCM::detail
{
	struct MenuTranslations;

	[[nodiscard]] std::string MakeIdentifier(
		std::string_view a_text,
		std::string_view a_fallback);

	void MapConfiguration(
		const Configuration& a_configuration,
		std::string_view a_source,
		std::string& a_displayName,
		std::vector<MappedPage>& a_pages,
		std::vector<Diagnostic>& a_diagnostics,
		const TextResolver& a_textResolver,
		const MenuTranslations& a_translations,
		const Support::TextCatalog& a_catalog,
		const RequirementContext& a_context);
}
