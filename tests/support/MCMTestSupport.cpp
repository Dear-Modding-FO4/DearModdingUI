#include "MCMTestSupport.h"

#include <algorithm>
#include <chrono>
#include <system_error>

namespace vmm_tests::support::mcm
{
	using namespace DearModdingUI::MCM;

[[nodiscard]] std::filesystem::path TemporaryConfigPath(
	std::string_view a_name)
{
	const auto nonce = std::chrono::steady_clock::now()
		.time_since_epoch()
		.count();
	return std::filesystem::temp_directory_path() /
		("dmui-mcm-" + std::string{ a_name } + "-" +
			std::to_string(nonce) + ".json");
}

TemporaryFileCleanup::~TemporaryFileCleanup()
{
	std::error_code error;
	std::filesystem::remove(path, error);
}

[[nodiscard]] RowView ViewOf(const MappedRow& a_row)
{
	return ResolveRow(a_row, DearModdingUI::Support::EnglishCatalog());
}

[[nodiscard]] const PageNote* FindNote(
	const std::vector<PageNote>& a_notes,
	std::string_view a_id)
{
	const auto found = std::ranges::find(a_notes, a_id, &PageNote::id);
	return found == a_notes.end() ? nullptr : &*found;
}

[[nodiscard]] MappedRow& FirstControl(MappedPage& a_page)
{
	const auto found = std::ranges::find_if(
		a_page.rows,
		&MappedRow::IsControl);
	require(found != a_page.rows.end(), "the page had no control row");
	return *found;
}

[[nodiscard]] const MappedRow& FirstControl(const MappedPage& a_page)
{
	const auto found = std::ranges::find_if(
		a_page.rows,
		&MappedRow::IsControl);
	require(found != a_page.rows.end(), "the page had no control row");
	return *found;
}

[[nodiscard]] size_t ControlRowCount(const MappedPage& a_page)
{
	return static_cast<size_t>(std::ranges::count_if(
		a_page.rows,
		&MappedRow::IsControl));
}

[[nodiscard]] const std::string& DisplayedText(const MappedRow& a_row)
{
	const auto* readOnly = std::get_if<ReadOnlyControl>(&a_row.control);
	require(readOnly != nullptr,
		"mapped row is not read-only: " + a_row.id);
	return readOnly->text.text;
}

[[nodiscard]] const MappedRow& RowNamed(
	const MappedPage& a_page,
	std::string_view a_id)
{
	const auto row = std::ranges::find(
		a_page.rows,
		a_id,
		&MappedRow::id);
	require(row != a_page.rows.end(),
		"mapped row was not found: " + std::string{ a_id });
	return *row;
}

[[nodiscard]] const Control& ControlNamed(
	const Page& a_page,
	std::string_view a_id)
{
	const auto control = std::ranges::find(
		a_page.controls,
		a_id,
		&Control::id);
	require(control != a_page.controls.end(),
		"declared control was not found: " + std::string{ a_id });
	return *control;
}

[[nodiscard]] size_t EmittedRowCount(const MappedPage& a_page)
{
	return static_cast<size_t>(std::ranges::count_if(
		a_page.rows,
		[](const MappedRow& a_row) {
			return a_row.IsControl() && a_row.emitted;
		}));
}

[[nodiscard]] bool HasDiagnostic(
	const LoadResult& a_result,
	std::string_view a_message,
	std::string_view a_location)
{
	return std::ranges::any_of(
		a_result.diagnostics,
		[&](const Diagnostic& a_diagnostic) {
			return a_diagnostic.message.find(a_message) !=
					std::string::npos &&
				(a_location.empty() ||
					a_diagnostic.location.find(a_location) !=
						std::string::npos);
		});
}

[[nodiscard]] size_t ErrorCount(const LoadResult& a_result)
{
	return static_cast<size_t>(std::ranges::count(
		a_result.diagnostics,
		DiagnosticSeverity::kError,
		&Diagnostic::severity));
}

[[nodiscard]] size_t DiagnosticCount(
	const LoadResult& a_result,
	std::string_view a_message)
{
	return static_cast<size_t>(std::ranges::count_if(
		a_result.diagnostics,
		[&](const Diagnostic& a_diagnostic) {
			return a_diagnostic.message.find(a_message) !=
				std::string::npos;
		}));
}

[[nodiscard]] std::string ErrorMessages(const LoadResult& a_result)
{
	std::string result;
	for (const auto& diagnostic : a_result.diagnostics)
	{
		if (diagnostic.severity != DiagnosticSeverity::kError)
			continue;
		if (!result.empty())
			result += "; ";
		result += diagnostic.location + ": " + diagnostic.message;
	}
	return result;
}
}
