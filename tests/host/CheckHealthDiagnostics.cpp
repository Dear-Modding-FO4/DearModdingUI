#include "../Harness.h"

#include <DearModdingUI/host/Diagnostics.h>

#include <Support/SizedStruct.h>

#include <cstddef>
#include <string>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;

	namespace
	{
		DMUI_DiagnosticDescriptor Diagnostic(
			DMUI_Severity a_severity,
			const char* a_scope,
			const char* a_summary,
			const char* a_detail = nullptr)
		{
			auto descriptor = Support::MakeSized<DMUI_DiagnosticDescriptor>();
			descriptor.severity = a_severity;
			descriptor.scope = a_scope;
			descriptor.summary = a_summary;
			descriptor.detail = a_detail;
			return descriptor;
		}
	}

	void run_health_diagnostics_checks(Runner& runner)
	{
		runner.test("client diagnostic retention stays bounded", [] {
			DiagnosticStore store;
			std::vector<std::string> summaries;
			summaries.reserve(kDiagnosticRecordLimitPerClient + 2);
			for (size_t index = 0;
				index < kDiagnosticRecordLimitPerClient + 2;
				++index)
			{
				summaries.push_back(
					"Diagnostic " + std::to_string(index));
				const auto diagnostic = Diagnostic(
					DMUI_SEVERITY_WARNING, "General", summaries.back().c_str());
				require(
					store.Report(9, diagnostic) == DMUI_RESULT_OK,
					"a bounded diagnostic report was rejected");
			}
			const auto repeated = Diagnostic(
					DMUI_SEVERITY_WARNING, "General", summaries.front().c_str());
			require(
				store.Report(9, repeated) == DMUI_RESULT_OK,
				"an existing diagnostic stopped incrementing at the cap");
			const auto repeatedDropped = Diagnostic(
					DMUI_SEVERITY_WARNING, "General", summaries[kDiagnosticRecordLimitPerClient].c_str());
			require(
				store.Report(9, repeatedDropped) == DMUI_RESULT_OK &&
					store.Report(9, repeatedDropped) == DMUI_RESULT_OK,
				"a dropped diagnostic report was rejected");

			const auto snapshots = store.Snapshots();
			require(
				snapshots.size() == 1 &&
					snapshots.front().records.size() ==
						kDiagnosticRecordLimitPerClient &&
					snapshots.front().droppedReportCount == 4 &&
					snapshots.front().records.front().occurrenceCount == 2,
				"bounded diagnostic retention lost counts or admitted overflow");
		});
	}
}
