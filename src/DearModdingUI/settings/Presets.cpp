#include <DearModdingUI/settings/Presets.h>

#include "SettingsToml.h"

#include <Support/Utf8.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <ranges>
#include <system_error>
#include <tuple>

namespace DearModdingUI
{
	namespace
	{
		using Problems = std::vector<Support::Message>;

		constexpr Support::Phrase kUnreadable{
			"$DMUI_Preset_Unreadable",
			"{} could not be read: {}"
		};
		constexpr Support::Phrase kUnknownColor{
			"$DMUI_Preset_UnknownColor",
			"{} is not a color of the menu"
		};

		// "#RRGGBB" or "#RRGGBBAA".
		[[nodiscard]] std::optional<ImVec4> ParseColor(std::string_view a_text)
		{
			if (a_text.size() != 7 && a_text.size() != 9)
				return std::nullopt;
			const auto rgb = TryDecodeHostColor(a_text.substr(0, 7));
			if (!rgb)
				return std::nullopt;
			auto color = HostAccentToImVec4(*rgb);
			if (a_text.size() == 9)
			{
				const auto high = HexDigitValue(a_text[7]);
				const auto low = HexDigitValue(a_text[8]);
				if (high < 0 || low < 0)
					return std::nullopt;
				color.w = static_cast<float>(high * 16 + low) / 255.0f;
			}
			return color;
		}

		[[nodiscard]] std::optional<Theme::LookColor> ParseLookColor(const toml::value& a_value)
		{
			if (a_value.is_string())
			{
				const auto color = ParseColor(a_value.as_string());
				return color ? std::optional{ Theme::LookColor{ *color } } : std::nullopt;
			}
			if (!a_value.is_table())
				return std::nullopt;
			const auto color = ParseColor(toml::find<std::string>(a_value, "color"));
			const auto accent = toml::find<float>(a_value, "accent");
			if (!color || !std::isfinite(accent))
				return std::nullopt;
			return Theme::LookColor{ *color, std::clamp(accent, 0.0f, 1.0f) };
		}

		// One table of a preset file; an absent key keeps the value it is given.
		class Section
		{
		public:
			Section(const toml::value& a_root, const char* a_name, Problems& a_problems) :
				m_table(a_root.contains(a_name) ? a_root.at(a_name) : toml::value{ toml::table{} }),
				m_problems(a_problems)
			{}

			void Read(const char* a_key, bool& a_value) const
			{
				a_value = SettingsToml::Read(m_table, a_key, a_value, m_problems);
			}

			void Read(const char* a_key, std::string& a_value) const
			{
				a_value = SettingsToml::Read(m_table, a_key, a_value, m_problems);
			}

			void Read(const char* a_key, float& a_value) const
			{
				const auto value = SettingsToml::Read(m_table, a_key, a_value, m_problems);
				a_value = std::isfinite(value) ? std::clamp(value, 0.0f, 100.0f) : a_value;
			}

			void Read(const char* a_key, ImVec2& a_value) const
			{
				const auto value = SettingsToml::Read(
					m_table, a_key, std::array{ a_value.x, a_value.y }, m_problems);
				a_value = { std::clamp(value[0], 0.0f, 100.0f), std::clamp(value[1], 0.0f, 100.0f) };
			}

			void Read(const char* a_key, Theme::LookColor& a_value) const
			{
				if (!m_table.contains(a_key))
					return;
				if (const auto color = TryColor(m_table.at(a_key)))
					a_value = *color;
				else
					m_problems.push_back(Support::Message{ SettingsToml::kWrongType, a_key });
			}

			[[nodiscard]] const toml::value& Table() const noexcept { return m_table; }

		private:
			[[nodiscard]] static std::optional<Theme::LookColor> TryColor(const toml::value& a_value)
			{
				try
				{
					return ParseLookColor(a_value);
				}
				catch (const std::exception&)
				{
					return std::nullopt;
				}
			}

			toml::value m_table;
			Problems& m_problems;
		};

		// The palette is named by Dear ImGui, which draws most of it.
		void ReadPalette(
			const Section& a_section,
			Theme::LookPalette& a_palette,
			Problems& a_problems)
		{
			for (const auto& name : a_section.Table().as_table() | std::views::keys)
			{
				const auto index = std::ranges::find_if(
					std::views::iota(0, static_cast<int>(ImGuiCol_COUNT)),
					[&](int a_color) { return name == ImGui::GetStyleColorName(a_color); });
				if (*index == ImGuiCol_COUNT)
					a_problems.push_back(Support::Message{ kUnknownColor, name });
				else
					a_section.Read(name.c_str(), a_palette[static_cast<size_t>(*index)]);
			}
		}

