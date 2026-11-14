#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/presentation/Units.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// The cell rules a layout and a table share.
namespace DearModdingUI::Cells
{
	[[nodiscard]] inline float Weight(const DMUI_LayoutCell& a_cell) noexcept
	{
		return a_cell.value > 0.0f ? a_cell.value : 1.0f;
	}

	[[nodiscard]] inline float Pixels(const DMUI_LayoutCell& a_cell) noexcept
	{
		return std::round(UnitsToPixels(a_cell.value));
	}

	// How far down a cell starts so it sits centered on its line.
	[[nodiscard]] inline float CenterOffset(float a_line, float a_cell) noexcept
	{
		return (std::max)(std::floor((a_line - a_cell) * 0.5f), 0.0f);
	}

	// Sizes are known only after drawing, so a cell uses last frame's.
	class Memory
	{
	public:
		Memory() noexcept = default;
		Memory(ImGuiStorage& a_storage, ImGuiID a_id) noexcept :
			m_storage(&a_storage), m_id(a_id)
		{}

		template <class Slot>
		[[nodiscard]] float Recall(Slot a_slot, uint32_t a_index) const noexcept
		{
			return m_storage->GetFloat(Key(static_cast<uint32_t>(a_slot), a_index));
		}

		template <class Slot>
		void Remember(Slot a_slot, uint32_t a_index, float a_value) const noexcept
		{
			m_storage->SetFloat(Key(static_cast<uint32_t>(a_slot), a_index), a_value);
		}

	private:
		[[nodiscard]] ImGuiID Key(uint32_t a_slot, uint32_t a_index) const noexcept
		{
			const std::array<uint32_t, 2> key{ a_slot, a_index };
			return ImHashData(key.data(), sizeof(key), m_id);
		}

		ImGuiStorage* m_storage{};
		ImGuiID m_id{};
	};
}
