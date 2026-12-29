#include <DearModdingUI/controls/Tooltip.h>

namespace DearModdingUI::Tooltip
{
	bool IsDueForLastItem() noexcept
	{
		return ImGui::IsItemHovered(kItemHoverFlags);
	}

	bool IsDueOrNavigated() noexcept
	{
		// A click focuses an item too, but shows no cursor on it.
		return IsDueForLastItem() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
	}

	bool BeginItem() noexcept
	{
		return IsDueForLastItem() && ImGui::BeginTooltip();
	}

	void Item(std::string_view a_text) noexcept
	{
		if (a_text.empty() || !BeginItem())
			return;
		ImGui::TextUnformatted(a_text.data(), a_text.data() + a_text.size());
		ImGui::EndTooltip();
	}
}
