#include <DearModdingUI/presentation/PresentationServices.h>

#include "PresentationServiceOwners.h"

#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Support/Utf8.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <vector>

// The shapes of one draw() call: a buffer of commands lying end to end.
namespace DearModdingUI::PresentationServices
{
	namespace
	{
		constexpr uint32_t kMaxSegments{ 512 };

		// A path's points are handed to Dear ImGui as they lie in the buffer.
		static_assert(sizeof(ImVec2) == sizeof(DMUI_Vec2) && alignof(ImVec2) <= 8);

		// Walks the buffer twice: without a list it only checks.
		struct Pass
		{
			DMUI_ClientHandle client{};
			std::string_view clientId;
			ImDrawList* list{};
			// What a WINDOW draw may never clip wider than.
			std::optional<ImRect> window;
			// The check finds each image; the draw takes them in the same order.
			std::vector<ID3D11ShaderResourceView*> images;
			size_t nextImage{};
			uint32_t clips{};
		};

		[[nodiscard]] ImVec2 Native(DMUI_Vec2 a_point) noexcept
		{
			return { a_point.x, a_point.y };
		}

		[[nodiscard]] bool Finite(DMUI_Vec2 a_point) noexcept
		{
			return std::isfinite(a_point.x) && std::isfinite(a_point.y);
		}

		[[nodiscard]] bool Extent(float a_value) noexcept
		{
			return std::isfinite(a_value) && a_value >= 0.0f;
		}

		[[nodiscard]] bool Box(DMUI_Vec2 a_min, DMUI_Vec2 a_max) noexcept
		{
			return Finite(a_min) && Finite(a_max) && a_max.x >= a_min.x && a_max.y >= a_min.y;
		}

		// Fades with the style, like every other color a client passes.
		[[nodiscard]] ImU32 Color(uint32_t a_color) noexcept
		{
			return ImGui::GetColorU32(Theme::UnpackRGBA(a_color));
		}

		[[nodiscard]] int Segments(uint32_t a_segments) noexcept
		{
			return static_cast<int>((std::min)(a_segments, kMaxSegments));
		}

		template <class T>
		[[nodiscard]] std::optional<T> Read(std::span<const std::byte> a_command) noexcept
		{
			if (a_command.size() < sizeof(T))
				return std::nullopt;
			T shape;
			std::memcpy(&shape, a_command.data(), sizeof(T));
			return shape;
		}

