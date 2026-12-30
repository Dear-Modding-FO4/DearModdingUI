#include <DearModdingUI/controls/Motion.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace DearModdingUI::Motion
{
	namespace
	{
		constexpr float kSettled{ 0.002f };
		constexpr float kFadeFrom{ 0.4f };
		// A farther jump is another list in the same window.
		constexpr float kGlideReach{ 6.0f };

		std::atomic<bool> s_reduced{};

		[[nodiscard]] ImGuiID Slot(ImGuiID a_id, uint32_t a_part) noexcept
		{
			return ImHashData(&a_part, sizeof(a_part), a_id);
		}

		// True on the first of a run of frames that draw this id.
		[[nodiscard]] bool Appears(ImGuiStorage& a_storage, ImGuiID a_id) noexcept
		{
			const auto key = Slot(a_id, 0);
			const auto frame = ImGui::GetFrameCount();
			const auto last = a_storage.GetInt(key, -2);
			a_storage.SetInt(key, frame);
			return last < frame - 1;
		}

		[[nodiscard]] float Step(float a_value, float a_target, float a_rate) noexcept
		{
			if (std::abs(a_target - a_value) < kSettled)
				return a_target;
			return a_value + (a_target - a_value) *
				(1.0f - std::exp(-ImGui::GetIO().DeltaTime * a_rate));
		}
	}

	void SetReduced(bool a_reduced) noexcept
	{
		s_reduced.store(a_reduced, std::memory_order_relaxed);
	}

	bool IsReduced() noexcept
	{
		return s_reduced.load(std::memory_order_relaxed);
	}

	float Ease(ImGuiID a_id, float a_target, float a_rate, float a_rest) noexcept
	{
		if (IsReduced())
			return a_target;
		auto& storage = *ImGui::GetStateStorage();
		const auto key = Slot(a_id, 1);
		const auto value = Step(
			Appears(storage, a_id) ? a_rest : storage.GetFloat(key, a_rest), a_target, a_rate);
		storage.SetFloat(key, value);
		return value;
	}

	float Ease(ImGuiID a_id, float a_target, float a_rate) noexcept
	{
		return Ease(a_id, a_target, a_rate, a_target);
	}

	float Ease(ImGuiID a_id, bool a_on, float a_rate) noexcept
	{
		return Ease(a_id, a_on ? 1.0f : 0.0f, a_rate);
	}

	float Hover(ImGuiID a_item, bool a_hovered) noexcept
	{
		return Ease(ImHashStr("Hover", 0, a_item), a_hovered, kHoverRate);
	}

	ImRect Glide(ImGuiID a_id, const ImRect& a_target) noexcept
	{
		if (IsReduced())
			return a_target;
		auto& storage = *ImGui::GetStateStorage();
		const auto* window = ImGui::GetCurrentWindowRead();
		const ImVec2 origin{ window->Pos.x - window->Scroll.x, window->Pos.y - window->Scroll.y };
		const std::array target{ a_target.Min.x - origin.x, a_target.Min.y - origin.y,
			a_target.Max.x - origin.x, a_target.Max.y - origin.y };
		const auto top = storage.GetFloat(Slot(a_id, 2), target[1]);
		const auto jump = Appears(storage, a_id) ||
			std::abs(target[1] - top) > a_target.GetHeight() * kGlideReach;
		std::array<float, 4> value{};
		for (uint32_t side = 0; side < value.size(); ++side)
		{
			const auto key = Slot(a_id, side + 1);
			value[side] = jump ? target[side] :
				Step(storage.GetFloat(key, target[side]), target[side], kGlideRate);
			storage.SetFloat(key, value[side]);
		}
		return { value[0] + origin.x, value[1] + origin.y, value[2] + origin.x, value[3] + origin.y };
	}

	float EaseOut(float a_progress) noexcept
	{
		const auto left = 1.0f - std::clamp(a_progress, 0.0f, 1.0f);
		return 1.0f - left * left * left;
	}

	void PushFade(ImGuiID a_id, float a_seconds) noexcept
	{
		auto shown = 1.0f;
		if (!IsReduced())
		{
			auto& storage = *ImGui::GetStateStorage();
			const auto key = Slot(a_id, 1);
			const auto now = static_cast<float>(ImGui::GetTime());
			if (Appears(storage, a_id))
				storage.SetFloat(key, now);
			shown = EaseOut((now - storage.GetFloat(key, now)) / a_seconds);
		}
		ImGui::PushStyleVar(
			ImGuiStyleVar_Alpha,
			ImGui::GetStyle().Alpha * (kFadeFrom + (1.0f - kFadeFrom) * shown));
	}

	void PopFade() noexcept
	{
		ImGui::PopStyleVar();
	}
}
