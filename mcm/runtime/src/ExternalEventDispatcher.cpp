#include <DearModdingUI/MCM/ExternalEventDispatcher.h>
#include <DearModdingUI/MCM/ExternalEvents.h>

#include <F4SE/F4SE.h>
#include <RE/B/BSScript_IStackCallbackFunctor.h>
#include <RE/B/BSScript_IVirtualMachine.h>
#include <RE/G/GameScript.h>
#include <RE/M/MenuOpenCloseEvent.h>
#include <RE/P/PauseMenu.h>
#include <RE/U/UI.h>

#include <utility>

namespace DearModdingUI::MCM
{
	namespace
	{
		struct DispatchContext
		{
			std::string event;
			std::vector<RE::BSFixedString> arguments;
		};

		void F4SEAPI DispatchRegistrant(
			uint64_t a_handle,
			const char* a_scriptName,
			const char* a_callbackName,
			void* a_data)
		{
			try
			{
				auto* context = static_cast<DispatchContext*>(a_data);
				auto* gameVm = RE::GameVM::GetSingleton();
				auto vm = gameVm ? gameVm->GetVM() : nullptr;
				if (!context || !vm || !a_scriptName || !a_callbackName)
					return;
				RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
				(void)vm->DispatchMethodCall(
					a_handle,
					RE::BSFixedString{ a_scriptName },
					RE::BSFixedString{ a_callbackName },
					[arguments = context->arguments](
						RE::BSScrapArray<RE::BSScript::Variable>& a_target) {
						a_target.resize(static_cast<uint32_t>(
							arguments.size()));
						for (uint32_t index = 0;
							 index < arguments.size();
							 ++index)
							a_target[index] = arguments[index];
						return true;
					},
					callback);
			}
			catch (...)
			{}
		}

		void Dispatch(DispatchContext& a_context) noexcept
		{
			try
			{
				if (const auto* papyrus = F4SE::GetPapyrusInterface())
					papyrus->GetExternalEventRegistrations(
						a_context.event,
						&a_context,
						DispatchRegistrant);
			}
			catch (...)
			{}
		}

		// Only the script engine hears this; the game's own menu code does not.
		void SendPauseMenuClosed() noexcept
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui || ui->GetMenuOpen(RE::PauseMenu::MENU_NAME))
				return;
			using Sink = RE::BSTEventSink<RE::MenuOpenCloseEvent>;
			// GameScript::MenuEventHandler, whose first base is the sink.
			static const REL::Relocation<Sink**> handler{
				REL::VariantID{ 1562790, 2701898 }
			};
			if (auto* sink = *handler)
				sink->ProcessEvent(
					{ RE::PauseMenu::MENU_NAME, false },
					ui->GetEventSource<RE::MenuOpenCloseEvent>());
		}

		[[nodiscard]] std::vector<RE::BSFixedString> ToArguments(
			const std::vector<std::string>& a_arguments)
		{
			std::vector<RE::BSFixedString> result;
			result.reserve(a_arguments.size());
			for (const auto& argument : a_arguments)
				result.emplace_back(argument);
			return result;
		}
	}

	ExternalEventDispatcher::ExternalEventDispatcher(
		TaskScheduler& a_scheduler) :
		scheduler_(a_scheduler)
	{}

	void ExternalEventDispatcher::SettingChanged(
		std::string_view a_modName,
		std::string_view a_controlId) noexcept
	{
		settingsChanged_ = true;
		std::vector<RE::BSFixedString> arguments{
			RE::BSFixedString{ a_modName },
			RE::BSFixedString{ a_controlId }
		};
		Schedule("OnMCMSettingChange", arguments);
		Schedule(
			"OnMCMSettingChange|" + std::string{ a_modName },
			std::move(arguments));
	}

	void ExternalEventDispatcher::DispatchEvents(
		std::vector<McmExternalEvent> a_events) noexcept
	{
		try
		{
			for (auto& event : a_events)
				Schedule(
					std::move(event.name),
					ToArguments(event.arguments));
		}
		catch (...)
		{}
	}

	void ExternalEventDispatcher::OverlayHidden() noexcept
	{
		if (!settingsChanged_.exchange(false))
			return;
		try
		{
			scheduler_.Schedule(SendPauseMenuClosed);
		}
		catch (...)
		{}
	}

	void ExternalEventDispatcher::Schedule(
		std::string a_event,
		std::vector<RE::BSFixedString> a_arguments) noexcept
	{
		try
		{
			scheduler_.Schedule(
				[event = std::move(a_event),
				 arguments = std::move(a_arguments)]() mutable {
					DispatchContext context{
						std::move(event),
						std::move(arguments)
					};
					Dispatch(context);
				});
		}
		catch (...)
		{}
	}
}
