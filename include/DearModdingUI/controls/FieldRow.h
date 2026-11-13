#pragma once

#include <DearModdingUI/API.h>

#include <cstdint>
#include <string_view>

// One settings row: label on the left, the caller's controls on the right.
// Every row stands alone, so rows line up wherever they are drawn.
namespace DearModdingUI::FieldRow
{
	enum class Layout : uint32_t
	{
		kLabelValue,
		kFullSpan
	};

	struct Spec
	{
		const char* id{};
		// Empty with kFullSpan gives the caller the whole row.
		const char* label{};
		const char* help{};
		Layout layout{ Layout::kLabelValue };
		// Shows Reset.
		bool changed{};
		bool restartRequired{};
	};

	// False when nothing was opened: the row is clipped, or one is already open.
	[[nodiscard]] bool Begin(const Spec& a_row) noexcept;
	[[nodiscard]] bool IsOpen() noexcept;
	// The message drawn with the open row; an empty one clears it.
	void SetFeedback(DMUI_Severity a_severity, std::string_view a_message) noexcept;
	// True on the frame Reset is pressed.
	bool End() noexcept;
}
