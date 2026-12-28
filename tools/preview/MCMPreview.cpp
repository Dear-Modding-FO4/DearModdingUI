#include "PreviewOptions.h"
#include "Scenarios.h"

#include <DearModdingUI/MCM/ActionExecutor.h>
#include <DearModdingUI/MCM/BridgeTextCatalog.h>
#include <DearModdingUI/MCM/BridgedMod.h>
#include <DearModdingUI/MCM/ConfigDiscovery.h>
#include <DearModdingUI/MCM/ImmediateTaskScheduler.h>
#include <DearModdingUI/MCM/Keybinds.h>
#include <DearModdingUI/MCM/Win32FileListingAdapter.h>

#include <Platform/input/EngineKeys.h>
#include <Support/Runtime.h>

#include <cstdio>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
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

		// Every action is unsupported, so none is bound and Execute never runs.
		class RefusingActions final : public Mcm::ActionExecutor
		{
		public:
			[[nodiscard]] std::optional<std::string> UnsupportedReason(
				const Mcm::Action&) const noexcept override
			{
				return "The desktop preview does not run game actions.";
			}

			void Execute(Mcm::ActionInvocation, Mcm::ActionCompletion) override {}
		};

		struct PreviewMod
		{
			explicit PreviewMod(std::span<const Mcm::Diagnostic> a_pending) :
				diagnostics({}, a_pending)
			{}

			MemoryValues values;
			RefusingActions actions;
			Mcm::ImmediateTaskScheduler scheduler;
			// Config paths name the game's Data folder, which is the preview's.
			Mcm::Win32FileListingAdapter files{
				DearModdingUI::Support::GetRuntimeDirectory()
			};
			Mcm::ClientDiagnosticReporter diagnostics;
			// Last, so it goes first: its pages use the services above.
			std::unique_ptr<Mcm::BridgedMod> bridge;
		};

		// Declared before the mods because their pages use it.
		Mcm::BridgeTextCatalog s_text;
		// The preview loads no saves and runs no scripts.
		const DearModdingUI::Support::Revision s_unchanged;
		std::vector<std::unique_ptr<PreviewMod>> s_mods;

		void RegisterConfig(
			const Mcm::ConfigFolder& a_folder,
			const Mcm::UserKeybinds& a_keybinds,
			Mcm::McmState a_state)
		{
			auto result = Mcm::LoadConfig(
				a_folder.config,
				Mcm::HostTextResolver(a_folder.name),
				s_text);
			if (!result.configuration)
			{
				std::fprintf(stderr, "dmui-preview: MCM config %s could not be loaded\n",
					a_folder.name.c_str());
				return;
			}
			auto mod = std::make_unique<PreviewMod>(result.diagnostics);
			mod->bridge = std::make_unique<Mcm::BridgedMod>(
				Mcm::MakeModIdentity(result, a_folder.name),
				dmui::Version{ 1, 0 },
				Mcm::BridgeServices{
					s_text,
					mod->values,
					mod->actions,
					mod->scheduler,
					mod->files,
					mod->diagnostics,
					[a_state] { return a_state; },
					s_unchanged,
					s_unchanged,
					DearModdingUI::EngineKeys::Label
				});
			const auto opened = mod->bridge->Open(
				std::move(result.pages),
				a_folder.config,
				Mcm::LoadKeybindDefinitions(
					a_folder.config.parent_path() / "keybinds.json"),
				a_keybinds);
			if (!opened.connected)
			{
				std::fprintf(stderr, "dmui-preview: MCM client %s was rejected (%s)\n",
					a_folder.name.c_str(), opened.connected.Name());
				return;
			}
			for (const auto& page : opened.pages)
			{
				if (!page.registered)
					std::fprintf(stderr, "dmui-preview: MCM page %s of %s was rejected\n",
						page.name.c_str(), a_folder.name.c_str());
			}
			s_mods.push_back(std::move(mod));
		}
	}

	void Scenarios::RegisterMCM(const PreviewOptions& a_options)
	{
		const auto data =
			std::filesystem::path{ DearModdingUI::Support::GetRuntimeDirectory() } / "Data";
		const auto keybinds =
			Mcm::LoadUserKeybinds(data / "MCM" / "Settings" / "Keybinds.json");
		(void)Mcm::DiscoverConfigs(data, [&](const Mcm::ConfigFolder& a_folder) {
			RegisterConfig(a_folder, keybinds, a_options.mcmState);
		});
	}
}
