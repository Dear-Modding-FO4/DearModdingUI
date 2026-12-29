#pragma once

#include "PreviewOptions.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace DearModdingUIPreview
{
	// The clients a capture shows, and the input that reaches them.
	class Scenarios final
	{
	public:
		// Enough to reach the page's last control from its top.
		static constexpr uint32_t kDownPresses{ 48 };
		// RB, the Downs, and A, each a press frame and a release frame.
		static constexpr uint32_t kHotkeyInputFrames{ (kDownPresses + 2) * 2 };
		static constexpr uint32_t kFramesPerInput{ 10 };
		static constexpr uint32_t kActionFrame{ 5 };

		[[nodiscard]] bool Register(
			const PreviewOptions& a_options,
			std::wstring& a_error) noexcept;
		void PrepareInput(std::optional<uint32_t> a_frame) const;
		[[nodiscard]] bool ValidateCapture(std::wstring& a_error) const;

	private:
		void PlayInputs(uint32_t a_frame) const;
		// Bridged clients with long source labels, and 48 mods of 40 pages.
		static void RegisterNavigationStress();
		// Each MCM config under the preview's Data folder, as a bridged mod.
		static void RegisterMCM(const PreviewOptions& a_options);
		// Labeled Health entries in each state.
		static void RegisterSyntheticHealth();

		bool m_captureHotkey{};
		std::vector<std::string> m_pressedActions;
		std::vector<PreviewInput> m_inputs;
	};
}
