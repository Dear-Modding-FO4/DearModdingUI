#pragma once

#include "../Harness.h"

#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/TextMarkup.h>
#include <DearModdingUI/MCM/ValueSource.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace vmm_tests::support::mcm
{
	using namespace DearModdingUI::MCM;

	[[nodiscard]] std::filesystem::path TemporaryConfigPath(
		std::string_view a_name);

	struct TemporaryFileCleanup
	{
		std::filesystem::path path;

		~TemporaryFileCleanup();
	};

	[[nodiscard]] const PageNote* FindNote(
		const std::vector<PageNote>& a_notes,
		std::string_view a_id);
	// Sections and dividers come first on a page, so tests skip them.
	[[nodiscard]] MappedRow& FirstControl(MappedPage& a_page);
	[[nodiscard]] const MappedRow& FirstControl(const MappedPage& a_page);
	[[nodiscard]] size_t ControlRowCount(const MappedPage& a_page);
	// The text a read-only row draws.
	[[nodiscard]] const std::string& DisplayedText(const MappedRow& a_row);
	[[nodiscard]] const MappedRow& RowNamed(
		const MappedPage& a_page,
		std::string_view a_id);
	[[nodiscard]] const Control& ControlNamed(
		const Page& a_page,
		std::string_view a_id);
	[[nodiscard]] size_t EmittedRowCount(const MappedPage& a_page);
	[[nodiscard]] bool HasDiagnostic(
		const LoadResult& a_result,
		std::string_view a_message,
		std::string_view a_location = {});
	[[nodiscard]] size_t ErrorCount(const LoadResult& a_result);
	[[nodiscard]] size_t DiagnosticCount(
		const LoadResult& a_result,
		std::string_view a_message);
	[[nodiscard]] std::string ErrorMessages(const LoadResult& a_result);
}
