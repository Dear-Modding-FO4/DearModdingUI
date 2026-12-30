#include <DearModdingUI/pages/Changelog.h>

#include <DearModdingUI/controls/Highlight.h>
#include <DearModdingUI/controls/Panel.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		constexpr unsigned char kChangelog[]{
#include <CHANGELOG.md.h>
		};

		struct ChangeKind
		{
			std::string_view heading;
			Support::Phrase label;
			DMUI_Tone tone;
		};

		// Groups under any other heading are for mod authors and stay out.
		constexpr std::array kChangeKinds{
			ChangeKind{ "Added", { "$DMUI_Changelog_Added", "Added" }, DMUI_TONE_SUCCESS },
			ChangeKind{ "Changed", { "$DMUI_Changelog_Changed", "Changed" }, DMUI_TONE_INFO },
			ChangeKind{ "Fixed", { "$DMUI_Changelog_Fixed", "Fixed" }, DMUI_TONE_WARNING },
			ChangeKind{ "Removed", { "$DMUI_Changelog_Removed", "Removed" }, DMUI_TONE_ERROR }
		};

		struct Change
		{
			std::string summary;
			std::string details;
		};

		struct ChangeGroup
		{
			const ChangeKind* kind{};
			std::vector<Change> changes;
		};

		struct Release
		{
			std::string version;
			// Empty for work that is not released yet.
			std::string date;
			std::vector<ChangeGroup> groups;
			size_t changeCount{};
		};

		[[nodiscard]] std::string WithoutMarkup(std::string_view a_text)
		{
			std::string plain{ a_text };
			for (size_t at; (at = plain.find("**")) != std::string::npos;)
				plain.erase(at, 2);
			std::erase(plain, '`');
			return plain;
		}

		// The summary is a leading "**Name**: " or else the first sentence.
		[[nodiscard]] Change ParseChange(std::string_view a_text)
		{
			constexpr std::string_view kBold{ "**" };
			constexpr std::string_view kNameEnd{ "**: " };
			if (a_text.starts_with(kBold))
			{
				const auto end = a_text.find(kBold, kBold.size());
				if (end != std::string_view::npos && a_text.substr(end).starts_with(kNameEnd))
					return {
						WithoutMarkup(a_text.substr(0, end)),
						WithoutMarkup(a_text.substr(end + kNameEnd.size()))
					};
			}
			const auto stop = a_text.find(". ");
			if (stop == std::string_view::npos)
				return { WithoutMarkup(a_text), {} };
			return {
				WithoutMarkup(a_text.substr(0, stop + 1)),
				WithoutMarkup(a_text.substr(stop + 2))
			};
		}

		// The font's hyphens are too narrow to part the numbers on their own.
		[[nodiscard]] std::string SpacedDate(std::string_view a_date)
		{
			std::string spaced;
			for (const auto character : a_date)
			{
				if (character == '-')
					spaced += " - ";
				else
					spaced += character;
			}
			return spaced;
		}

		[[nodiscard]] Release ParseRelease(std::string_view a_heading)
		{
			constexpr std::string_view kDateMark{ "] - " };
			const auto end = a_heading.find(']');
			const auto date = a_heading.find(kDateMark);
			return {
				.version = std::string{ a_heading.substr(0, end) },
				.date = date == std::string_view::npos ?
					std::string{} :
					SpacedDate(a_heading.substr(date + kDateMark.size()))
			};
		}

		[[nodiscard]] std::vector<Release> ParseChangelog(std::string_view a_text)
		{
			std::vector<Release> releases;
			const ChangeKind* kind{};
			const auto after = [](std::string_view& a_line, std::string_view a_prefix) {
				if (!a_line.starts_with(a_prefix))
					return false;
				a_line.remove_prefix(a_prefix.size());
				return true;
			};
			while (!a_text.empty())
			{
				const auto length = a_text.find('\n');
				auto line = a_text.substr(0, length);
				a_text.remove_prefix(
					length == std::string_view::npos ? a_text.size() : length + 1);
				if (line.ends_with('\r'))
					line.remove_suffix(1);

				if (after(line, "## ["))
				{
					releases.push_back(ParseRelease(line));
					kind = nullptr;
				}
				else if (after(line, "### "))
				{
					const auto known = std::ranges::find(kChangeKinds, line, &ChangeKind::heading);
					kind = known == kChangeKinds.end() ? nullptr : &*known;
				}
				else if (kind && !releases.empty() && after(line, "- "))
				{
					auto& release = releases.back();
					if (release.groups.empty() || release.groups.back().kind != kind)
						release.groups.push_back({ kind, {} });
					release.groups.back().changes.push_back(ParseChange(line));
					++release.changeCount;
				}
			}
			std::erase_if(releases, [](const Release& a_release) {
				return a_release.changeCount == 0;
			});
			return releases;
		}

		[[nodiscard]] const std::vector<Release>& Releases()
		{
			static const auto releases = ParseChangelog({
				reinterpret_cast<const char*>(kChangelog), std::size(kChangelog) });
			return releases;
		}

		[[nodiscard]] ImVec2 LabelPadding() noexcept
		{
			const auto size = ImGui::GetFontSize();
			return { size * 0.5f, size * 0.14f };
		}

		// The changes of every card start at one column, right of the widest label.
		[[nodiscard]] float LabelColumnWidth() noexcept
		{
			auto widest = 0.0f;
			const auto padding = LabelPadding();
			const Theme::FontGuard font{ Theme::FontRole::kSubtext };
			for (const auto& kind : kChangeKinds)
				widest = (std::max)(
					widest, ImGui::CalcTextSize(Localization::Text(kind.label)).x);
			return widest + padding.x * 2.0f + ImGui::GetFontSize() * 2.0f;
		}

		void DrawKindLabel(const ChangeKind& a_kind, ImVec2 a_position) noexcept
		{
			const auto padding = LabelPadding();
			const auto lineHeight = ImGui::GetFontSize();
			const auto color = Theme::ToneColor(a_kind.tone);
			const auto* text = Localization::Text(a_kind.label);
			const Theme::FontGuard font{ Theme::FontRole::kSubtext };
			const auto size = ImGui::CalcTextSize(text);
			// Centered on the first line of the changes beside it.
			const ImVec2 origin{
				a_position.x,
				a_position.y + (lineHeight - size.y) * 0.5f - padding.y
			};
			auto* list = ImGui::GetWindowDrawList();
			list->AddRectFilled(
				origin,
				{ origin.x + size.x + padding.x * 2.0f, origin.y + size.y + padding.y * 2.0f },
				ImGui::GetColorU32(Theme::WithOpacity(color, 0.16f)),
				ImGui::GetStyle().FrameRounding);
			list->AddText(
				{ origin.x + padding.x, origin.y + padding.y },
				ImGui::GetColorU32(color),
				text);
		}

		void DrawChanges(const ChangeGroup& a_group) noexcept
		{
			ImGui::BeginGroup();
			ImGui::PushTextWrapPos(0.0f);
			for (const auto& change : a_group.changes)
			{
				if (&change != &a_group.changes.front())
					ImGui::Dummy({ 0.0f, ImGui::GetFontSize() * 0.6f });
				ImGui::TextUnformatted(change.summary.c_str());
				if (change.details.empty())
					continue;
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				ImGui::PushStyleColor(ImGuiCol_Text, Theme::ToneColor(DMUI_TONE_MUTED));
				ImGui::TextUnformatted(change.details.c_str());
				ImGui::PopStyleColor();
			}
			ImGui::PopTextWrapPos();
			ImGui::EndGroup();
		}

		// True on the frame the header is pressed.
		[[nodiscard]] bool DrawReleaseHeader(
			const Release& a_release,
			bool a_open,
			float a_columnWidth) noexcept
		{
			const auto textSize = ImGui::GetFontSize();
			const auto row = DrawRowItem("##Release", false, textSize * 2.4f);
			const auto centerY = row.rect.GetCenter().y;
			auto* list = ImGui::GetWindowDrawList();
			const auto* version = a_release.date.empty() ?
				Localization::Text("$DMUI_Changelog_Unreleased", "Unreleased") :
				a_release.version.c_str();
			auto versionRight = row.rect.Min.x;
			{
				const Theme::FontGuard font{ Theme::FontRole::kHeading, 1.25f };
				const auto size = ImGui::CalcTextSize(version);
				list->AddText(
					{ row.rect.Min.x, centerY - size.y * 0.5f },
					ImGui::GetColorU32(ImGuiCol_Text),
					version);
				versionRight += size.x;
			}
			const auto muted = ImGui::GetColorU32(Theme::ToneColor(DMUI_TONE_MUTED));
			const auto textY = centerY - ImGui::GetTextLineHeight() * 0.5f;
			const auto count = Localization::Render(Support::Message::Plural(
				{ "$DMUI_Count_Changes", "{} change", "{} changes" },
				a_release.changeCount,
				a_release.changeCount));
			list->AddText(
				{ (std::max)(row.rect.Min.x + a_columnWidth, versionRight + textSize), textY },
				muted,
				count.c_str());
			ImGui::RenderArrow(
				list,
				{ row.rect.Max.x - textSize, textY },
				muted,
				a_open ? ImGuiDir_Down : ImGuiDir_Right,
				0.9f);
			list->AddText(
				{ row.rect.Max.x - textSize * 1.6f -
						ImGui::CalcTextSize(a_release.date.c_str()).x,
					textY },
				muted,
				a_release.date.c_str());
			ShowPressCursor();
			return row.pressed;
		}

		void DrawRelease(const Release& a_release, bool a_startOpen, float a_columnWidth) noexcept
		{
			const auto textSize = ImGui::GetFontSize();
			auto* storage = ImGui::GetStateStorage();
			const auto openKey = ImGui::GetID(a_release.version.c_str());
			const auto open = storage->GetBool(openKey, a_startOpen);

			// Whole pixels, or the header highlight stops short of the card's edge.
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { ImTrunc(textSize * 0.9f), 0.0f });
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { 0.0f, 0.0f });
			(void)BeginPanel({ .id = a_release.version.c_str() });
			if (DrawReleaseHeader(a_release, open, a_columnWidth))
				storage->SetBool(openKey, !open);
			if (open)
			{
				for (const auto& group : a_release.groups)
				{
					const auto top = ImGui::GetCursorScreenPos();
					ImGui::GetWindowDrawList()->AddLine(
						top,
						{ top.x + ImGui::GetContentRegionAvail().x, top.y },
						ImGui::GetColorU32(
							{ 1.0f, 1.0f, 1.0f, Theme::kSurfaceDefaults.hairlineOpacity }));
					const ImVec2 start{ top.x, top.y + textSize * 0.8f };
					DrawKindLabel(*group.kind, start);
					ImGui::SetCursorScreenPos({ start.x + a_columnWidth, start.y });
					DrawChanges(group);
					ImGui::Dummy({ 0.0f, textSize * 0.8f });
				}
			}
			(void)EndPanel();
			ImGui::PopStyleVar(2);
			ImGui::Spacing();
		}
	}

	void DrawChangelogReleases() noexcept
	{
		const auto& releases = Releases();
		const auto columnWidth = LabelColumnWidth();
		for (const auto& release : releases)
			DrawRelease(release, &release == &releases.front(), columnWidth);
	}
}
