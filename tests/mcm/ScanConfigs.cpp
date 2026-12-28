#include "../Harness.h"

#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/SettingsIni.h>
#include <Platform/input/EngineKeys.h>
#include <Platform/localization/TranslationFiles.h>
#include <Support/Utf8.h>

#include <algorithm>
#include <filesystem>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using namespace DearModdingUI::MCM;
	namespace fs = std::filesystem;

	namespace
	{
		struct ConsoleDiagnostics final : DiagnosticReporter
		{
			size_t errors{};
			size_t warnings{};

			void Report(Diagnostic a_diagnostic) noexcept override
			{
				const bool error = a_diagnostic.severity == DiagnosticSeverity::kError;
				if (error)
					++errors;
				else
					++warnings;
				std::cout << (error ? "  error: " : "  warning: ") << a_diagnostic.source
					<< ' ' << a_diagnostic.location << ": " << a_diagnostic.message << '\n';
			}
		};
	}

	int ScanMcmConfigs(const wchar_t* a_directory)
	try
	{
		const auto root = fs::canonical(a_directory);
		std::vector<fs::path> configs;
		for (const auto& entry : fs::directory_iterator(root))
			if (entry.is_directory() && fs::is_regular_file(entry.path() / "config.json"))
				configs.push_back(entry.path() / "config.json");
		if (configs.empty())
		{
			std::cerr << "No <mod>\\config.json files found. Point --mcm-scan at Data\\MCM\\Config.\n";
			return 2;
		}
		std::ranges::sort(configs);
		std::cout << "Offline scan (English). Game translations, plugin and MCM version requirements, "
			"live values and actions are not evaluated.\n";
		const auto keys = LoadUserKeybinds(root.parent_path() / "Settings" / "Keybinds.json");
		ConsoleDiagnostics diagnostics;
		size_t pages{}, rows{}, unsupported{}, bindings{}, unknown{}, resolvedKeys{};
		for (const auto& config : configs)
		{
			const auto folder = config.parent_path();
			std::cout << Support::PathToUtf8(folder.filename()).value_or("<mod>") << '\n';
			auto result = LoadConfig(config, {}, Support::EnglishCatalog(), { "en", ReadTranslationFile });
			for (auto& diagnostic : result.diagnostics)
				diagnostics.Report(std::move(diagnostic));
			if (!result.configuration)
				continue;
			const auto settings = LoadSettingsIni(folder / "settings.ini");
			const auto definitions = LoadKeybindDefinitions(folder / "keybinds.json");
			for (auto& page : result.pages)
			{
				ApplyDeclarations(page, settings);
				ApplyKeybinds(page, definitions, keys, diagnostics, EngineKeys::Label);
				const auto summary = SummarizeCompatibility(page);
				const auto shown = static_cast<size_t>(std::ranges::count_if(page.rows,
					[](const MappedRow& row) { return row.IsControl() && row.emitted; }));
				++pages;
				rows += shown;
				unsupported += summary.unsupported;
				bindings += summary.bindings;
				unknown += summary.unknownBindings;
				resolvedKeys += summary.resolvedKeybinds;
				std::cout << "  " << page.id << ": " << shown << " rows, "
					<< summary.unsupported << " unsupported, " << summary.unknownBindings << " unknown sources\n";
				if (const auto note = SummarizeActionableCompatibility(page); !note.empty())
					diagnostics.Report({ DiagnosticSeverity::kWarning, page.id, {}, note.English() });
				for (const auto& row : page.rows)
				{
					if (!row.keybindInertState)
						continue;
					const auto reason = row.keybindInertState->governingReason;
					if (reason == InertReason::kNone || reason == InertReason::kKeybindUnbound)
						continue;
					const auto info = Describe(reason);
					if (const auto text = info.text ? info.text : info.pageText)
						diagnostics.Report({ DiagnosticSeverity::kWarning, page.id, row.id, text->english });
				}
			}
		}
		std::cout << configs.size() << " configs, " << pages << " pages, " << rows << " rows, "
			<< unsupported << " unsupported, " << bindings << " bindings, " << unknown << " unknown sources, " << resolvedKeys
			<< " resolved hotkeys, " << diagnostics.warnings << " warnings, " << diagnostics.errors << " errors\n";
		return diagnostics.errors ? 1 : 0;
	}
	catch (const fs::filesystem_error& error)
	{
		std::cerr << "MCM scan failed: " << error.what() << '\n';
		return 2;
	}
}
