#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace DearModdingUIPreview
{
	struct PreviewOptions;

	// Enough to reach the page's last control from its top.
	inline constexpr uint32_t kDownPresses{ 48 };
	// RB, the Downs, and A, each a press frame and a release frame.
	inline constexpr uint32_t kHotkeyInputFrames{ (kDownPresses + 2) * 2 };

	class FixtureRunner final
	{
	public:
		[[nodiscard]] bool Register(
			const PreviewOptions& a_options,
			std::wstring& a_error) noexcept;
		void PrepareInput(std::optional<uint32_t> a_frame) const;
		[[nodiscard]] bool ValidateCapture(std::wstring& a_error) const;

	private:
		bool m_captureHotkey{};
	};
}
