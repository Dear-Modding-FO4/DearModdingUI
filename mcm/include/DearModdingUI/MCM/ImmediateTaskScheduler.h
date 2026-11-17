#pragma once

#include <DearModdingUI/MCM/TaskScheduler.h>

#include <utility>

namespace DearModdingUI::MCM
{
	// Runs work where it is scheduled, for callers that need determinism.
	class ImmediateTaskScheduler final : public TaskScheduler
	{
	public:
		void Schedule(std::function<void()> a_work) override { a_work(); }
		void ScheduleUi(std::function<void()> a_work) override { a_work(); }
		void ScheduleBackground(std::function<void()> a_work) override { a_work(); }
	};
}
