#include <DearModdingUI/MCM/ClientDiagnosticReporter.h>

#include <exception>
#include <utility>

namespace DearModdingUI::MCM
{
	namespace
	{
		[[nodiscard]] dmui::Severity ToSeverity(
			DiagnosticSeverity a_severity) noexcept
		{
			return a_severity == DiagnosticSeverity::kWarning ?
				dmui::Severity::kWarning :
				dmui::Severity::kError;
		}
	}

	ClientDiagnosticReporter::ClientDiagnosticReporter(
		Hooks a_hooks,
		std::span<const Diagnostic> a_pending) :
		hooks_(std::move(a_hooks))
	{
		pending_.reserve(a_pending.size());
		for (const auto& diagnostic : a_pending)
		{
			pending_.push_back({
				ToSeverity(diagnostic.severity),
				diagnostic.source,
				diagnostic.message,
				diagnostic.location
			});
		}
	}

	void ClientDiagnosticReporter::Report(Diagnostic a_diagnostic) noexcept
	{
		if (hooks_.log)
			hooks_.log(a_diagnostic);
		try
		{
			Submit({
				ToSeverity(a_diagnostic.severity),
				a_diagnostic.source,
				a_diagnostic.message,
				a_diagnostic.location
			});
		}
		catch (const std::exception& a_error)
		{
			Fail(std::string{ "host report failed: " } + a_error.what());
		}
		catch (...)
		{
			Fail("host report failed");
		}
	}

	void ClientDiagnosticReporter::ReportTransient(
		Diagnostic a_diagnostic) noexcept
	{
		if (hooks_.log)
			hooks_.log(a_diagnostic);
	}

	void ClientDiagnosticReporter::Attach(dmui::Client& a_client) noexcept
	{
		const std::scoped_lock lock{ mutex_ };
		client_ = &a_client;
		for (const auto& diagnostic : pending_)
			Send(a_client, diagnostic);
		pending_.clear();
	}

	void ClientDiagnosticReporter::ReportSummary(
		dmui::Severity a_severity,
		std::string_view a_scope,
		std::string_view a_summary,
		std::string_view a_detail) noexcept
	{
		try
		{
			Submit({
				a_severity,
				std::string{ a_scope },
				std::string{ a_summary },
				std::string{ a_detail }
			});
		}
		catch (const std::exception& a_error)
		{
			Fail(std::string{ "host report failed: " } + a_error.what());
		}
		catch (...)
		{
			Fail("host report failed");
		}
	}

	void ClientDiagnosticReporter::Submit(Pending a_diagnostic)
	{
		const std::scoped_lock lock{ mutex_ };
		if (client_)
			Send(*client_, a_diagnostic);
		else
			pending_.push_back(std::move(a_diagnostic));
	}

	void ClientDiagnosticReporter::Send(
		dmui::Client& a_client,
		const Pending& a_diagnostic) noexcept
	{
		const auto result = a_client.ReportDiagnostic({
			.summary = a_diagnostic.summary,
			.detail = a_diagnostic.detail,
			.scope = a_diagnostic.scope,
			.severity = a_diagnostic.severity
		});
		if (!result)
			Fail(std::string{ "host rejected diagnostic (" } + result.Name() + ")");
	}

	void ClientDiagnosticReporter::Fail(std::string_view a_message) const noexcept
	{
		try
		{
			if (hooks_.fail)
				hooks_.fail(a_message);
		}
		catch (...)
		{}
	}
}
