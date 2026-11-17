#pragma once

#include <DearModdingUI/MCM/DiagnosticReporter.h>

#include <DearModdingUI/Client.h>

#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace DearModdingUI::MCM
{
	// Reports to the mod's client once it is attached, and queues until then.
	class ClientDiagnosticReporter final : public DiagnosticReporter
	{
	public:
		struct Hooks
		{
			// Sees every report, transient ones included.
			std::function<void(const Diagnostic&)> log;
			// Sees what went wrong handing a report to the host.
			std::function<void(std::string_view)> fail;
		};

		explicit ClientDiagnosticReporter(
			Hooks a_hooks = {},
			std::span<const Diagnostic> a_pending = {});

		void Report(Diagnostic a_diagnostic) noexcept override;
		void ReportTransient(Diagnostic a_diagnostic) noexcept override;
		void Attach(dmui::Client& a_client) noexcept;
		void ReportSummary(
			dmui::Severity a_severity,
			std::string_view a_scope,
			std::string_view a_summary,
			std::string_view a_detail = {}) noexcept;

	private:
		struct Pending
		{
			dmui::Severity severity{ dmui::Severity::kInfo };
			std::string scope;
			std::string summary;
			std::string detail;
		};

		void Submit(Pending a_diagnostic);
		void Send(dmui::Client& a_client, const Pending& a_diagnostic) noexcept;
		void Fail(std::string_view a_message) const noexcept;

		Hooks hooks_;
		std::mutex mutex_;
		dmui::Client* client_{};
		std::vector<Pending> pending_;
	};
}
