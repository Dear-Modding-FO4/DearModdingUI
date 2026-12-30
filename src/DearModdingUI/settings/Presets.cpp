#include <DearModdingUI/settings/Presets.h>

#include "SettingsToml.h"

#include <Support/Utf8.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <ranges>
#include <system_error>
#include <tuple>
#include <utility>

namespace DearModdingUI
{
	namespace
	{
		using Problems = std::vector<Support::Message>;

		constexpr Support::Phrase kUnreadable{
			"$DMUI_Preset_Unreadable",
			"{} could not be read: {}"
		};
		constexpr Support::Phrase kUnknownKey{
			"$DMUI_Preset_UnknownKey",
			"{} is not a preset key"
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
			Section(toml::value a_table, Problems& a_problems) :
				m_table(std::move(a_table)),
				m_problems(a_problems)
			{}

			[[nodiscard]] Section Table(const char* a_key)
			{
				Expect(a_key);
				if (m_table.contains(a_key))
				{
					if (m_table.at(a_key).is_table())
						return { m_table.at(a_key), m_problems };
					m_problems.push_back(Support::Message{ SettingsToml::kWrongType, a_key });
				}
				return { toml::value{ toml::table{} }, m_problems };
			}

			void Expect(const char* a_key) { m_known.emplace_back(a_key); }

			// Call last: every key that nothing asked for is a mistake in the file.
			void ReportUnknown() const
			{
				for (const auto& key : m_table.as_table() | std::views::keys)
					if (!std::ranges::contains(m_known, key))
						m_problems.push_back(Support::Message{ kUnknownKey, key });
			}

			// One of a few names; another one is reported.
			template <class T, class Value, size_t Count>
			void Read(const char* a_key, T& a_value,
				const std::array<std::pair<const char*, Value>, Count>& a_names)
			{
				std::string name;
				Read(a_key, name);
				const auto found = std::ranges::find(a_names, name,
					[](const auto& a_entry) { return std::string_view{ a_entry.first }; });
				if (found != a_names.end())
					a_value = found->second;
				else if (!name.empty())
					m_problems.push_back(Support::Message{ SettingsToml::kWrongType, a_key });
			}

			[[nodiscard]] const toml::value& Value() const noexcept { return m_table; }

			void Read(const char* a_key, bool& a_value)
			{
				Expect(a_key);
				a_value = SettingsToml::Read(m_table, a_key, a_value, m_problems);
			}

			void Read(const char* a_key, std::string& a_value)
			{
				Expect(a_key);
				a_value = SettingsToml::Read(m_table, a_key, a_value, m_problems);
			}

			void Read(const char* a_key, float& a_value)
			{
				Expect(a_key);
				const auto value = SettingsToml::Read(m_table, a_key, a_value, m_problems);
				a_value = std::isfinite(value) ? std::clamp(value, 0.0f, 100.0f) : a_value;
			}

			void Read(const char* a_key, ImVec2& a_value)
			{
				Expect(a_key);
				const auto value = SettingsToml::Read(
					m_table, a_key, std::array{ a_value.x, a_value.y }, m_problems);
				a_value = { std::clamp(value[0], 0.0f, 100.0f), std::clamp(value[1], 0.0f, 100.0f) };
			}

			void Read(const char* a_key, Theme::LookColor& a_value)
			{
				Expect(a_key);
				if (!m_table.contains(a_key))
					return;
				if (const auto color = TryColor(m_table.at(a_key)))
					a_value = *color;
				else
					m_problems.push_back(Support::Message{ SettingsToml::kWrongType, a_key });
			}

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
			std::vector<std::string> m_known;
		};

		void ReadLook(Section& a_root, Theme::Look& a_look)
		{
			// The palette is named by Dear ImGui, which draws most of it.
			auto colors = a_root.Table("Colors");
			for (size_t index = 0; index < a_look.palette.size(); ++index)
				colors.Read(ImGui::GetStyleColorName(static_cast<int>(index)), a_look.palette[index]);
			colors.ReportUnknown();

			auto text = a_root.Table("Text");
			text.Read("Muted", a_look.status.disable);
			text.Read("Success", a_look.status.success);
			text.Read("Heading", a_look.heading.colorDefault);
			text.Read("HeadingHovered", a_look.heading.colorHovered);
			text.Read("RestOpacity", a_look.heading.minimizedFactor);
			text.Read("SummaryOpacity", a_look.heading.summaryOpacity);
			text.Read("PlainHeadings", a_look.heading.plain);
			text.Read("CapitalHeadings", a_look.heading.capitals);
			text.ReportUnknown();

			auto style = a_root.Table("Style");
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
			style.ReportUnknown();

			auto selection = a_root.Table("Selection");
			selection.Read("Fill", a_look.highlight.fillOpacity);
			selection.Read("Shade", a_look.highlight.selectedShade);
			selection.Read("HoverShare", a_look.highlight.hoverRatio);
			selection.Read("BarWidth", a_look.highlight.barWidth);
			selection.Read("TabFill", a_look.segment.fillOpacity);
			selection.Read("TabOutline", a_look.segment.outlineOpacity);
			selection.ReportUnknown();

			auto shapes = a_root.Table("Shapes");
			shapes.Read("SolidSliders", a_look.shape.solidSliders);
			shapes.Read("SquareChecks", a_look.shape.squareChecks);
			shapes.Read("BracketButtons", a_look.shape.bracketButtons);
			shapes.Read("Layout", a_look.shape.layout, std::array{
				std::pair{ "window", Theme::MenuLayout::kWindow },
				std::pair{ "tabs", Theme::MenuLayout::kTabs },
				std::pair{ "boxes", Theme::MenuLayout::kBoxes } });
			shapes.ReportUnknown();

			auto screen = a_root.Table("Screen");
			screen.Read("ScanLines", a_look.screen.scanLines);
			screen.Read("Vignette", a_look.screen.vignette);
			screen.Read("TextShadow", a_look.screen.textShadow);
			screen.ReportUnknown();

			auto fonts = a_root.Table("Fonts");
			// The body font is a setting.
			for (size_t role = 1; role < a_look.fonts.size(); ++role)
				fonts.Read(Theme::kFontRoleDefaults[role].key.data(), a_look.fonts[role]);
			fonts.ReportUnknown();
		}

		void ReadPreset(const toml::value& a_root, Preset& a_preset, Problems& a_problems)
		{
			Section root{ a_root, a_problems };
			a_preset.label = a_preset.name;
			root.Read("Name", a_preset.label);
			root.Read("Description", a_preset.description);
			auto settings = root.Table("Settings");
			settings.Read("sGameAccent", a_preset.gameAccent, std::array{
				std::pair{ "hud", GameColorSource::kHUD },
				std::pair{ "pipboy", GameColorSource::kPipboy } });
			std::apply([&](const auto&... a_setting) { (settings.Expect(a_setting.key), ...); },
				SettingsToml::kPresetSettings);
			settings.ReportUnknown();
			const HostInterfaceSettings defaults;
			SwitchPreset(a_preset.settings, defaults,
				SettingsToml::ReadSettings(settings.Value(), {}, a_problems));
			a_preset.settings.preset = a_preset.name;
			ReadLook(root, a_preset.look);
			root.ReportUnknown();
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