		void ReadLook(const toml::value& a_root, Theme::Look& a_look, Problems& a_problems)
		{
			ReadPalette({ a_root, "Colors", a_problems }, a_look.palette, a_problems);

			const Section text{ a_root, "Text", a_problems };
			text.Read("Muted", a_look.status.disable);
			text.Read("Success", a_look.status.success);
			text.Read("Heading", a_look.heading.colorDefault);
			text.Read("HeadingHovered", a_look.heading.colorHovered);
			text.Read("RestOpacity", a_look.heading.minimizedFactor);
			text.Read("SummaryOpacity", a_look.heading.summaryOpacity);
			text.Read("PlainHeadings", a_look.heading.plain);
			text.Read("CapitalHeadings", a_look.heading.capitals);

			const Section style{ a_root, "Style", a_problems };
			style.Read("WindowBorder", a_look.style.windowBorderSize);
			style.Read("ControlBorder", a_look.style.frameBorderSize);
			style.Read("WindowPadding", a_look.style.windowPadding);
			style.Read("WindowRounding", a_look.style.windowRounding);
			style.Read("PanelRounding", a_look.style.childRounding);
			style.Read("PopupRounding", a_look.style.popupRounding);
			style.Read("ControlRounding", a_look.style.frameRounding);
			style.Read("SliderRounding", a_look.style.grabRounding);
			style.Read("ScrollbarRounding", a_look.style.scrollbarRounding);
			style.Read("RowGap", a_look.style.rowGap);
			style.Read("HairlineOpacity", a_look.surface.hairlineOpacity);

			const Section selection{ a_root, "Selection", a_problems };
			selection.Read("Fill", a_look.highlight.fillOpacity);
			selection.Read("Shade", a_look.highlight.selectedShade);
			selection.Read("HoverShare", a_look.highlight.hoverRatio);
			selection.Read("BarWidth", a_look.highlight.barWidth);
			selection.Read("BarInset", a_look.highlight.barInset);
			selection.Read("TabFill", a_look.segment.fillOpacity);
			selection.Read("TabOutline", a_look.segment.outlineOpacity);

			const Section shapes{ a_root, "Shapes", a_problems };
			shapes.Read("SolidSliders", a_look.shape.solidSliders);
			shapes.Read("SquareChecks", a_look.shape.squareChecks);
			shapes.Read("BracketButtons", a_look.shape.bracketButtons);
			shapes.Read("TitleTabs", a_look.shape.titleTabs);
			shapes.Read("FooterBlocks", a_look.shape.footerBlocks);
			shapes.Read("MenuList", a_look.shape.menuList);
			shapes.Read("FramedPanes", a_look.shape.framedPanes);
			shapes.Read("MenuRows", a_look.shape.menuRows);

			const Section screen{ a_root, "Screen", a_problems };
			screen.Read("ScanLines", a_look.screen.scanLines);
			screen.Read("Vignette", a_look.screen.vignette);
			screen.Read("TextShadow", a_look.screen.textShadow);

			const Section fonts{ a_root, "Fonts", a_problems };
			for (size_t role = 0; role < a_look.fonts.size(); ++role)
				fonts.Read(Theme::kFontRoleDefaults[role].key.data(), a_look.fonts[role]);
		}

		void ReadPreset(const toml::value& a_root, Preset& a_preset, Problems& a_problems)
		{
			a_preset.label = SettingsToml::Read(a_root, "Name", a_preset.name, a_problems);
			a_preset.description = SettingsToml::Read(
				a_root, "Description", std::string{}, a_problems);
			const Section settings{ a_root, "Settings", a_problems };
			std::string accent;
			settings.Read("sGameAccent", accent);
			if (accent == "hud")
				a_preset.gameAccent = GameColorSource::kHUD;
			else if (accent == "pipboy")
				a_preset.gameAccent = GameColorSource::kPipboy;
			const HostInterfaceSettings defaults;
			SwitchPreset(a_preset.settings, defaults,
				SettingsToml::ReadSettings(settings.Table(), {}, a_problems));
			a_preset.settings.preset = a_preset.name;
			ReadLook(a_root, a_preset.look, a_problems);
		}
	}

	PresetLoadResult LoadPresets(const std::filesystem::path& a_folder)
	{
		PresetLoadResult result;
		std::error_code error;
		std::vector<std::filesystem::path> files;
		for (std::filesystem::directory_iterator iterator{ a_folder, error }, end;
			!error && iterator != end; iterator.increment(error))
			if (iterator->path().extension() == L".toml")
				files.push_back(iterator->path());
		std::ranges::sort(files);
		for (const auto& path : files)
		{
			const auto name = Support::PathToUtf8(path.stem());
			if (!name || *name == kDefaultPresetName)
				continue;
			const auto file = *name + ".toml";
			try
			{
				Preset preset{ .name = *name };
				Problems problems;
				ReadPreset(toml::parse(path), preset, problems);
				result.presets.push_back(std::move(preset));
				for (auto& problem : problems)
					result.problems.push_back(Support::Message::Join(
						{ Support::Message::Text(file), std::move(problem) }, ": "));
			}
			catch (const std::exception& parseError)
			{
				result.problems.push_back(
					Support::Message{ kUnreadable, file, parseError.what() });
			}
		}
		return result;
	}

	const Preset& FindPreset(
		std::span<const Preset> a_presets,
		std::string_view a_name) noexcept
	{
		static const Preset fallback;
		const auto found = std::ranges::find(a_presets, a_name, &Preset::name);
		return found != a_presets.end() ? *found :
			a_presets.empty() ? fallback : a_presets.front();
	}

	void SwitchPreset(
		HostInterfaceSettings& a_settings,
		const HostInterfaceSettings& a_from,
		const HostInterfaceSettings& a_to)
	{
		std::apply([&](const auto&... a_setting) {
			((a_settings.*a_setting.member == a_from.*a_setting.member ?
				void(a_settings.*a_setting.member = a_to.*a_setting.member) : void()), ...);
		}, SettingsToml::kPresetSettings);
		a_settings.preset = a_to.preset;
	}
}
