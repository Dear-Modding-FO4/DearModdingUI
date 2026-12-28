#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/MCM/BridgeTextCatalog.h>
#include <DearModdingUI/MCM/DiagnosticLogging.h>
#include <DearModdingUI/MCM/ConfigDiscovery.h>
#include <DearModdingUI/MCM/ExternalEventDispatcher.h>
#include <DearModdingUI/MCM/F4SETaskScheduler.h>
#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/GameMovieClip.h>
#include <DearModdingUI/MCM/GameScaleformInvoker.h>
#include <DearModdingUI/MCM/GlobalValueSource.h>
#include <DearModdingUI/MCM/HotkeyEditor.h>
#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/ModSettingValueSource.h>
#include <DearModdingUI/MCM/NativeMCM.h>
#include <DearModdingUI/MCM/PapyrusActionExecutor.h>
#include <DearModdingUI/MCM/PropertyValueSource.h>
#include <DearModdingUI/MCM/Standalone.h>

#include <DearModdingUI/MCM/BridgedMod.h>
#include <DearModdingUI/MCM/ClientDiagnosticReporter.h>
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
		struct RegisteredMod
		{
			std::unique_ptr<ClientDiagnosticReporter> diagnostics;
			std::unique_ptr<ModSettingValueSource> modSettings;
			std::unique_ptr<PropertyValueSource> properties;
			std::unique_ptr<CompositeValueSource> values;
			std::unique_ptr<PapyrusActionExecutor> actions;
			// Last, so it goes first: its pages use the services above.
			std::unique_ptr<BridgedMod> bridge;
		};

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
			return [a_translator, host = HostTextResolver(std::move(a_owner))](
					   std::string_view a_key) {
				auto text = host(a_key);
				return text || !a_translator ? text : ResolveGameText(*a_translator, a_key);
			};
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

		// Unknown until the host is ready.
		[[nodiscard]] std::optional<bool> MenuVisible(
			const dmui::Client& a_client) noexcept
		{
			const auto state = a_client.State();
			if (state.state != DMUI_HOST_STATE_READY)
				return std::nullopt;
			return state.menuVisible != 0;
		}

		[[nodiscard]] McmState CurrentMcmState() noexcept
		{
			return { s_runtimeReady.load(std::memory_order_acquire) };
		}

		void LogErrors(const LoadResult& a_result)
		{
			for (const auto& diagnostic : a_result.diagnostics)
				LogDiagnostic(diagnostic);
		}

		void RegisterConfig(
			const ConfigFolder& a_folder,
			const RE::BSScaleformTranslator* a_translator,
			MenuTranslationSource a_translations,
			const RequirementContext& a_context,
			const UserKeybinds& a_keybinds) noexcept
		{
			try
			{
				const auto& config = a_folder.config;
				auto result = LoadConfig(
					config,
					ModTextResolver(a_translator, a_folder.name),
					s_text,
					a_translations,
					a_context);
				LogErrors(result);
				if (!result.configuration)
				{
					REX::ERROR(
						"DearModdingUI-MCM: {} could not be loaded ({} diagnostics)"sv,
						PathText(config),
						result.diagnostics.size());
					return;
				}

				// Broken configs still need a client to publish diagnostics to Health.
				if (result.pages.empty() && result.diagnostics.empty())
					return;
				const auto& configuration = *result.configuration;
				auto identity = MakeModIdentity(result, a_folder.name);
				const auto displayName = identity.displayName;
				const auto clientId = identity.clientId;
				auto mod = std::make_unique<RegisteredMod>();
				mod->diagnostics = std::make_unique<ClientDiagnosticReporter>(
					ClientDiagnosticReporter::Hooks{
						[displayName, clientId](const Diagnostic& a_diagnostic) {
							LogDiagnostic(a_diagnostic, { displayName, clientId });
						},
						[displayName, clientId](std::string_view a_message) {
							REX::ERROR(
								"{} mod=\"{}\" client_id=\"{}\" {}"sv,
								kDiagnosticLogTag,
								displayName,
								clientId,
								a_message);
						} },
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
				mod->bridge = std::make_unique<BridgedMod>(
					std::move(identity),
					dmui::Version{
						static_cast<uint16_t>(version.major()),
						static_cast<uint16_t>(version.minor())
					},
					BridgeServices{
						s_text,
						*mod->values,
						*mod->actions,
						s_scheduler,
						s_files,
						*mod->diagnostics,
						CurrentMcmState,
						s_valueRevision,
						s_menuRevision,
						EngineKeys::Label,
						GameKeybindEditors(s_text),
						OpenGameMovieClip
					});
				const auto definitions =
					LoadKeybindDefinitions(config.parent_path() / "keybinds.json");
				Standalone::AddHotkeys(definitions, *mod->actions);
				auto* observed = mod.get();
				const auto opened = mod->bridge->Open(
					std::move(result.pages),
					config,
					definitions,
					a_keybinds,
					[observed, modName = configuration.modName](
						const dmui::PageActivity& a_activity) {
						if (a_activity.kind ==
							dmui::PageActivityKind::kActivated)
						{
							s_events.DispatchEvents(
								s_eventLifecycle.PageActivated(modName));
						}
						if (a_activity.kind ==
							dmui::PageActivityKind::kDeactivated)
						{
							const auto visible =
								MenuVisible(observed->bridge->Client());
							s_events.DispatchEvents(
								s_eventLifecycle.PageDeactivated(
									modName,
									visible.value_or(true)));
						}
					});
				if (!opened.connected)
				{
					if (opened.connected != DMUI_RESULT_HOST_NOT_INITIALIZED)
					{
						REX::ERROR(
							"DearModdingUI-MCM: client {} was rejected ({})"sv,
							displayName,
							opened.connected.Name());
					}
					s_mods.value.push_back(std::move(mod));
					return;
				}
				if (!s_visibilityObserverRegistered)
				{
					auto* observedClient = &mod->bridge->Client();
					s_visibilityObserverRegistered = static_cast<bool>(
						observedClient->AddFrameObserver([observedClient] {
							if (const auto visible = MenuVisible(*observedClient))
								s_events.DispatchEvents(
									s_eventLifecycle.OverlayVisibilityChanged(
										*visible));
						}));
				}

				size_t registered{};
				size_t emittedRows{};
				for (const auto& page : opened.pages)
				{
					const auto& summary = page.compatibility;
					LogCompatibility({
						displayName,
						clientId,
						page.name,
						summary.bindings,
						summary.resolvedKeybinds,
						summary.localUiStateRows,
						summary.unsupported,
						summary.unknownBindings,
						summary.undeclaredModSettings,
						summary.actions,
						summary.images
					});
					emittedRows += page.emittedRows;
					if (page.registered)
						++registered;
					else
						REX::ERROR(
							"DearModdingUI-MCM: page {} for {} was rejected"sv,
							page.name,
							displayName);
				}
				if (!opened.observer)
				{
					REX::ERROR(
						"DearModdingUI-MCM: page activity observer for {} "
						"was rejected ({})"sv,
						displayName,
						opened.observer.Name());
				}

				REX::INFO(
					"DearModdingUI-MCM: {} registered ({} pages, {} rows, {} diagnostics)"sv,
					displayName,
					registered,
					emittedRows,
					result.diagnostics.size());
				s_mods.value.push_back(std::move(mod));
			}
			catch (const std::exception& error)
			{
				REX::ERROR(
					"DearModdingUI-MCM: {} failed: {}"sv,
					PathText(a_folder.config),
					error.what());
			}
			catch (...)
			{
				REX::ERROR(
					"DearModdingUI-MCM: {} failed"sv,
					PathText(a_folder.config));
			}
		}

		void DetectMcmInstallation() noexcept
		{
			REX::INFO("DearModdingUI-MCM: settings and hotkeys belong to {}"sv,
				Standalone::Active() ? "this bridge" : "mcm.dll");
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
				const auto root = std::filesystem::current_path() / "Data";
				const auto bindingsPath = root / "MCM" / "Settings" / "Keybinds.json";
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
				if (Standalone::Active())
					context.mcmVersion = Standalone::kMcmVersion;
				else if (const auto* mcm = F4SE::GetPluginInfo("F4MCM"))
					context.mcmVersion = mcm->version;
				const auto found = DiscoverConfigs(root, [&](const ConfigFolder& a_folder) {
					if (translator)
						translator->AddTranslationsMod(a_folder.name.c_str());
					RegisterConfig(
						a_folder,
						translator.get(),
						{ language, ReadTranslationFile },
						context,
						keybinds);
				});
				if (!found)
				{
					REX::INFO(
						"DearModdingUI-MCM: no MCM configuration directory was found"sv);
					return;
				}
				if (Standalone::Active())
				{
					Standalone::UseBindings(std::move(keybinds));
					Standalone::ListenForHotkeys();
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
				Standalone::RegisterScripts();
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
