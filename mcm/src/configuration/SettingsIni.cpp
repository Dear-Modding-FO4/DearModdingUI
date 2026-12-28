#include <DearModdingUI/MCM/SettingsIni.h>

#include <DearModdingUI/MCM/PageLookup.h>

#include "../support/TextFile.h"

#include <algorithm>
#include <charconv>
#include <type_traits>

namespace DearModdingUI::MCM
{
	namespace
	{
		constexpr std::string_view kMainSection = "Main";

		[[nodiscard]] std::string_view Trim(std::string_view a_value) noexcept
		{
			const auto whitespace = [](char a_character) {
				return a_character == ' ' || a_character == '\t' ||
					a_character == '\r' || a_character == '\n';
			};
			while (!a_value.empty() && whitespace(a_value.front()))
				a_value.remove_prefix(1);
			while (!a_value.empty() && whitespace(a_value.back()))
				a_value.remove_suffix(1);
			return a_value;
		}

		// Reads INI text as the type its control edits, the way MCM's getters do.
		[[nodiscard]] std::optional<dmui::SettingValue> ParseDefault(
			const std::string& a_text,
			SourceValueKind a_kind,
			const dmui::SettingValue& a_target)
		{
			const auto number = [&]<class T>(T a_value) -> std::optional<T> {
				const auto* const begin = a_text.data();
				if (std::from_chars(begin, begin + a_text.size(), a_value).ec != std::errc{})
					return std::nullopt;
				return a_value;
			};
			return std::visit(
				[&]<class T>(const T&) -> std::optional<dmui::SettingValue> {
					if constexpr (std::same_as<T, bool>)
					{
						if (a_kind == SourceValueKind::kBool)
							return a_text != "0";
						const auto value = number(double{});
						return value ? std::optional{ dmui::SettingValue{ *value != 0.0 } } : std::nullopt;
					}
					else if constexpr (std::same_as<T, std::string>)
					{
						if (a_kind == SourceValueKind::kString)
							return a_text;
						// Choices over other types store the option index.
						const auto index = number(int64_t{});
						return index ? std::optional{ dmui::SettingValue{ std::to_string(*index) } } :
							std::nullopt;
					}
					else
					{
						const auto value = number(T{});
						return value ? std::optional{ dmui::SettingValue{ *value } } : std::nullopt;
					}
				},
				a_target);
		}
	}

	const std::string* SettingsIni::Find(
		const SettingIdentifier& a_setting) const noexcept
	{
		const auto found = std::ranges::find(settings, a_setting, &Setting::id);
		return found == settings.end() ? nullptr : &found->value;
	}

	std::optional<SettingIdentifier> ParseSettingIdentifier(
		std::string_view a_id) noexcept
	{
		try
		{
			const auto separator = a_id.find(':');
			if (separator == std::string_view::npos)
			{
				if (a_id.empty())
					return std::nullopt;
				return SettingIdentifier{
					std::string{ a_id },
					std::string{ kMainSection }
				};
			}
			if (separator == 0 ||
				separator + 1 == a_id.size() ||
				a_id.find(':', separator + 1) != std::string_view::npos)
				return std::nullopt;
			return SettingIdentifier{
				std::string{ a_id.substr(0, separator) },
				std::string{ a_id.substr(separator + 1) }
			};
		}
		catch (...)
		{
			return std::nullopt;
		}
	}

	SettingsIni ParseSettingsIni(std::string_view a_ini) noexcept
	{
		SettingsIni result;
		result.available = true;
		try
		{
			auto section = std::string{ kMainSection };
			for (size_t offset = 0; offset <= a_ini.size();)
			{
				const auto end = a_ini.find('\n', offset);
				auto line = Trim(a_ini.substr(
					offset,
					end == std::string_view::npos ?
						a_ini.size() - offset :
						end - offset));
				offset = end == std::string_view::npos ?
					a_ini.size() + 1 :
					end + 1;
				if (line.empty() || line.front() == ';' || line.front() == '#')
					continue;
				if (line.front() == '[' && line.back() == ']')
				{
					auto declared = Trim(line.substr(1, line.size() - 2));
					section = std::string{ declared };
					continue;
				}
				if (section.empty())
					continue;
				const auto separator = line.find('=');
				if (separator == std::string_view::npos)
					continue;
				const auto key = Trim(line.substr(0, separator));
				if (key.empty())
					continue;
				SettingIdentifier declaration{
					std::string{ key },
					section
				};
				if (!result.Find(declaration))
					result.settings.push_back({
						std::move(declaration),
						std::string{ Trim(line.substr(separator + 1)) }
					});
			}
		}
		catch (...)
		{
			result.settings.clear();
		}
		return result;
	}

	SettingsIni LoadSettingsIni(const std::filesystem::path& a_path) noexcept
	{
		const auto file = detail::ReadTextFile(a_path);
		if (file.status != detail::TextFileStatus::kLoaded)
			return {};
		return ParseSettingsIni(file.text);
	}

	void ApplyDeclarations(
		MappedPage& a_page,
		const SettingsIni& a_defaults,
		const SettingsIni& a_saved)
	{
		for (auto& row : a_page.rows)
		{
			if (!row.binding)
				continue;
			auto* setting =
				std::get_if<ModSettingBinding>(&row.binding->source);
			if (!setting)
				continue;
			if (!a_defaults.available)
			{
				setting->declaration = DeclarationState::kUnknown;
				continue;
			}
			const SettingIdentifier id{ setting->key, setting->section };
			const auto* const text = a_defaults.Find(id);
			setting->declaration = text || a_saved.Find(id) ?
				DeclarationState::kDeclared :
				DeclarationState::kUndeclared;
			auto* const descriptor = FindSettingDescriptor(a_page.settings, row.id);
			if (!text || !descriptor || row.unsupported)
				continue;
			if (auto value = ParseDefault(*text, row.binding->valueKind, descriptor->defaultValue))
			{
				descriptor->defaultValue = std::move(*value);
				descriptor->showReset = true;
			}
		}
	}
}