		[[nodiscard]] DMUI_Result Path(
			std::span<const std::byte> a_command,
			bool a_filled,
			Pass& a_pass) noexcept
		{
			const auto path = Read<DMUI_DrawPath>(a_command);
			// Past the limit one shape outgrows the 16-bit vertex indices.
			if (!path || !Extent(path->thickness) || path->pointCount < (a_filled ? 3u : 2u) ||
				path->pointCount > DMUI_DRAW_MAX_POINTS ||
				(a_command.size() - sizeof(DMUI_DrawPath)) / sizeof(DMUI_Vec2) < path->pointCount)
				return DMUI_RESULT_INVALID_ARGUMENT;
			const std::span points{
				reinterpret_cast<const DMUI_Vec2*>(a_command.data() + sizeof(DMUI_DrawPath)),
				path->pointCount
			};
			if (!std::ranges::all_of(points, Finite))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!a_pass.list)
				return DMUI_RESULT_OK;
			const auto* native = reinterpret_cast<const ImVec2*>(points.data());
			const auto count = static_cast<int>(points.size());
			if (a_filled)
				a_pass.list->AddConcavePolyFilled(native, count, Color(path->color));
			else
				a_pass.list->AddPolyline(
					native,
					count,
					Color(path->color),
					path->closed != 0 ? ImDrawFlags_Closed : ImDrawFlags_None,
					path->thickness);
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result Text(std::span<const std::byte> a_command, Pass& a_pass) noexcept
		{
			const auto text = Read<DMUI_DrawText>(a_command);
			if (!text || !Finite(text->position) || !Extent(text->fontSize) ||
				text->textLength > a_command.size() - sizeof(DMUI_DrawText))
				return DMUI_RESULT_INVALID_ARGUMENT;
			const auto* begin = reinterpret_cast<const char*>(a_command.data()) + sizeof(DMUI_DrawText);
			if (!Support::IsValidUtf8(begin, text->textLength))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!a_pass.list || text->textLength == 0)
				return DMUI_RESULT_OK;
			std::string_view shown{ begin, text->textLength };
			if (const auto* translated = Localization::FindTranslation(a_pass.clientId, shown))
				shown = *translated;
			a_pass.list->AddText(
				ImGui::GetFont(),
				text->fontSize > 0.0f ? text->fontSize : ImGui::GetFontSize(),
				Native(text->position),
				Color(text->color),
				shown.data(),
				shown.data() + shown.size());
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result Image(std::span<const std::byte> a_command, Pass& a_pass)
		{
			const auto image = Read<DMUI_DrawImage>(a_command);
			if (!image || image->image == DMUI_INVALID_IMAGE_HANDLE ||
				!Box(image->min, image->max) || !Finite(image->uv0) || !Finite(image->uv1))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if (!a_pass.list)
			{
				ImageResources::AcquiredImage acquired;
				const auto result = ImageResources::Acquire(a_pass.client, image->image, acquired);
				if (result == DMUI_RESULT_OK)
					a_pass.images.push_back(acquired.view);
				return result;
			}
			// Null while the image is still loading.
			auto* const view = a_pass.images[a_pass.nextImage++];
			if (!view)
				return DMUI_RESULT_OK;
			const auto whole = image->uv1.x == 0.0f && image->uv1.y == 0.0f;
			a_pass.list->AddImage(
				ImTextureRef{ static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(view)) },
				Native(image->min),
				Native(image->max),
				Native(image->uv0),
				whole ? ImVec2{ 1.0f, 1.0f } : Native(image->uv1),
				image->tint != 0 ? Color(image->tint) : Color(0xFFFFFFFFu));
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result PushClip(std::span<const std::byte> a_command, Pass& a_pass) noexcept
		{
			const auto clip = Read<DMUI_DrawPushClip>(a_command);
			if (!clip || !Box(clip->min, clip->max))
				return DMUI_RESULT_INVALID_ARGUMENT;
			++a_pass.clips;
			if (!a_pass.list)
				return DMUI_RESULT_OK;
			auto min = Native(clip->min);
			auto max = Native(clip->max);
			const auto inside = clip->intersectWithCurrent != 0;
			if (!inside && a_pass.window)
			{
				min = ImMax(min, a_pass.window->Min);
				max = ImMin(max, a_pass.window->Max);
			}
			a_pass.list->PushClipRect(min, max, inside);
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] DMUI_Result One(
			DMUI_DrawCommandKind a_kind,
			std::span<const std::byte> a_command,
			Pass& a_pass)
		{
			auto* const list = a_pass.list;
			switch (a_kind)
			{
			case DMUI_DRAW_LINE:
			{
				const auto line = Read<DMUI_DrawLine>(a_command);
				if (!line || !Finite(line->p1) || !Finite(line->p2) || !Extent(line->thickness))
					return DMUI_RESULT_INVALID_ARGUMENT;
				if (list)
					list->AddLine(Native(line->p1), Native(line->p2), Color(line->color), line->thickness);
				return DMUI_RESULT_OK;
			}
			case DMUI_DRAW_RECT:
			case DMUI_DRAW_RECT_FILLED:
			{
				const auto rect = Read<DMUI_DrawRect>(a_command);
				if (!rect || !Box(rect->min, rect->max) || !Extent(rect->rounding) ||
					!Extent(rect->thickness))
					return DMUI_RESULT_INVALID_ARGUMENT;
				if (!list)
					return DMUI_RESULT_OK;
				const auto min = Native(rect->min);
				const auto max = Native(rect->max);
				if (a_kind == DMUI_DRAW_RECT_FILLED)
					list->AddRectFilled(min, max, Color(rect->color), rect->rounding);
				else
					list->AddRect(min, max, Color(rect->color), rect->rounding, 0, rect->thickness);
				return DMUI_RESULT_OK;
			}
			case DMUI_DRAW_CIRCLE:
			case DMUI_DRAW_CIRCLE_FILLED:
			{
				const auto circle = Read<DMUI_DrawCircle>(a_command);
				if (!circle || !Finite(circle->center) || !Extent(circle->radius) ||
					!Extent(circle->thickness))
					return DMUI_RESULT_INVALID_ARGUMENT;
				if (!list)
					return DMUI_RESULT_OK;
				const auto center = Native(circle->center);
				const auto segments = Segments(circle->segments);
				if (a_kind == DMUI_DRAW_CIRCLE_FILLED)
					list->AddCircleFilled(center, circle->radius, Color(circle->color), segments);
				else
					list->AddCircle(
						center, circle->radius, Color(circle->color), segments, circle->thickness);
				return DMUI_RESULT_OK;
			}
			case DMUI_DRAW_TRIANGLE:
			case DMUI_DRAW_TRIANGLE_FILLED:
			{
				const auto triangle = Read<DMUI_DrawTriangle>(a_command);
				if (!triangle || !Finite(triangle->p1) || !Finite(triangle->p2) ||
					!Finite(triangle->p3) || !Extent(triangle->thickness))
					return DMUI_RESULT_INVALID_ARGUMENT;
				if (!list)
					return DMUI_RESULT_OK;
				const auto p1 = Native(triangle->p1);
				const auto p2 = Native(triangle->p2);
				const auto p3 = Native(triangle->p3);
				if (a_kind == DMUI_DRAW_TRIANGLE_FILLED)
					list->AddTriangleFilled(p1, p2, p3, Color(triangle->color));
				else
					list->AddTriangle(p1, p2, p3, Color(triangle->color), triangle->thickness);
				return DMUI_RESULT_OK;
			}
			case DMUI_DRAW_BEZIER:
			{
				const auto curve = Read<DMUI_DrawBezier>(a_command);
				if (!curve || !Finite(curve->p1) || !Finite(curve->p2) || !Finite(curve->p3) ||
					!Finite(curve->p4) || !Extent(curve->thickness))
					return DMUI_RESULT_INVALID_ARGUMENT;
				if (list)
					list->AddBezierCubic(
						Native(curve->p1),
						Native(curve->p2),
						Native(curve->p3),
						Native(curve->p4),
						Color(curve->color),
						curve->thickness,
						Segments(curve->segments));
				return DMUI_RESULT_OK;
			}
			case DMUI_DRAW_POLYLINE:
				return Path(a_command, false, a_pass);
			case DMUI_DRAW_POLYGON_FILLED:
				return Path(a_command, true, a_pass);
			case DMUI_DRAW_TEXT:
				return Text(a_command, a_pass);
			case DMUI_DRAW_IMAGE:
				return Image(a_command, a_pass);
			case DMUI_DRAW_PUSH_CLIP:
				return PushClip(a_command, a_pass);
			case DMUI_DRAW_POP_CLIP:
				if (a_pass.clips == 0)
					return DMUI_RESULT_UNBALANCED_SCOPE;
				--a_pass.clips;
				if (list)
					list->PopClipRect();
				return DMUI_RESULT_OK;
			default:
				// A kind from a newer minor; zero is none at all.
				return a_kind != 0 ? DMUI_RESULT_UNSUPPORTED_ABI : DMUI_RESULT_INVALID_ARGUMENT;
			}
		}

