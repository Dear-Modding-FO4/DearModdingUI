#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/MCM/BridgeTextCatalog.h>
#include <DearModdingUI/MCM/DiagnosticLogging.h>
#include <DearModdingUI/MCM/ExternalEventDispatcher.h>
#include <DearModdingUI/MCM/F4SETaskScheduler.h>
#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/NativeMCM.h>
#include <DearModdingUI/MCM/GameMovieClip.h>
#include <DearModdingUI/MCM/GameScaleformInvoker.h>
#include <DearModdingUI/MCM/GlobalValueSource.h>
#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/HotkeyEditor.h>
#include <DearModdingUI/MCM/ModSettingValueSource.h>
#include <DearModdingUI/MCM/PapyrusActionExecutor.h>
#include <DearModdingUI/MCM/PropertyValueSource.h>
#include <DearModdingUI/MCM/RexDiagnosticReporter.h>
#include <DearModdingUI/MCM/SettingsIni.h>

#include <DearModdingUI/MCM/ImageRendering.h>
#include <DearModdingUI/MCM/TextRendering.h>
#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/Win32FileListingAdapter.h>

#include <DearModdingUI/Client.h>

#include <F4SE/F4SE.h>
#include <Platform/files/FileMove.h>
#include <Platform/input/EngineKeys.h>
#include <Platform/localization/TranslationFiles.h>
#include <RE/B/BSScaleformManager.h>
#include <RE/B/BSScaleformTranslator.h>
#include <RE/B/BSScript_IStackCallbackFunctor.h>
#include <RE/T/TESDataHandler.h>
#include <REX/CONVERT.h>
#include <REX/FModule.h>
#include <REX/REX.h>
#include <Scaleform/P/Ptr.h>
#include <Support/ProcessLifetime.h>
#include <Support/Revision.h>
#include <Support/Utf8.h>

#include <Windows.h>
#undef ERROR

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace RE::BSScript
{
	IStackCallbackFunctor::~IStackCallbackFunctor() = default;
}

namespace DearModdingUI::MCM
{
	using namespace std::literals;

	namespace
	{
		struct RegisteredPage
		{
			std::unique_ptr<MappedPage> page;
			FileChoiceController fileChoices;
			std::function<void()> releaseImages;
			std::function<void()> resetHotkeys;
			DMUI_PageHandle handle{ DMUI_INVALID_PAGE_HANDLE };
		};

		struct RegisteredMod
		{
			std::unique_ptr<dmui::Client> client;
			std::unique_ptr<RexDiagnosticReporter> diagnostics;
			std::unique_ptr<ModSettingValueSource> modSettings;
			std::unique_ptr<PropertyValueSource> properties;
			std::unique_ptr<CompositeValueSource> values;
			std::unique_ptr<PapyrusActionExecutor> actions;
			std::vector<RegisteredPage> pages;
		};

		std::atomic_bool s_mcmInstalled{ false };
		std::atomic_bool s_runtimeReady{ false };
		std::atomic_bool s_configsRegistered{ false };
		Support::Revision s_valueRevision;
		Support::Revision s_menuRevision;
		// Declared before s_mods because pages hold it by reference.
		BridgeTextCatalog s_text;
		GlobalValueSource s_globalValues;
		F4SETaskScheduler s_scheduler;
		NativeModSettings s_dispatcher;
		GameScaleformInvoker s_scaleform;
		Win32FileListingAdapter s_files;
		ExternalEventDispatcher s_events{ s_scheduler };
		McmEventLifecycle s_eventLifecycle;
		bool s_visibilityObserverRegistered{};
		// An open page may hold game movies at process exit.
		Support::ProcessLifetime<std::vector<std::unique_ptr<RegisteredMod>>> s_mods;

		[[nodiscard]] std::string PathText(
			const std::filesystem::path& a_path)
		{
			return Support::PathToUtf8(a_path).value_or(std::string{});
		}

