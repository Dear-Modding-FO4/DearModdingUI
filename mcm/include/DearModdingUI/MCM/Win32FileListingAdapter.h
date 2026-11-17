#pragma once

#include <DearModdingUI/MCM/FileChoices.h>

#include <filesystem>

namespace DearModdingUI::MCM
{
	class Win32FileListingAdapter final : public FileListingAdapter
	{
	public:
		// Relative paths resolve under a_base; none leaves them to the process.
		explicit Win32FileListingAdapter(std::filesystem::path a_base = {}) :
			base_(std::move(a_base))
		{}

		[[nodiscard]] FileListingResult List(
			std::string_view a_path,
			std::string_view a_mask) override;

	private:
		std::filesystem::path base_;
	};
}
