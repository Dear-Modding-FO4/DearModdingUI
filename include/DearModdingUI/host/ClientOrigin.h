#pragma once

#include <string_view>

namespace DearModdingUI
{
	// The sidebar and Health list each origin under its own heading.
	enum class ClientOrigin
	{
		kMod,
		kMCM
	};

	// Lists a registered client under the MCM heading.
	void MarkMCMClient(std::string_view a_id) noexcept;
}