		[[nodiscard]] Scaleform::Ptr<RE::BSScaleformTranslator> AcquireTranslator() noexcept
		{
			auto* manager = RE::BSScaleformManager::GetSingleton();
			Scaleform::Ptr<RE::BSScaleformTranslator> translator{
				manager && manager->loader ? manager->GetTranslator() : nullptr
			};
			if (!translator)
			{
				REX::ERROR("DearModdingUI-MCM: game translator unavailable; plugin-named translations are skipped"sv);
				return translator;
			}
			// Adopt the reference GetTranslator added.
			translator->Release();
			return translator;
		}

		[[nodiscard]] std::optional<std::string> ResolveGameText(
			const RE::BSScaleformTranslator& a_translator, std::string_view a_key)
		{
			std::wstring wideKey;
			if (!REX::UTF8_TO_UTF16(a_key, wideKey))
				return std::nullopt;
			const auto& translations = a_translator.translator.translationMap;
			const auto found = translations.find(RE::BSFixedStringWCS{ wideKey });
			if (found == translations.end())
				return std::nullopt;
			std::string text;
			const std::wstring_view value{ found->second };
			if (!value.empty() && !REX::UTF16_TO_UTF8(value, text))
				return std::nullopt;
			return text;
		}

		// F4SE puts only plugin-named files in the game table; MCM folders may differ.
		[[nodiscard]] TextResolver ModTextResolver(
			const RE::BSScaleformTranslator* a_translator, std::string a_owner)
		{
			return [a_translator, owner = std::move(a_owner)](std::string_view a_key) {
				DMUI_Result result{ DMUI_RESULT_OK };
				auto text = dmui::Client::ResolveText(owner, a_key, &result);
				if (!text && result == DMUI_RESULT_TEXT_NOT_FOUND && a_translator)
					return ResolveGameText(*a_translator, a_key);
				if (text || result == DMUI_RESULT_TEXT_NOT_FOUND)
					return text;
				// Thrown so the mapper reports failures apart from misses.
				throw std::runtime_error(
					std::string{ "host text lookup failed: " } + DMUI_ResultToString(result));
			};
		}

		[[nodiscard]] uint64_t HashText(std::string_view a_value) noexcept
		{
			uint64_t hash{ 14695981039346656037ull };
			for (const auto character : a_value)
			{
				hash ^= static_cast<unsigned char>(character);
				hash *= 1099511628211ull;
			}
			return hash;
		}

		[[nodiscard]] std::string ClientId(
			std::string_view a_modName,
			std::string_view a_folder)
		{
			std::string sanitized;
			sanitized.reserve((std::min)(a_modName.size(), size_t{ 48 }));
			for (const auto character : a_modName)
			{
				const auto ascii = static_cast<unsigned char>(character);
				if ((ascii >= 'A' && ascii <= 'Z') ||
					(ascii >= 'a' && ascii <= 'z') ||
					(ascii >= '0' && ascii <= '9') ||
					ascii == '.' || ascii == '_' || ascii == '-')
					sanitized.push_back(static_cast<char>(ascii));
				else
					sanitized.push_back('-');
				if (sanitized.size() == 48)
					break;
			}
			if (sanitized.empty())
				sanitized = "mod";
			return std::format(
				"dear-modding.mcm.{}.{:016x}",
				sanitized,
				HashText(a_folder));
		}

		struct CompatibilityLogRecord
		{
			std::string_view mod;
			std::string_view clientId;
			std::string_view page;
			size_t bindings{};
			size_t resolvedKeybinds{};
			size_t localUiStateRows{};
			size_t unsupported{};
			size_t unknownSources{};
			size_t undeclaredSettings{};
			size_t actions{};
			size_t images{};
		};

