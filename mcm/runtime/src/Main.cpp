#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/MCM/BridgeTextCatalog.h>
#include <DearModdingUI/MCM/DiagnosticLogging.h>
#include <DearModdingUI/MCM/ConfigDiscovery.h>
#include <DearModdingUI/MCM/ExternalEventDispatcher.h>
#include <DearModdingUI/MCM/F4SETaskScheduler.h>
#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/GamePapyrusDispatcher.h>
#include <DearModdingUI/MCM/GameScaleformInvoker.h>
#include <DearModdingUI/MCM/GlobalValueSource.h>
#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/ModSettingValueSource.h>
#include <DearModdingUI/MCM/PapyrusActionExecutor.h>
#include <DearModdingUI/MCM/PropertyValueSource.h>
#include <DearModdingUI/MCM/RexDiagnosticReporter.h>
#include <DearModdingUI/MCM/SettingsIni.h>

#include <DearModdingUI/MCM/BridgedMod.h>
#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/Win32FileListingAdapter.h>

#include <DearModdingUI/Client.h>

#include <F4SE/F4SE.h>
#include <RE/B/BSScript_IStackCallbackFunctor.h>
#include <REX/FModule.h>
#include <REX/REX.h>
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
			std::unique_ptr<RexDiagnosticReporter> diagnostics;
			std::unique_ptr<ModSettingValueSource> modSettings;
			std::unique_ptr<PropertyValueSource> properties;
			std::unique_ptr<CompositeValueSource> values;
			std::unique_ptr<PapyrusActionExecutor> actions;
			// Last, so it goes first: its pages use the services above.
			std::unique_ptr<BridgedMod> bridge;
		};

		std::atomic_bool s_mcmInstalled{ false };
		std::atomic_bool s_runtimeReady{ false };
		std::atomic_bool s_configsRegistered{ false };
		// Declared before s_mods because pages hold it by reference.
		BridgeTextCatalog s_text;
		GlobalValueSource s_globalValues;
		F4SETaskScheduler s_scheduler;
		GamePapyrusDispatcher s_dispatcher;
		GameScaleformInvoker s_scaleform;
		Win32FileListingAdapter s_files;
		ExternalEventDispatcher s_events{ s_scheduler };
		McmEventLifecycle s_eventLifecycle;
		bool s_visibilityObserverRegistered{};
		std::vector<std::unique_ptr<RegisteredMod>> s_mods;

		[[nodiscard]] std::string PathText(
			const std::filesystem::path& a_path)
		{
			return Support::PathToUtf8(a_path).value_or(std::string{});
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
			const UserKeybinds& a_keybinds) noexcept
		{
			try
			{
				auto result = LoadConfig(a_config, a_textResolver, s_text);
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

				const auto& configuration = *result.configuration;
				auto identity = MakeModIdentity(result, folder);
				const auto displayName = identity.displayName;
				const auto clientId = identity.clientId;
				auto mod = std::make_unique<RegisteredMod>();
				mod->diagnostics = std::make_unique<RexDiagnosticReporter>(
					displayName,
					clientId,
					result.diagnostics);
				mod->modSettings = std::make_unique<ModSettingValueSource>(
					configuration.modName,
					s_events,
					s_scheduler,
					s_dispatcher,
					*mod->diagnostics);
				mod->properties =
					std::make_unique<PropertyValueSource>(
						s_scheduler,
						*mod->diagnostics);
				mod->values = std::make_unique<CompositeValueSource>();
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
						CurrentMcmState
					});
				auto& client = mod->bridge->Client();
				if (const auto connected = client.Connect(); !connected)
				{
					if (connected != DMUI_RESULT_HOST_NOT_INITIALIZED)
					{
						REX::ERROR(
							"DearModdingUI-MCM: client {} was rejected ({})"sv,
							displayName,
							connected.Name());
					}
					s_mods.push_back(std::move(mod));
					return;
				}
				mod->diagnostics->AttachClient(client);
				if (!s_visibilityObserverRegistered)
				{
					auto* observedClient = &client;
					s_visibilityObserverRegistered = static_cast<bool>(
						client.AddFrameObserver([observedClient] {
							if (const auto visible = MenuVisible(*observedClient))
								s_events.DispatchEvents(
									s_eventLifecycle.OverlayVisibilityChanged(
										*visible));
						}));
				}

				const auto emittedRows = mod->bridge->AddPages(
					std::move(result.pages),
					a_config,
					a_keybinds,
					[&](const MappedPage& a_page,
						const PageCompatibilitySummary& a_summary,
						const Support::Message& a_compatibility) {
						if (!a_compatibility.empty())
							mod->diagnostics->ReportSummary(
								dmui::Severity::kWarning,
								a_page.displayName,
								a_compatibility.English());
						LogCompatibility({
							displayName,
							clientId,
							a_page.displayName,
							a_summary.bindings,
							a_summary.resolvedKeybinds,
							a_summary.localUiStateRows,
							a_summary.unsupported,
							a_summary.unknownBindings,
							a_summary.undeclaredModSettings,
							a_summary.actions,
							a_summary.images
						});
					},
					[&](const MappedPage& a_page) {
						REX::ERROR(
							"DearModdingUI-MCM: page {} for {} was rejected"sv,
							a_page.displayName,
							displayName);
					});
				auto* observed = mod.get();
				if (const auto observerResult = client.AddPageActivityObserver(
						[observed,
						 modName = configuration.modName](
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
								return;
							}
							observed->bridge->PageActivated(a_activity.active);
						});
					!observerResult)
				{
					REX::ERROR(
						"DearModdingUI-MCM: page activity observer for {} "
						"was rejected ({})"sv,
						displayName,
						observerResult.Name());
				}

				REX::INFO(
					"DearModdingUI-MCM: {} registered ({} pages, {} rows, {} diagnostics)"sv,
					displayName,
					mod->bridge->PageCount(),
					emittedRows,
					result.diagnostics.size());
				s_mods.push_back(std::move(mod));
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
				const auto found = DiscoverConfigs(
					std::filesystem::current_path() / "Data",
					[](const std::filesystem::path& a_config,
						const UserKeybinds& a_keybinds) {
						RegisterConfig(
							a_config,
							HostTextResolver(
								PathText(a_config.parent_path().filename())),
							a_keybinds);
					});
				if (!found)
					REX::INFO(
						"DearModdingUI-MCM: no MCM configuration directory was found"sv);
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

		void RefreshValues() noexcept
		{
			for (const auto& mod : s_mods)
				mod->bridge->RefreshAll();
		}

		// Load messages arrive on save-load job threads; s_mods is main-thread only.
		void ScheduleRefresh() noexcept
		{
			try
			{
				s_scheduler.Schedule([] { RefreshValues(); });
			}
			catch (const std::exception& error)
			{
				REX::ERROR(
					"DearModdingUI-MCM: value refresh could not be scheduled: {}"sv,
					error.what());
			}
			catch (...)
			{
				REX::ERROR(
					"DearModdingUI-MCM: value refresh could not be scheduled"sv);
			}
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
					ScheduleRefresh();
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
					RegisterConfigsOnce();
				ScheduleRefresh();
			}
		}

		[[nodiscard]] bool InitializePlugin(
			const F4SE::LoadInterface* a_f4se) noexcept
		{
			static std::once_flag once;
			static bool initialized{ false };
			std::call_once(once, [&]() noexcept {
				F4SE::Init(a_f4se);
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
