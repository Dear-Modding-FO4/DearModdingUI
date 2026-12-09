#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/HoverHelp.h>
#include <DearModdingUI/MCM/PageLookup.h>

#include <algorithm>

namespace DearModdingUI::MCM
{
	// Return the longest whole-word line that fits. Split oversized words on UTF-8
	// character boundaries so translated text can also fit a narrow row.
	inline size_t FittingLineLength(std::string_view text, float width)
	{
		size_t fit = 0;
		size_t word = 0;
		while (word < text.size())
		{
			const auto space = text.find_first_of(" \t", word);
			const auto end = space == text.npos ? text.size() : space;
			if (dmui::ui::CalcTextSize(text.substr(0, end)).x > width)
			{
				if (fit)
					return fit;
				size_t next = 0;
				do
				{
					const auto start = next++;
					while (next < end && (static_cast<unsigned char>(text[next]) & 0xc0) == 0x80)
						++next;
					if (start && dmui::ui::CalcTextSize(text.substr(0, next)).x > width)
						return start;
				} while (next < end);
				return next;
			}
			fit = end;
			word = text.find_first_not_of(" \t", end);
		}
		return text.size();
	}

	inline void DrawCenteredInformation(std::string_view text, float width)
	{
		const auto origin = dmui::ui::GetCursorScreenPos();
		const float lineHeight = dmui::ui::GetFontSize();
		float height = 0.f;
		for (;;)
		{
			const auto newline = text.find('\n');
			auto paragraph = text.substr(0, newline);
			if (paragraph.ends_with('\r'))
				paragraph.remove_suffix(1);
			do
			{
				const auto count = FittingLineLength(paragraph, width);
				const auto line = paragraph.substr(0, count);
				if (!line.empty())
				{
					const float offset =
						(std::max)(0.f, (width - dmui::ui::CalcTextSize(line).x) * 0.5f);
					dmui::ui::SetCursorScreenPos({origin.x + offset, origin.y + height});
					dmui::ui::TextUnformatted(line);
				}
				height += lineHeight;
				paragraph.remove_prefix(count);
				const auto next = paragraph.find_first_not_of(" \t");
				paragraph.remove_prefix(next == paragraph.npos ? paragraph.size() : next);
			} while (!paragraph.empty());
			if (newline == text.npos)
				break;
			text.remove_prefix(newline + 1);
		}
		// Expose one hover target for the whole section, including the gaps between lines.
		dmui::ui::SetCursorScreenPos(origin);
		dmui::ui::Dummy({width, height});
	}

	inline void AttachTextRendering(MappedPage& a_page)
	{
		for (const auto& row : a_page.rows)
		{
			if (!row.text)
				continue;
			const auto& mapped = *row.text;
			auto* descriptor =
				FindSettingDescriptor(a_page.settings, mapped.descriptorId);
			if (!descriptor)
				continue;

			descriptor->control = dmui::ReadOnlySettingControl{
				[text = mapped.presentation.text,
					alignment = mapped.presentation.alignment,
					help = row.hoverHelp]
				{
					const auto availableWidth =
						dmui::ui::GetContentRegionAvail().x;
					if (availableWidth <= 0.f)
						return;
					if (text.find('\n') != std::string::npos || alignment == TextAlignment::kCenter)
					{
						DrawCenteredInformation(text, availableWidth);
						DrawHoverHelp(help);
						return;
					}
					const auto textWidth = dmui::ui::CalcTextSize(
						text.c_str(),
						nullptr,
						false,
						availableWidth).x;
					auto offset = 0.0f;
					if (alignment == TextAlignment::kRight)
						offset = availableWidth - textWidth;
					if (offset > 0.0f)
					{
						auto cursor = dmui::ui::GetCursorScreenPos();
						cursor.x += offset;
						dmui::ui::SetCursorScreenPos(cursor);
					}
					dmui::ui::TextWrapped("%s", text.c_str());
					DrawHoverHelp(help);
				}};
		}
	}
}