		void LogCompatibility(const CompatibilityLogRecord& a_record)
		{
			REX::INFO(
				"[dmui.mcm.compatibility] mod=\"{}\" client_id=\"{}\" page=\"{}\" bindings={} "
				"resolved_keybinds={} local_ui_state_rows={} unsupported={} "
				"unknown_sources={} undeclared_settings={} actions={} images={}"sv,
				a_record.mod,
				a_record.clientId,
				a_record.page,
				a_record.bindings,
				a_record.resolvedKeybinds,
				a_record.localUiStateRows,
				a_record.unsupported,
				a_record.unknownSources,
				a_record.undeclaredSettings,
				a_record.actions,
				a_record.images);
		}

		[[nodiscard]] size_t DescriptorCount(const MappedPage& a_page) noexcept
		{
			size_t count{};
			for (const auto& group : a_page.settings.groups)
				count += group.settings.size();
			return count;
		}

		[[nodiscard]] McmState CurrentMcmState() noexcept
		{
			return {
				s_mcmInstalled.load(std::memory_order_acquire),
				s_runtimeReady.load(std::memory_order_acquire)
			};
		}

		void LogErrors(const LoadResult& a_result)
		{
			for (const auto& diagnostic : a_result.diagnostics)
				LogDiagnostic(diagnostic);
		}

