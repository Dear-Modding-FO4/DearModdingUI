#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/DiagnosticReporter.h>
#include <DearModdingUI/MCM/ScaleformInvoker.h>
#include <DearModdingUI/MCM/TaskScheduler.h>

#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace DearModdingUI::MCM
{
	class ValueSource;

	using BoundActionArgument = ScaleformArgument;

	enum class ActionExecutionStatus : uint8_t
	{
		kSucceeded,
		kFailed,
		kUnsupported
	};

	struct ActionExecutionResult
	{
		ActionExecutionStatus status{ ActionExecutionStatus::kFailed };
		std::optional<std::string> message;
	};

	struct ActionInvocation
	{
		Action action;
		std::optional<Scalar> value;
	};

	using ActionCompletion = std::function<void(ActionExecutionResult)>;

	class ActionExecutor
	{
	public:
		ActionExecutor() = default;
		virtual ~ActionExecutor() = default;

		ActionExecutor(const ActionExecutor&) = delete;
		ActionExecutor(ActionExecutor&&) = delete;
		ActionExecutor& operator=(const ActionExecutor&) = delete;
		ActionExecutor& operator=(ActionExecutor&&) = delete;

		[[nodiscard]] virtual std::optional<std::string> UnsupportedReason(
			const Action& a_action) const noexcept = 0;
		virtual void Execute(
			ActionInvocation a_invocation,
			ActionCompletion a_completion) = 0;
	};

	[[nodiscard]] std::expected<
		std::vector<BoundActionArgument>,
		std::string> BindActionArguments(
		const std::vector<ActionArgument>& a_arguments,
		const std::optional<Scalar>& a_value) noexcept;

	[[nodiscard]] ActionExecutionResult InvokeExternalFunction(
		ScaleformInvoker& a_invoker,
		const CallExternalFunctionAction& a_action,
		const std::optional<Scalar>& a_value) noexcept;

	void ScheduleActionExecution(
		TaskScheduler& a_scheduler,
		DiagnosticReporter& a_diagnostics,
		std::function<void(const ActionCompletion&)> a_work,
		ActionCompletion a_completion) noexcept;
	void ScheduleUiActionExecution(
		TaskScheduler& a_scheduler,
		DiagnosticReporter& a_diagnostics,
		std::function<void(const ActionCompletion&)> a_work,
		ActionCompletion a_completion) noexcept;

	void ResolveActionAvailability(
		MappedPage& a_page,
		const ActionExecutor& a_executor) noexcept;

	// Applies completions queued by finished actions; call once per frame.
	void PumpActions(const MappedPage& a_page) noexcept;

	// Rows capture the executor, source, and catalog; they outlive the page.
	void BindActions(
		MappedPage& a_page,
		ActionExecutor& a_executor,
		ValueSource& a_values,
		DiagnosticReporter& a_diagnostics,
		const Support::TextCatalog& a_catalog = Support::EnglishCatalog());
}
