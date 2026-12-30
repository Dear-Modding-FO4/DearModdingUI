#include <DearModdingUI/presentation/ScreenEffects.h>

#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <limits>

namespace DearModdingUI::Theme
{
	namespace
	{
		using Triangle = std::array<ImDrawVert, 3>;

		// Shapes sample one texel of the atlas, so only glyphs span any.
		[[nodiscard]] bool IsLightGlyph(const Triangle& a_triangle) noexcept
		{
			const auto& [a, b, c] = a_triangle;
			if ((a.uv.x == b.uv.x && a.uv.x == c.uv.x) || (a.uv.y == b.uv.y && a.uv.y == c.uv.y))
				return false;
			const auto color = ImGui::ColorConvertU32ToFloat4(a.col);
			return (std::max)({ color.x, color.y, color.z }) > 0.35f;
		}

		void Shadow(ImDrawList& a_list, float a_offset, float a_opacity)
		{
			const auto atlas = ImGui::GetIO().Fonts->TexRef;
			ImVector<ImDrawIdx> indices;
			indices.reserve(a_list.IdxBuffer.Size * 2);
			for (auto& command : a_list.CmdBuffer)
			{
				const auto start = static_cast<unsigned int>(indices.Size);
				const auto glyphs = !command.UserCallback && command.TexRef == atlas;
				const auto* source = a_list.IdxBuffer.Data + command.IdxOffset;
				for (unsigned int at = 0; at < command.ElemCount;)
				{
					// A run's shadows come first, so none falls on its own letters.
					auto end = at;
					for (; glyphs && end + 3 <= command.ElemCount; end += 3)
					{
						const auto next =
							a_list.VtxBuffer.Size - static_cast<int>(command.VtxOffset);
						if (next + 3 > (std::numeric_limits<ImDrawIdx>::max)())
							break;
						Triangle triangle;
						for (int corner = 0; corner < 3; ++corner)
							triangle[corner] = a_list.VtxBuffer[
								static_cast<int>(command.VtxOffset) + source[end + corner]];
						if (!IsLightGlyph(triangle))
							break;
						for (int corner = 0; corner < 3; ++corner)
						{
							auto& vertex = triangle[corner];
							const auto opacity =
								ImGui::ColorConvertU32ToFloat4(vertex.col).w * a_opacity;
							vertex.pos.x += a_offset;
							vertex.pos.y += a_offset;
							vertex.col = ImGui::ColorConvertFloat4ToU32({ 0.0f, 0.0f, 0.0f, opacity });
							a_list.VtxBuffer.push_back(vertex);
							indices.push_back(static_cast<ImDrawIdx>(next + corner));
						}
					}
					end = (std::min)((std::max)(end, at + 3), command.ElemCount);
					for (; at < end; ++at)
						indices.push_back(source[at]);
				}
				command.IdxOffset = start;
				command.ElemCount = static_cast<unsigned int>(indices.Size) - start;
			}
			a_list.IdxBuffer.swap(indices);
			a_list._VtxWritePtr = a_list.VtxBuffer.Data + a_list.VtxBuffer.Size;
			a_list._IdxWritePtr = a_list.IdxBuffer.Data + a_list.IdxBuffer.Size;
			a_list._VtxCurrentIdx =
				static_cast<unsigned int>(a_list.VtxBuffer.Size) - a_list._CmdHeader.VtxOffset;
		}
	}

	void DrawTextShadows(ImGuiWindow& a_window) noexcept
	{
		const auto opacity = ActiveLook().screen.textShadow;
		if (opacity <= 0.0f)
			return;
		const auto offset = (std::max)(1.6f * Scale(), 1.0f);
		for (auto* window : ImGui::GetCurrentContext()->Windows)
			if (window->Active && ImGui::IsWindowChildOf(window, &a_window, true, false))
				Shadow(*window->DrawList, offset, opacity);
	}

	void DrawScreen(const ImGuiWindow& a_window) noexcept
	{
		const auto& look = ActiveLook().screen;
		const auto black = [](float a_opacity) {
			return ImGui::GetColorU32(ImVec4{ 0.0f, 0.0f, 0.0f, a_opacity });
		};
		auto* list = ImGui::GetForegroundDrawList();
		const ImRect rect = a_window.Rect();
		list->PushClipRect(rect.Min, rect.Max);
		if (look.vignette > 0.0f)
		{
			const auto dark = black(look.vignette);
			const auto clear = black(0.0f);
			const auto width = rect.GetWidth() * 0.16f;
			const auto height = rect.GetHeight() * 0.18f;
			list->AddRectFilledMultiColor(
				rect.Min, { rect.Min.x + width, rect.Max.y }, dark, clear, clear, dark);
			list->AddRectFilledMultiColor(
				{ rect.Max.x - width, rect.Min.y }, rect.Max, clear, dark, dark, clear);
			list->AddRectFilledMultiColor(
				rect.Min, { rect.Max.x, rect.Min.y + height }, dark, dark, clear, clear);
			list->AddRectFilledMultiColor(
				{ rect.Min.x, rect.Max.y - height }, rect.Max, clear, clear, dark, dark);
		}
		if (look.scanLines > 0.0f)
		{
			const auto pitch = (std::max)(ImTrunc(4.0f * Scale()), 3.0f);
			const auto line = ImTrunc(pitch * 0.5f);
			for (auto y = rect.Min.y; y < rect.Max.y; y += pitch)
				list->AddRectFilled(
					{ rect.Min.x, y }, { rect.Max.x, y + line }, black(look.scanLines));
		}
		list->PopClipRect();
	}
}
