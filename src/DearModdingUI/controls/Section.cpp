#include <DearModdingUI/controls/Section.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>

#include <cfloat>
#include <cmath>

namespace DearModdingUI
{
	namespace
	{
		thread_local uint32_t s_depth{};
		thread_local float s_contentStartY{};
	}

	void MarkSectionContentStart() noexcept
	{
		s_contentStartY = ImGui::GetCursorScreenPos().y;
	}

	bool BeginSection(const SectionSpec& a_section) noexcept
	{
		const auto* id = a_section.id ? a_section.id : "";
		const auto* title = a_section.title ? a_section.title : "";
		if (std::abs(ImGui::GetCursorScreenPos().y - s_contentStartY) > 0.5f)
			Theme::SectionSpacing();

		const auto plain = title[0] == '\0' && a_section.glyph == 0 && !a_section.count;
		// The host keeps the open state, under the id scopes around the section.
		bool* expanded = a_section.collapsible && !plain ?
			ImGui::GetStateStorage()->GetBoolRef(ImGui::GetID(id), !a_section.startCollapsed) :
			nullptr;
		if (plain)
			ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, SeparatorThickness());
		else
			DrawRuledHeading({
				.key = id,
				.text = title,
				.glyph = a_section.glyph,
				.count = a_section.count,
				.expanded = expanded,
				.ruleStyle = s_depth == 0 ?
					RuledHeadingRuleStyle::kSection :
					RuledHeadingRuleStyle::kSubordinate
			});

		ImGui::PushID(id);
		++s_depth;
		MarkSectionContentStart();
		return !expanded || *expanded;
	}

	void EndSection() noexcept
	{
		--s_depth;
		ImGui::PopID();
		// A sibling never starts where this one's contents did, even collapsed.
		s_contentStartY = -FLT_MAX;
	}
}