		void RegisterConfig(
			const std::filesystem::path& a_config,
			const TextResolver& a_textResolver,
			MenuTranslationSource a_translations,
			const RequirementContext& a_context,
			const UserKeybinds& a_keybinds) noexcept
		{
			try
			{
				auto result = LoadConfig(a_config, a_textResolver, s_text, a_translations, a_context);
				LogErrors(result);
				const auto folder = PathText(a_config.parent_path().filename());
				if (!result.configuration)
				{
					REX::ERROR(
						"DearModdingUI-MCM: {} could not be loaded ({} diagnostics)"sv,
						PathText(a_config),
						result.diagnostics.size());
					return;
				}

				// Broken configs still need a client to publish diagnostics to Health.
				if (result.pages.empty() && result.diagnostics.empty())
					return;
				const auto& configuration = *result.configuration;
				const auto displayName = result.displayName.empty() ?
					(configuration.modName.empty() ? folder : configuration.modName) :
					result.displayName;
				const auto clientId =
					ClientId(configuration.modName, folder);
				auto mod = std::make_unique<RegisteredMod>();
				mod->diagnostics = std::make_unique<RexDiagnosticReporter>(
					displayName,
					clientId,
					result.diagnostics);
				mod->modSettings = std::make_unique<ModSettingValueSource>(
					configuration.modName,
					s_scheduler,
					s_dispatcher,
					*mod->diagnostics);
				mod->properties =
					std::make_unique<PropertyValueSource>(
						s_scheduler,
						*mod->diagnostics);
				mod->values = std::make_unique<CompositeValueSource>(
					configuration.modName, s_events);
				mod->actions =
					std::make_unique<PapyrusActionExecutor>(
						s_scheduler,
						s_scaleform,
						*mod->diagnostics);
				mod->values->Add(s_globalValues);
				mod->values->Add(*mod->modSettings);
				mod->values->Add(*mod->properties);
				const auto version = F4SE::GetPluginVersion();
				mod->client = std::make_unique<dmui::Client>(
					clientId,
					displayName,
					dmui::Version{ version.major(), version.minor() },
					// MCM configs carry no icon field, so bridged mods cannot declare one.
					"plugs-connected",
					dmui::ClientOrigin{
						dmui::ClientOriginKind::kBridged,
						"MCM"
					});
				if (!mod->client->Connect())
				{
					if (mod->client->HostPresent())
					{
						REX::ERROR(
							"DearModdingUI-MCM: client {} was rejected ({})"sv,
							displayName,
							DMUI_ResultToString(mod->client->LastResult()));
					}
					s_mods.value.push_back(std::move(mod));
					return;
				}
				mod->diagnostics->AttachClient(*mod->client);
				if (!s_visibilityObserverRegistered)
				{
					auto* observedClient = mod->client.get();
					s_visibilityObserverRegistered =
						mod->client->AddFrameObserver([observedClient] {
							if (const auto visible =
									observedClient->IsMenuVisible())
								s_events.DispatchEvents(
									s_eventLifecycle.OverlayVisibilityChanged(
										*visible));
						}).has_value();
				}

				size_t descriptors{};
				auto declarations =
					LoadSettingsIni(a_config.parent_path() / "settings.ini");
				// MCM also accepts settings that exist only in the saved file.
				declarations.declarations.append_range(LoadSettingsIni(
					a_config.parent_path().parent_path().parent_path() / "Settings" /
					Support::PathFromUtf8(configuration.modName + ".ini")).declarations);
				const auto definitions =
					LoadKeybindDefinitions(a_config.parent_path() / "keybinds.json");
				for (size_t index = 0; index < result.pages.size(); ++index)
				{
					auto page =
						std::make_unique<MappedPage>(std::move(result.pages[index]));
					ApplyDeclarations(*page, declarations);
					ApplyKeybinds(
						*page,
						definitions,
						a_keybinds,
						*mod->diagnostics,
						EngineKeys::Label,
						s_text);
					// Only valid, unassigned shortcuts need enabling.
					for (auto& row : page->rows)
						if (row.keybindInertState &&
							row.keybindInertState->governingReason == InertReason::kKeybindUnbound)
							row.keybindInertState = ResolvedInertState{};
					ResolveActionAvailability(*page, *mod->actions);
					auto fileChoices = AttachFileChoices(
						*page,
						s_files,
						s_scheduler,
						*mod->diagnostics,
						PathText(a_config),
						s_text);
					BindPage(*page, *mod->values, CurrentMcmState, s_text);
					const auto summary = SummarizeCompatibility(*page);
					const auto compatibility =
						SummarizeActionableCompatibility(*page);
					if (!compatibility.empty())
					{
						page->settings.notes.push_back({
							compatibility.Render(s_text),
							false
						});
						mod->diagnostics->ReportSummary(
							DMUI_STATUS_SEVERITY_WARNING,
							page->displayName,
							compatibility.English());
					}
					LogCompatibility({
						displayName,
						clientId,
						page->displayName,
						summary.bindings,
						summary.resolvedKeybinds,
						summary.localUiStateRows,
						summary.unsupported,
						summary.unknownBindings,
						summary.undeclaredModSettings,
						summary.actions,
						summary.images
					});
					descriptors += DescriptorCount(*page);
					BindActions(
						*page,
						*mod->actions,
						*mod->values,
						*mod->diagnostics,
						s_text);
					AttachTextRendering(*page);
					auto resetHotkeys = AttachHotkeyEditors(*page, definitions, s_text);
					auto releaseImages =
						AttachImageRendering(*page, *mod->client, OpenGameMovieClip);
					auto* client = mod->client.get();
					const auto registered = client->AddPage(
						{
							.id = page->id.c_str(),
							.displayName = page->displayName.c_str(),
							.sortKey = static_cast<int32_t>(index)
						},
						[page = page.get(), values = mod->values.get(), client] {
							try
							{
								const auto revision = s_valueRevision.Current();
								values->PreparePage(
									*page, revision, s_menuRevision.Current(), CurrentMcmState());
								page->settings.Draw(*client);
							}
							catch (const std::exception& a_error)
							{
								REX::ERROR(
									"DearModdingUI-MCM: page draw failed: {}"sv,
									a_error.what());
							}
							catch (...)
							{
								REX::ERROR(
									"DearModdingUI-MCM: page draw failed"sv);
							}
						});
					if (!registered)
					{
						REX::ERROR(
							"DearModdingUI-MCM: page {} for {} was rejected ({})"sv,
							page->displayName,
							displayName,
							DMUI_ResultToString(client->LastResult()));
						continue;
					}
					mod->pages.push_back({
						std::move(page),
						std::move(fileChoices),
						std::move(releaseImages),
						std::move(resetHotkeys),
						*registered
					});
				}
				auto* observed = mod.get();
				if (!mod->client->AddPageActivityObserver(
						[observed,
						 modName = configuration.modName](
							const dmui::PageActivity& a_activity) {
							if (a_activity.kind ==
								dmui::PageActivityKind::kActivated)
							{
								s_events.DispatchEvents(
									s_eventLifecycle.PageActivated(modName));
							}
							else
							{
								for (auto& page : observed->pages)
								{
									if (page.handle == a_activity.previousPage)
									{
										page.releaseImages();
										page.resetHotkeys();
										break;
									}
								}
							}
							if (a_activity.kind ==
								dmui::PageActivityKind::kDeactivated)
							{
								const auto visible =
									observed->client->IsMenuVisible();
								s_events.DispatchEvents(
									s_eventLifecycle.PageDeactivated(
										modName,
										visible.value_or(true)));
								return;
							}
							for (auto& registered : observed->pages)
							{
								if (registered.handle == a_activity.activePage)
								{
									registered.fileChoices.Refresh();
									registered.page->valueRevision = 0;
									break;
								}
							}
						}))
				{
					REX::ERROR(
						"DearModdingUI-MCM: page activity observer for {} "
						"was rejected ({})"sv,
						displayName,
						DMUI_ResultToString(mod->client->LastResult()));
				}

				REX::INFO(
					"DearModdingUI-MCM: {} registered ({} pages, {} descriptors, {} diagnostics)"sv,
					displayName,
					mod->pages.size(),
					descriptors,
					result.diagnostics.size());
				s_mods.value.push_back(std::move(mod));
			}
			catch (const std::exception& error)
			{
				REX::ERROR(
					"DearModdingUI-MCM: {} failed: {}"sv,
					PathText(a_config),
					error.what());
			}
			catch (...)
			{
				REX::ERROR(
					"DearModdingUI-MCM: {} failed"sv,
					PathText(a_config));
			}
		}

