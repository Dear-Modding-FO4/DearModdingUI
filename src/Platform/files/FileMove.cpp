#include <Platform/files/FileMove.h>

#include <Windows.h>

namespace DearModdingUI::Files
{
	bool Move(const std::filesystem::path& source, const std::filesystem::path& destination,
		uint32_t flags, uint32_t& nativeError) noexcept
	{
		const auto moved = MoveFileExW(source.c_str(), destination.c_str(), flags) != 0;
		nativeError = moved ? ERROR_SUCCESS : GetLastError();
		return moved;
	}

	bool MoveWithWriteThrough(const std::filesystem::path& source,
		const std::filesystem::path& destination, bool replace) noexcept
	{
		uint32_t error{};
		return Move(source, destination,
			MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0), error);
	}
}
