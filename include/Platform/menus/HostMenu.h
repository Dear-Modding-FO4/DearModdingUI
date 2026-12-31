#pragma once

#include <cstdint>
#include <utility>

namespace DearModdingUI::HostMenu
{
	enum class Event : uint32_t
	{
		kOpen,
		kClose,
		kBackendFailure,
		kGameTransition
	};

	enum class Action : uint32_t
	{
		kNone,
		kShow,
		kHide,
		kUpdatePause
	};

	struct State
	{
		bool open{ false };
		bool pausesGame{ true };
	};

	[[nodiscard]] constexpr Action Transition(
		State& a_state,
		Event a_event,
		bool a_pausesGame) noexcept
	{
		const auto previous = std::exchange(a_state, { a_event == Event::kOpen, a_pausesGame });
		if (previous.open != a_state.open)
			return a_state.open ? Action::kShow : Action::kHide;
		return a_state.open && previous.pausesGame != a_pausesGame ?
			Action::kUpdatePause : Action::kNone;
	}

	[[nodiscard]] bool Register() noexcept;
	void Handle(Event a_event, bool a_pausesGame = true) noexcept;
}
