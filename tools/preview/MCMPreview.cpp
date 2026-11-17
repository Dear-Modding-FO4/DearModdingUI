#include "PreviewOptions.h"
#include "Scenarios.h"

#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/BridgeTextCatalog.h>
#include <DearModdingUI/MCM/BridgedMod.h>
#include <DearModdingUI/MCM/ConfigDiscovery.h>
#include <DearModdingUI/MCM/Win32FileListingAdapter.h>

#include <Support/Runtime.h>
#include <Support/Utf8.h>

#include <cstdio>
#include <cwchar>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

// Bridges the MCM configs under the preview's Data folder, with fake services.
namespace DearModdingUIPreview
{
	namespace
	{
		namespace Mcm = DearModdingUI::MCM;

		// A value reads as its parsed default until something writes it.
		class MemoryValues final : public Mcm::ValueSource
		{
		public:
			[[nodiscard]] bool Supports(Mcm::SourceFamily a_family) const noexcept override
			{
				return a_family != Mcm::SourceFamily::kUnknown;
			}

			[[nodiscard]] Mcm::ValueSnapshot Read(
				const Mcm::MappedBinding& a_binding) const override
			{
				const auto value =
					m_values.try_emplace(a_binding.cacheKey, a_binding.target).first;
				return Mcm::ReadyValue{ value->second, m_generation };
			}

			[[nodiscard]] uint64_t Refresh(const Mcm::MappedBinding&) override
			{
				return ++m_generation;
			}

			[[nodiscard]] Mcm::ValueSnapshot Write(
				const Mcm::MappedBinding& a_binding,
				const Mcm::Scalar& a_value) override
			{
				m_values.insert_or_assign(a_binding.cacheKey, a_value);
				return Mcm::ReadyValue{ a_value, ++m_generation };
			}

		private:
			mutable std::unordered_map<std::string, Mcm::Scalar> m_values;
			uint64_t m_generation{};
		};

		class RefusingActions final : public Mcm::ActionExecutor
		{
		public:
			[[nodiscard]] std::optional<std::string> UnsupportedReason(
				const Mcm::Action&) const noexcept override
			{
				return "The desktop preview does not run game actions.";
			}

			void Execute(Mcm::ActionInvocation, Mcm::ActionCompletion a_completion) override
			{
				a_completion({
					Mcm::ActionExecutionStatus::kUnsupported,
					"The desktop preview does not run game actions."
				});
			}
		};

		// Captures must be deterministic, so work runs inline.
		class ImmediateScheduler final : public Mcm::TaskScheduler
		{
		public:
			void Schedule(std::function<void()> a_work) override { a_work(); }
			void ScheduleUi(std::function<void()> a_work) override { a_work(); }
			void ScheduleBackground(std::function<void()> a_work) override { a_work(); }
		};

		// Config paths name the game's Data folder, which is the preview's.
		class DataFiles final : public Mcm::FileListingAdapter
		{
		public:
			explicit DataFiles(std::filesystem::path a_dataRoot) :
				m_dataRoot(std::move(a_dataRoot))
			{}

			[[nodiscard]] Mcm::FileListingResult List(
				std::string_view a_path,
				std::string_view a_mask) override
			{
				auto path = DearModdingUI::Support::PathFromUtf8(a_path);
				const auto first = path.begin();
				if (path.is_relative() && first != path.end() &&
					_wcsicmp(first->c_str(), L"Data") == 0)
				{
					auto resolved = m_dataRoot;
					for (auto part = std::next(first); part != path.end(); ++part)
						resolved /= *part;
					path = std::move(resolved);
				}
				return m_files.List(
					DearModdingUI::Support::PathToUtf8(path).value_or(std::string{}),
					a_mask);
			}

		private:
			std::filesystem::path m_dataRoot;
			Mcm::Win32FileListingAdapter m_files;
		};

		// Problems reach the host's Health page through the mod's client.
		class ClientDiagnostics final : public Mcm::DiagnosticReporter
		{
		public:
			void Report(Mcm::Diagnostic a_diagnostic) noexcept override
			{
				try
				{
					if (m_client)
						Send(a_diagnostic);
					else
						m_pending.push_back(std::move(a_diagnostic));
				}
				catch (...)
				{}
			}

			void Attach(dmui::Client& a_client) noexcept
			{
				m_client = &a_client;
				for (const auto& diagnostic : m_pending)
					Send(diagnostic);
				m_pending.clear();
			}

