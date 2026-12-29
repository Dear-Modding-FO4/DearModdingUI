#include <DearModdingUI/controls/Section.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>

#include <cfloat>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		struct OpenSection
		{
			// A header held back until the first row inside needs it.
			bool pending{};
			std::string title;
			char32_t glyph{};
			std::optional<size_t> count;
			// Where a collapsible section's open state is kept; else null.
			ImGuiStorage* openStorage{};
			ImGuiID openKey{};
		};

		thread_local std::vector<OpenSection> s_sections;
		thread_local float s_contentStartY{};

		[[nodiscard]] bool IsPlain(const SectionSpec& a_section, const char* a_title) noexcept
		{
			return a_title[0] == '\0' && a_section.glyph == 0 && !a_section.count;
		}

		// Opened with where the host keeps its state, under the id scopes around it.
		[[nodiscard]] OpenSection Opened(const SectionSpec& a_section, const char* a_id) noexcept
		{
			OpenSection section;
			const auto* title = a_section.title ? a_section.title : "";
			if (a_section.collapsible && !IsPlain(a_section, title))
			{
				section.openStorage = ImGui::GetStateStorage();
				section.openKey = ImGui::GetID(a_id);
			}
			return section;
		}

		void DrawHeader(
			const char* a_id,
			const char* a_title,
			char32_t a_glyph,
			std::optional<size_t> a_count,
			bool* a_expanded,
			size_t a_depth) noexcept
		{
			if (!IsSectionContentStart())
				Theme::SectionSpacing();
			if (a_title[0] == '\0' && a_glyph == 0 && !a_count)
				ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal, SeparatorThickness());
			else
				DrawRuledHeading({
					.key = a_id,
					.text = a_title,
					.glyph = a_glyph,
					.count = a_count,
					.expanded = a_expanded,
					.style = a_depth == 0 ?
						RuledHeadingStyle::kSection :
						RuledHeadingStyle::kSubordinate
				});
			MarkSectionContentStart();
		}

		// False when the section cannot be tracked; then nothing was pushed.
		[[nodiscard]] bool Push(const char* a_id, OpenSection a_section) noexcept
		{
			try
			{
				s_sections.push_back(std::move(a_section));
			}
			catch (...)
			{
				return false;
			}
			ImGui::PushID(a_id);
			return true;
		}
	}

	void MarkSectionContentStart() noexcept
	{
		s_contentStartY = ImGui::GetCursorScreenPos().y;
	}

	bool IsSectionContentStart() noexcept
	{
		return std::abs(ImGui::GetCursorScreenPos().y - s_contentStartY) <= 0.5f;
	}

	bool BeginSection(const SectionSpec& a_section) noexcept
	{
		const auto* id = a_section.id ? a_section.id : "";
		const auto* title = a_section.title ? a_section.title : "";
		auto section = Opened(a_section, id);
		auto* expanded = section.openStorage ?
			section.openStorage->GetBoolRef(section.openKey, !a_section.startCollapsed) :
			nullptr;
		DrawHeader(id, title, a_section.glyph, a_section.count, expanded, s_sections.size());
		const auto open = !expanded || *expanded;
		(void)Push(id, std::move(section));
		MarkSectionContentStart();
		return open;
	}

	void ProbeSection(const SectionSpec& a_section) noexcept
	{
		const auto* id = a_section.id ? a_section.id : "";
		(void)Push(id, Opened(a_section, id));
	}

	void BeginSectionDeferred(const SectionSpec& a_section) noexcept
	{
		const auto* id = a_section.id ? a_section.id : "";
		try
		{
			(void)Push(id, { true, a_section.title ? a_section.title : "", a_section.glyph, a_section.count });
		}
		catch (...)
		{
			(void)Push(id, {});
		}
	}

	void FlushSectionHeaders() noexcept
	{
		for (size_t depth = 0; depth < s_sections.size(); ++depth)
		{
			auto& section = s_sections[depth];
			if (!section.pending)
				continue;
			section.pending = false;
			DrawHeader("", section.title.c_str(), section.glyph, section.count, nullptr, depth);
		}
	}

	void ExpandOpenSections() noexcept
	{
		for (const auto& section : s_sections)
		{
			if (section.openStorage)
				section.openStorage->SetBool(section.openKey, true);
		}
	}

	void EndSection() noexcept
	{
		if (s_sections.empty())
			return;
		s_sections.pop_back();
		ImGui::PopID();
		// A sibling never starts where this one's contents did, even collapsed.
		s_contentStartY = -FLT_MAX;
	}
}