		void DetectMcmInstallation() noexcept
		{
			const auto installed =
				::GetModuleHandleW(L"mcm.dll") != nullptr;
			s_mcmInstalled.store(installed, std::memory_order_release);
			REX::INFO(
				"DearModdingUI-MCM: Mod Configuration Menu installation: {} "
				"(mcm.dll is {})"sv,
				installed ? "installed" : "not installed",
				installed ? "loaded" : "not loaded");
			REX::INFO(
				"DearModdingUI-MCM: Papyrus runtime: not ready "
				"(load a save to change mod settings and properties)"sv);
			REX::INFO(
				"DearModdingUI-MCM: Papyrus callable ABI: {}"sv,
				REX::FModule::IsRuntimeOG() ? "OG (legacy MSVC)" : "NG/AE (modern MSVC)");
		}

		void DiscoverAndRegister() noexcept
		{
			try
			{
				const auto root =
					std::filesystem::current_path() / "Data" / "MCM" / "Config";
				std::error_code error;
				std::filesystem::directory_iterator entries{ root, error };
				if (error)
				{
					REX::INFO(
						"DearModdingUI-MCM: no MCM configuration directory was found"sv);
					return;
				}
				const auto bindingsPath = root.parent_path() / "Settings" / "Keybinds.json";
				UserKeybinds keybinds;
				if (RecoverUserKeybinds(Files::MoveWithWriteThrough, bindingsPath))
					keybinds = LoadUserKeybinds(bindingsPath);
				else
					keybinds.state = KeybindFileState::kMalformed;
				// Resolvers run only while configs load, inside this handle's lifetime.
				const auto translator = AcquireTranslator();
				const auto language = ReadGameLanguage();
				auto* data = RE::TESDataHandler::GetSingleton();
				if (!data)
				{
					REX::ERROR("DearModdingUI-MCM: cannot check plugin requirements without game data"sv);
					return;
				}
				RequirementContext context;
				context.pluginLoaded = [data](std::string_view name) {
					return data->LookupLoadedModByName(name) || data->LookupLoadedLightModByName(name);
				};
				if (const auto* mcm = F4SE::GetPluginInfo("F4MCM"))
					context.mcmVersion = mcm->version;
				for (const auto& entry : entries)
				{
					if (!entry.is_directory(error))
					{
						error.clear();
						continue;
					}
					const auto config = entry.path() / "config.json";
					if (std::filesystem::is_regular_file(config, error))
					{
						if (translator)
							translator->AddTranslationsMod(
								PathText(entry.path().filename()).c_str());
						RegisterConfig(
							config,
							ModTextResolver(
								translator.get(),
								PathText(entry.path().filename())),
							{ language, ReadTranslationFile },
							context,
							keybinds);
					}
					error.clear();
				}
			}
			catch (const std::exception& error)
			{
				REX::ERROR(
					"DearModdingUI-MCM: discovery failed: {}"sv,
					error.what());
			}
			catch (...)
			{
				REX::ERROR("DearModdingUI-MCM: discovery failed"sv);
			}
		}

