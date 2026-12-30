#pragma once

#include <DearModdingUI/navigation/Navigation.h>

#include <map>
#include <optional>
#include <string>

namespace DearModdingUI
{
	struct HostPageViewState
	{
		std::map<std::string, bool> diagnosticExpansion;
	};

	// Returns the host page the player asked to open.
	[[nodiscard]] std::optional<HostPageKind> DrawHostPage(
		HostPageKind a_page,
		HostPageViewState& a_state) noexcept;
}
