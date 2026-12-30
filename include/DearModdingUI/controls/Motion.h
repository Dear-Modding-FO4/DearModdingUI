#pragma once

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace DearModdingUI::Motion
{
	// How fast a value closes in on its target, per second.
	inline constexpr float kHoverRate{ 18.0f };
	inline constexpr float kSelectRate{ 14.0f };
	inline constexpr float kGlideRate{ 26.0f };
	inline constexpr float kSliderRate{ 22.0f };
	inline constexpr float kDragRate{ 50.0f };
	inline constexpr float kCheckRate{ 50.0f };
	inline constexpr float kPopupSeconds{ 0.14f };
	inline constexpr float kPageSeconds{ 0.18f };

	// Reduced motion shows every value at its target.
	void SetReduced(bool a_reduced) noexcept;
	[[nodiscard]] bool IsReduced() noexcept;

	// The eased value kept under an id; one not drawn last frame starts at rest.
	[[nodiscard]] float Ease(ImGuiID a_id, float a_target, float a_rate, float a_rest) noexcept;
	[[nodiscard]] float Ease(ImGuiID a_id, float a_target, float a_rate) noexcept;
	[[nodiscard]] float Ease(ImGuiID a_id, bool a_on, float a_rate) noexcept;
	// How far an item is lit by the pointer, from 0 to 1; ask once a frame.
	[[nodiscard]] float Hover(ImGuiID a_item, bool a_hovered) noexcept;

	// A shape that slides to its target and holds still while the window scrolls.
	[[nodiscard]] ImRect Glide(ImGuiID a_id, const ImRect& a_target) noexcept;

	[[nodiscard]] float EaseOut(float a_progress) noexcept;

	// Fades in what is drawn until PopFade, from the first frame the id is seen.
	void PushFade(ImGuiID a_id, float a_seconds) noexcept;
	void PopFade() noexcept;

	class FadeScope
	{
	public:
		FadeScope(ImGuiID a_id, float a_seconds) noexcept { PushFade(a_id, a_seconds); }
		~FadeScope() noexcept { PopFade(); }

		FadeScope(const FadeScope&) = delete;
		FadeScope& operator=(const FadeScope&) = delete;
	};
}
