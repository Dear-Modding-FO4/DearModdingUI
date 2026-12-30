#pragma once

#include <DearModdingUI/API.h>

#include <cstdint>
#include <string>
#include <string_view>

// Every row stands alone, so rows line up wherever they are drawn.
namespace DearModdingUI::FieldRow
{
	enum class Layout : uint32_t
	{
		kLabelValue,
		kFullSpan,
		// For a cell: the label above the control, the help in a tooltip.
		kCompact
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
		// Never changes, so a compact row keeps no room for Reset.
		bool noReset{};
		// Outlines the row, for one a reveal points at.
		bool highlight{};
		// Scrolls the row into view.
		bool reveal{};
	};

	// False when no row opened: the window is not drawing, or one is open.
	[[nodiscard]] bool Begin(const Spec& a_row) noexcept;
	[[nodiscard]] bool IsOpen() noexcept;
	// Whether the open row shows its value as plain text, as the game's rows do.
	[[nodiscard]] bool PlainValue() noexcept;
	// Whether the open row is the solid bar under the pointer or the focus.
	[[nodiscard]] bool IsChosen() noexcept;
	// The help of the row chosen since the last call; a menu row does not hold it.
	[[nodiscard]] std::string TakeChosenHelp() noexcept;
	// The message drawn with the open row; an empty one clears it.
	void SetFeedback(DMUI_Severity a_severity, std::string_view a_message) noexcept;
	// True on the frame Reset is pressed.
	bool End() noexcept;
	// Sets the open row aside, so a popup begun inside it can hold rows.
	[[nodiscard]] bool Suspend() noexcept;
	void Resume() noexcept;
}
