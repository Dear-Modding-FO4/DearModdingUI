#include <Platform/files/FileMove.h>

#include <Windows.h>

namespace DearModdingUI::Files
{
	bool MoveWithWriteThrough(const std::filesystem::path& source,
		const std::filesystem::path& destination, bool replace) noexcept
	{
		const auto flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
		return MoveFileExW(source.c_str(), destination.c_str(), flags) != 0;
	}
}