		private:
			void Send(const Mcm::Diagnostic& a_diagnostic) const noexcept
			{
				m_client->ReportDiagnostic({
					.summary = a_diagnostic.message,
					.detail = a_diagnostic.location,
					.scope = a_diagnostic.source,
					.severity = a_diagnostic.severity ==
							Mcm::DiagnosticSeverity::kWarning ?
						dmui::Severity::kWarning :
						dmui::Severity::kError
				});
			}

			dmui::Client* m_client{};
			std::vector<Mcm::Diagnostic> m_pending;
		};

		struct PreviewMod
		{
			MemoryValues values;
			RefusingActions actions;
			ImmediateScheduler scheduler;
			std::unique_ptr<DataFiles> files;
			ClientDiagnostics diagnostics;
			// Last, so it goes first: its pages use the services above.
			std::unique_ptr<Mcm::BridgedMod> bridge;
		};

		[[nodiscard]] Mcm::McmState StateOf(std::string_view a_name) noexcept
		{
			if (a_name == "no-save")
				return { true, false };
			if (a_name == "not-installed")
				return { false, true };
			return { true, true };
		}

		// Declared before the mods because their pages use it.
		Mcm::BridgeTextCatalog s_text;
		std::vector<std::unique_ptr<PreviewMod>> s_mods;

		void RegisterConfig(
			const std::filesystem::path& a_config,
			const std::filesystem::path& a_dataRoot,
			const Mcm::UserKeybinds& a_keybinds,
			Mcm::McmState a_state)
		{
			namespace Support = DearModdingUI::Support;
			const auto folder =
				Support::PathToUtf8(a_config.parent_path().filename()).value_or(std::string{});
			auto result = Mcm::LoadConfig(a_config, Mcm::HostTextResolver(folder), s_text);
			auto mod = std::make_unique<PreviewMod>();
			for (auto& diagnostic : result.diagnostics)
				mod->diagnostics.Report(diagnostic);
			if (!result.configuration)
			{
				std::fprintf(stderr, "dmui-preview: MCM config %s could not be loaded\n",
					folder.c_str());
				return;
			}
			mod->files = std::make_unique<DataFiles>(a_dataRoot);
			mod->bridge = std::make_unique<Mcm::BridgedMod>(
				Mcm::MakeModIdentity(result, folder),
				dmui::Version{ 1, 0 },
				Mcm::BridgeServices{
					s_text,
					mod->values,
					mod->actions,
					mod->scheduler,
					*mod->files,
					mod->diagnostics,
					[a_state] { return a_state; }
				});
			auto& client = mod->bridge->Client();
			if (const auto connected = client.Connect(); !connected)
			{
				std::fprintf(stderr, "dmui-preview: MCM client %s was rejected (%s)\n",
					folder.c_str(), connected.Name());
				return;
			}
			mod->diagnostics.Attach(client);
			auto* bridge = mod->bridge.get();
			mod->bridge->AddPages(
				std::move(result.pages),
				a_config,
				a_keybinds,
				[&client](const Mcm::MappedPage& a_page,
					const Mcm::PageCompatibilitySummary&,
					const DearModdingUI::Support::Message& a_compatibility) {
					if (!a_compatibility.empty())
						client.ReportDiagnostic({
							.summary = a_compatibility.English(),
							.scope = a_page.displayName,
							.severity = dmui::Severity::kWarning
						});
				},
				[&folder](const Mcm::MappedPage& a_page) {
					std::fprintf(stderr, "dmui-preview: MCM page %s of %s was rejected\n",
						a_page.id.c_str(), folder.c_str());
				});
			client.AddPageActivityObserver([bridge](const dmui::PageActivity& a_activity) {
				if (a_activity.kind != dmui::PageActivityKind::kDeactivated)
					bridge->PageActivated(a_activity.active);
			});
			s_mods.push_back(std::move(mod));
		}
	}

	void RegisterMCMPreview(const PreviewOptions& a_options)
	{
		const auto dataRoot =
			std::filesystem::path{ DearModdingUI::Support::GetRuntimeDirectory() } / "Data";
		const auto state = StateOf(a_options.mcmState);
		(void)Mcm::DiscoverConfigs(
			dataRoot,
			[&](const std::filesystem::path& a_config, const Mcm::UserKeybinds& a_keybinds) {
				RegisterConfig(a_config, dataRoot, a_keybinds, state);
			});
	}
}