		[[nodiscard]] DMUI_Result Run(std::span<const std::byte> a_commands, Pass& a_pass)
		{
			while (!a_commands.empty())
			{
				const auto header = Read<DMUI_DrawCommand>(a_commands);
				if (!header || header->size < sizeof(DMUI_DrawCommand) || header->size % 8u != 0 ||
					header->size > a_commands.size())
					return DMUI_RESULT_INVALID_ARGUMENT;
				const auto result = One(header->kind, a_commands.first(header->size), a_pass);
				if (result != DMUI_RESULT_OK)
					return result;
				a_commands = a_commands.subspan(header->size);
			}
			return a_pass.clips == 0 ? DMUI_RESULT_OK : DMUI_RESULT_UNBALANCED_SCOPE;
		}

		[[nodiscard]] ImDrawList* Target(DMUI_DrawTarget a_target) noexcept
		{
			switch (a_target)
			{
			case DMUI_DRAW_TARGET_WINDOW:
				return ImGui::GetWindowDrawList();
			case DMUI_DRAW_TARGET_FOREGROUND:
				return ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
			case DMUI_DRAW_TARGET_BACKGROUND:
				return ImGui::GetBackgroundDrawList(ImGui::GetMainViewport());
			default:
				return nullptr;
			}
		}
	}

	DMUI_Result DrawShapes(
		DMUI_ClientHandle a_client,
		std::string_view a_clientId,
		DMUI_DrawTarget a_target,
		std::span<const std::byte> a_commands,
		bool a_draw)
	{
		if (a_commands.size() > DMUI_DRAW_MAX_BYTES || a_commands.size() % 8u != 0 ||
			reinterpret_cast<uintptr_t>(a_commands.data()) % 8u != 0 ||
			a_target < DMUI_DRAW_TARGET_WINDOW || a_target > DMUI_DRAW_TARGET_BACKGROUND)
			return DMUI_RESULT_INVALID_ARGUMENT;
		Pass pass{ .client = a_client, .clientId = a_clientId };
		if (const auto result = Run(a_commands, pass); result != DMUI_RESULT_OK || !a_draw)
			return result;

		pass.list = Target(a_target);
		if (a_target == DMUI_DRAW_TARGET_WINDOW)
		{
			if (ImGui::GetCurrentWindowRead()->SkipItems)
				return DMUI_RESULT_OK;
			pass.window = ImRect{ pass.list->GetClipRectMin(), pass.list->GetClipRectMax() };
		}
		return Run(a_commands, pass);
	}
}