		void RegisterConfigsOnce() noexcept
		{
			if (s_configsRegistered.exchange(true, std::memory_order_acq_rel))
				return;
			DiscoverAndRegister();
		}

		void MessageListener(
			F4SE::MessagingInterface::Message* a_message) noexcept
		{
			if (!a_message)
				return;
			if (a_message->type == F4SE::MessagingInterface::kPostPostLoad)
			{
				DetectMcmInstallation();
			}
			else if (a_message->type ==
					F4SE::MessagingInterface::kPreLoadGame)
			{
				s_runtimeReady.store(false, std::memory_order_release);
			}
			else if (a_message->type ==
					F4SE::MessagingInterface::kGameDataReady)
			{
				if (a_message->data)
					s_valueRevision.Advance();
			}
			else if (a_message->type ==
						F4SE::MessagingInterface::kPostLoadGame ||
					a_message->type == F4SE::MessagingInterface::kNewGame ||
					a_message->type == F4SE::MessagingInterface::kGameLoaded)
			{
				const auto wasReady =
					s_runtimeReady.exchange(true, std::memory_order_acq_rel);
				if (!wasReady)
					REX::INFO(
						"DearModdingUI-MCM: Papyrus runtime: ready"sv);
				if (a_message->type == F4SE::MessagingInterface::kGameLoaded)
				{
					if (s_mcmInstalled.load(std::memory_order_acquire))
						ObserveMenuRefresh(s_menuRevision);
					RegisterConfigsOnce();
				}
				s_valueRevision.Advance();
			}
		}

		[[nodiscard]] bool InitializePlugin(
			const F4SE::LoadInterface* a_f4se) noexcept
		{
			static std::once_flag once;
			static bool initialized{ false };
			std::call_once(once, [&]() noexcept {
				F4SE::Init(a_f4se);
				auto* scaleform = F4SE::GetScaleformInterface();
				if (!scaleform || !scaleform->Register("dmui_mcm", ObserveMcmMovie))
					REX::WARN("DearModdingUI-MCM: native MCM controls unavailable"sv);
				auto* messaging = F4SE::GetMessagingInterface();
				if (!messaging || !messaging->RegisterListener(MessageListener))
				{
					REX::ERROR(
						"DearModdingUI-MCM: F4SE message listener registration failed"sv);
					return;
				}
				initialized = true;
				REX::INFO("DearModdingUI-MCM initialized"sv);
			});
			return initialized;
		}
	}
}

F4SE_PLUGIN_QUERY(
	const F4SE::QueryInterface* a_f4se,
	F4SE::PluginInfo* a_info)
{
	if (!a_f4se || !a_info ||
		a_f4se->RuntimeVersion() < REL::Version(F4SE::RUNTIME_1_10_163))
		return false;

	if (const auto* data = F4SE::PluginVersionData::GetSingleton())
	{
		a_info->infoVersion = F4SE::PluginInfo::kVersion;
		a_info->name = data->GetPluginName().data();
		a_info->version = data->GetPluginVersion().pack();
	}
	return true;
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	return DearModdingUI::MCM::InitializePlugin(a_f4se);
}
