#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/presentation/Theme.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <REX/REX.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <cstdio>
#include <mutex>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace DearModdingUI::PresentationServices
{
	namespace
	{
		// Scales the text and units of every window until the next call.
		void SetContentScale(float a_scale) noexcept
		{
			ImGui::GetStyle().FontScaleMain = a_scale;
			ImGui::UpdateCurrentFontSize(0.0f);
		}

		[[nodiscard]] bool IsResizingOverlay(ImGuiWindow* a_window) noexcept
		{
			if (!a_window || GImGui->ActiveIdWindow != a_window || GImGui->ActiveId == 0 ||
				!ImGui::IsMouseDown(ImGuiMouseButton_Left))
				return false;
			for (int index = 0; index < 4; ++index)
				if (GImGui->ActiveId == ImGui::GetWindowResizeCornerID(a_window, index) ||
					GImGui->ActiveId == ImGui::GetWindowResizeBorderID(a_window, static_cast<ImGuiDir>(index)))
					return true;
			return false;
		}

		[[nodiscard]] bool IsMovingOverlay(const ImGuiWindow* a_window) noexcept
		{
			return a_window && GImGui->MovingWindow &&
				GImGui->MovingWindow->RootWindow == a_window &&
				ImGui::IsMouseDown(ImGuiMouseButton_Left);
		}

		// Pixels per step of an overlay's measure.
		struct OverlayScales
		{
			float offset{};
			float size{};

			[[nodiscard]] bool operator==(const OverlayScales&) const = default;
		};

		struct OverlayEntry
		{
			std::string key;
			DMUI_ClientHandle owner{ DMUI_INVALID_CLIENT_HANDLE };
			DMUI_PageHandle page{ DMUI_INVALID_PAGE_HANDLE };
			DMUI_ManagedOverlayOptions options{};
			DMUI_OverlayInfo placement{};
			// The wanted size, in the overlay's measure.
			DMUI_Vec2 size{};
			OverlayScales scales{};
			bool configured{};
			bool positionPending{};
			bool sizePending{};
			bool arrangementInProgress{};
			// The offset is the player's, so it is saved.
			bool offsetArranged{};
			bool focused{};
		};

		struct OverlayService
		{
			struct SavedPlacement
			{
				DMUI_OverlayAnchor anchor{ DMUI_OVERLAY_ANCHOR_TOP_LEFT };
				// Entries from before measures existed are pixels.
				DMUI_OverlayMeasure measure{ DMUI_OVERLAY_MEASURE_PIXELS };
				DMUI_Vec2 offset{};
				DMUI_Vec2 size{};
				bool hasOffset{};
				bool hasSize{};
			};
			std::mutex mutex;
			std::vector<OverlayEntry> overlays;
			std::map<std::string, SavedPlacement> saved;
		};

		[[nodiscard]] OverlayService& GetOverlayService() noexcept
		{
			static OverlayService service;
			return service;
		}

		[[nodiscard]] OverlayEntry* FindOverlay(
			OverlayService& a_service,
			DMUI_PageHandle a_page) noexcept
		{
			const auto found = std::ranges::find(
				a_service.overlays, a_page, &OverlayEntry::page);
			return found == a_service.overlays.end() ? nullptr : &*found;
		}

		[[nodiscard]] std::string OverlayKey(std::string_view a_client, std::string_view a_page)
		{
			if (a_client.empty() || a_page.empty())
				return {};
			constexpr char hex[]{ "0123456789abcdef" };
			std::string key;
			for (const auto part : { a_client, a_page })
			{
				if (!key.empty())
					key += '/';
				for (const unsigned char byte : part)
				{
					key += hex[byte >> 4];
					key += hex[byte & 15];
				}
			}
			return key;
		}

		void ApplyOverlayDefaults(OverlayEntry& a_overlay) noexcept
		{
			a_overlay.placement.anchor = a_overlay.options.anchor;
			a_overlay.placement.offset = a_overlay.options.offset;
			a_overlay.size = a_overlay.options.size;
			a_overlay.positionPending = a_overlay.sizePending = true;
			a_overlay.arrangementInProgress = a_overlay.offsetArranged = false;
		}

		void ApplySavedPlacement(const OverlayService& a_service, OverlayEntry& a_overlay) noexcept
		{
			const auto saved = a_service.saved.find(a_overlay.key);
			if (saved == a_service.saved.end() || !saved->second.hasSize ||
				saved->second.measure != a_overlay.options.measure)
				return;
			if (saved->second.anchor == a_overlay.options.anchor && saved->second.hasOffset)
			{
				a_overlay.placement.offset = saved->second.offset;
				a_overlay.positionPending = a_overlay.offsetArranged = true;
			}
			a_overlay.size = saved->second.size;
			a_overlay.sizePending = true;
		}

		[[nodiscard]] constexpr bool IsOverlayAnchor(DMUI_OverlayAnchor a_anchor) noexcept
		{
			return a_anchor <= DMUI_OVERLAY_ANCHOR_SCREEN_POSITION;
		}

		[[nodiscard]] constexpr bool IsOverlayMeasure(DMUI_OverlayMeasure a_measure) noexcept
		{
			return a_measure <= DMUI_OVERLAY_MEASURE_PIXELS;
		}

		[[nodiscard]] OverlayScales ScalesFor(const DMUI_ManagedOverlayOptions& a_options) noexcept
		{
			if (a_options.measure == DMUI_OVERLAY_MEASURE_PIXELS)
				return { 1.0f, 1.0f };
			const auto unit = Theme::FontSize(Theme::FontRole::kBody);
			return { unit, unit * a_options.contentScale };
		}

		[[nodiscard]] ImVec2 ResolveOverlaySize(
			const DMUI_ManagedOverlayOptions& a_options,
			float a_scale) noexcept
		{
			const auto resolve = [a_scale](float a_size, float a_minimum) {
				return (a_size > 0.0f ? a_size : a_minimum) * a_scale;
			};
			return {
				resolve(a_options.size.x, a_options.minimumSize.x),
				resolve(a_options.size.y, a_options.minimumSize.y)
			};
		}

		// Turns a distance from the anchor's corner into a top-left, and back.
		[[nodiscard]] ImVec2 MirrorToAnchor(
			DMUI_OverlayAnchor a_anchor,
			ImVec2 a_viewport,
			ImVec2 a_size,
			ImVec2 a_point) noexcept
		{
			if (a_anchor == DMUI_OVERLAY_ANCHOR_TOP_RIGHT || a_anchor == DMUI_OVERLAY_ANCHOR_BOTTOM_RIGHT)
				a_point.x = a_viewport.x - a_size.x - a_point.x;
			if (a_anchor == DMUI_OVERLAY_ANCHOR_BOTTOM_LEFT || a_anchor == DMUI_OVERLAY_ANCHOR_BOTTOM_RIGHT)
				a_point.y = a_viewport.y - a_size.y - a_point.y;
			return a_point;
		}
	}

	void RegisterOverlaySettings() noexcept
	{
		if (ImGui::FindSettingsHandler("DMUIOverlay"))
			return;
		auto& service = GetOverlayService();
		{
			const std::scoped_lock lock{ service.mutex };
			service.saved.clear();
			for (auto& overlay : service.overlays)
			{
				overlay.placement = {};
				ApplyOverlayDefaults(overlay);
			}
		}
		ImGuiSettingsHandler handler{};
		handler.TypeName = "DMUIOverlay";
		handler.TypeHash = ImHashStr(handler.TypeName);
		handler.ReadInitFn = [](ImGuiContext*, ImGuiSettingsHandler*) {
			auto& service = GetOverlayService();
			const std::scoped_lock lock{ service.mutex };
			service.saved.clear();
		};
		handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler*, const char* a_name) -> void* {
			try
			{
				auto& service = GetOverlayService();
				const std::scoped_lock lock{ service.mutex };
				return &service.saved[a_name];
			}
			catch (...)
			{
				REX::ERROR("DearModdingUI: overlay settings could not be read");
				return nullptr;
			}
		};
		handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* a_entry, const char* a_line) {
			auto& entry = *static_cast<OverlayService::SavedPlacement*>(a_entry);
			unsigned int anchor{};
			if (sscanf_s(a_line, "Anchor=%u", &anchor) == 1 && IsOverlayAnchor(anchor))
				entry.anchor = anchor;
			unsigned int measure{};
			if (sscanf_s(a_line, "Measure=%u", &measure) == 1 && IsOverlayMeasure(measure))
				entry.measure = measure;
			DMUI_Vec2 value{};
			if (sscanf_s(a_line, "Offset=%f,%f", &value.x, &value.y) == 2 &&
				std::isfinite(value.x) && std::isfinite(value.y))
			{
				entry.offset = value;
				entry.hasOffset = true;
			}
			if (sscanf_s(a_line, "Size=%f,%f", &value.x, &value.y) == 2 &&
				std::isfinite(value.x) && std::isfinite(value.y) && value.x > 0 && value.y > 0)
			{
				entry.size = value;
				entry.hasSize = true;
			}
		};
		handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler*, ImGuiTextBuffer* a_buffer) {
			auto& service = GetOverlayService();
			const std::scoped_lock lock{ service.mutex };
			for (const auto& [key, entry] : service.saved)
				if (entry.hasSize)
				{
					a_buffer->appendf("[DMUIOverlay][%s]\nAnchor=%u\nMeasure=%u\n",
						key.c_str(), entry.anchor, entry.measure);
					if (entry.hasOffset)
						a_buffer->appendf("Offset=%.9g,%.9g\n", entry.offset.x, entry.offset.y);
					a_buffer->appendf("Size=%.9g,%.9g\n\n", entry.size.x, entry.size.y);
				}
		};
		handler.ApplyAllFn = [](ImGuiContext*, ImGuiSettingsHandler*) {
			auto& service = GetOverlayService();
			const std::scoped_lock lock{ service.mutex };
			for (auto& overlay : service.overlays)
				ApplySavedPlacement(service, overlay);
		};
		ImGui::AddSettingsHandler(&handler);
		// Ready callbacks configure overlays before ImGui's first NewFrame loads settings.
		if (!GImGui->SettingsLoaded && ImGui::GetIO().IniFilename)
			ImGui::LoadIniSettingsFromDisk(ImGui::GetIO().IniFilename);
	}

	DMUI_Result ConfigureOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		const DMUI_ManagedOverlayOptions* a_options,
		std::string_view a_clientId,
		std::string_view a_pageId) noexcept
	{
		if (!a_options || a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_page == DMUI_INVALID_PAGE_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		if (!IsOverlayAnchor(a_options->anchor) ||
			!IsOverlayMeasure(a_options->measure) ||
			!std::isfinite(a_options->offset.x) ||
			!std::isfinite(a_options->offset.y) ||
			!std::isfinite(a_options->size.x) ||
			!std::isfinite(a_options->size.y) ||
			!std::isfinite(a_options->minimumSize.x) ||
			!std::isfinite(a_options->minimumSize.y) ||
			!std::isfinite(a_options->maximumSize.x) ||
			!std::isfinite(a_options->maximumSize.y) ||
			!std::isfinite(a_options->opacity) ||
			!std::isfinite(a_options->contentScale) ||
			a_options->opacity < 0.0f ||
			a_options->opacity > 1.0f ||
			a_options->contentScale < 0.5f ||
			a_options->contentScale > 3.0f ||
			a_options->size.x < 0.0f ||
			a_options->size.y < 0.0f ||
			a_options->minimumSize.x < 0.0f ||
			a_options->minimumSize.y < 0.0f ||
			(a_options->maximumSize.x > 0.0f &&
				a_options->maximumSize.x < a_options->minimumSize.x) ||
			(a_options->maximumSize.y > 0.0f &&
				a_options->maximumSize.y < a_options->minimumSize.y))
			return DMUI_RESULT_INVALID_ARGUMENT;
		try
		{
			auto& service = GetOverlayService();
			const std::scoped_lock lock{ service.mutex };
			auto* overlay = FindOverlay(service, a_page);
			if (overlay && overlay->owner != a_client)
				return DMUI_RESULT_PAGE_NOT_FOUND;
			if (!overlay)
			{
				const auto key = OverlayKey(a_clientId, a_pageId);
				service.overlays.push_back({});
				overlay = &service.overlays.back();
				overlay->owner = a_client;
				overlay->page = a_page;
				overlay->key = key;
			}
			const auto measureChanged = !overlay->configured ||
				overlay->options.measure != a_options->measure;
			const auto positionChanged = measureChanged ||
				overlay->options.anchor != a_options->anchor ||
				overlay->options.offset.x != a_options->offset.x ||
				overlay->options.offset.y != a_options->offset.y;
			const auto sizeChanged = measureChanged ||
				overlay->options.size.x != a_options->size.x ||
				overlay->options.size.y != a_options->size.y;
			if (positionChanged)
			{
				overlay->placement.offset = a_options->offset;
				overlay->offsetArranged = false;
			}
			if (sizeChanged)
				overlay->size = a_options->size;
			const auto firstConfigure = !overlay->configured;
			overlay->options = *a_options;
			if (firstConfigure)
				ApplySavedPlacement(service, *overlay);
			overlay->positionPending |= positionChanged;
			overlay->sizePending |= sizeChanged;
			overlay->configured = true;
			overlay->placement.anchor = a_options->anchor;
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	DMUI_Result ResetOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		std::string_view a_clientId,
		std::string_view a_pageId) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE || a_page == DMUI_INVALID_PAGE_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		try
		{
			auto& service = GetOverlayService();
			const std::scoped_lock lock{ service.mutex };
			auto* overlay = FindOverlay(service, a_page);
			if (overlay && overlay->owner != a_client)
				return DMUI_RESULT_PAGE_NOT_FOUND;
			const auto key = overlay ? overlay->key : OverlayKey(a_clientId, a_pageId);
			if (service.saved.erase(key) && ImGui::GetCurrentContext())
				ImGui::MarkIniSettingsDirty();
			if (overlay)
				ApplyOverlayDefaults(*overlay);
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	DMUI_Result QueryOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		DMUI_OverlayInfo* a_placement) noexcept
	{
		if (!a_placement || a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_page == DMUI_INVALID_PAGE_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		auto& service = GetOverlayService();
		const std::scoped_lock lock{ service.mutex };
		const auto* overlay = FindOverlay(service, a_page);
		if (!overlay || overlay->owner != a_client || !overlay->configured)
			return DMUI_RESULT_PAGE_NOT_FOUND;
		*a_placement = overlay->placement;
		return DMUI_RESULT_OK;
	}

	bool KeepsGameRunning(DMUI_PageHandle a_overlay) noexcept
	{
		auto& service = GetOverlayService();
		const std::scoped_lock lock{ service.mutex };
		const auto* overlay = FindOverlay(service, a_overlay);
		return overlay && overlay->options.keepGameRunning != 0;
	}

	ManagedOverlayBeginResult BeginManagedOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		std::string_view a_label,
		ManagedOverlayInput a_input) noexcept
	{
		DMUI_ManagedOverlayOptions options{};
		DMUI_OverlayInfo previous{};
		bool positionPending{};
		bool sizePending{};
		bool wasFocused{};
		OverlayScales scales{};
		const auto focused = a_input == ManagedOverlayInput::kFocused ||
			a_input == ManagedOverlayInput::kFocusGranted;
		{
			auto& service = GetOverlayService();
			const std::scoped_lock lock{ service.mutex };
			auto* overlay = FindOverlay(service, a_page);
			if (!overlay || overlay->owner != a_client || !overlay->configured)
				return ManagedOverlayBeginResult::kNotConfigured;
			options = overlay->options;
			previous = overlay->placement;
			options.offset = previous.offset;
			options.size = overlay->size;
			scales = ScalesFor(options);
			// A new resolution or UI scale keeps the overlay's size in units.
			const auto rescaled = std::exchange(overlay->scales, scales) != scales;
			positionPending = std::exchange(overlay->positionPending, false) || rescaled;
			sizePending = std::exchange(overlay->sizePending, false) || rescaled;
			wasFocused = std::exchange(overlay->focused, focused);
		}

		const auto scale = scales.size;
		const auto viewport = ImGui::GetIO().DisplaySize;
		const ImVec2 minimum{
			options.minimumSize.x > 0.0f ?
				options.minimumSize.x * scale :
				0.0f,
			options.minimumSize.y > 0.0f ?
				options.minimumSize.y * scale :
				0.0f
		};
		const ImVec2 maximum{
			options.maximumSize.x > 0.0f ?
				options.maximumSize.x * scale :
				(std::numeric_limits<float>::max)(),
			options.maximumSize.y > 0.0f ?
				options.maximumSize.y * scale :
				(std::numeric_limits<float>::max)()
		};
		auto expectedSize = sizePending || previous.changeGeneration == 0 ?
			ResolveOverlaySize(options, scale) :
			ImVec2{ previous.size.x, previous.size.y };
		const auto clamp = [](float a_value, float a_minimum, float a_maximum) {
			return a_value > 0.0f ? std::clamp(a_value, a_minimum, a_maximum) : 0.0f;
		};
		expectedSize = {
			clamp(expectedSize.x, minimum.x, maximum.x),
			clamp(expectedSize.y, minimum.y, maximum.y)
		};
		auto position = MirrorToAnchor(options.anchor, viewport, expectedSize,
			{ options.offset.x * scales.offset, options.offset.y * scales.offset });
		const auto anchored = options.anchor != DMUI_OVERLAY_ANCHOR_FREE;
		const auto movable = options.allowArrangement &&
			options.anchor != DMUI_OVERLAY_ANCHOR_SCREEN_POSITION;
		const auto onScreen = [&](ImVec2 a_position, ImVec2 a_size) {
			return ImVec2{
				std::clamp(a_position.x, 0.0f, (std::max)(viewport.x - a_size.x, 0.0f)),
				std::clamp(a_position.y, 0.0f, (std::max)(viewport.y - a_size.y, 0.0f))
			};
		};
		// The player may have placed it at a larger resolution.
		if (movable || !anchored)
			position = onScreen(position, expectedSize);
		const std::string windowLabel{
			a_label.empty() ? "Managed overlay" : a_label
		};
		// Let ImGui own the geometry until release, then restore the final anchor.
		auto* const existing = ImGui::FindWindowByName(windowLabel.c_str());
		const auto resizing = IsResizingOverlay(existing);
		const auto moving = movable && IsMovingOverlay(existing);
		if ((anchored && !resizing && !moving) || (!anchored && positionPending) || previous.changeGeneration == 0)
			ImGui::SetNextWindowPos(position, ImGuiCond_Always);
		if (sizePending)
			ImGui::SetNextWindowSize(expectedSize, ImGuiCond_Always);
		else if (options.minimumSize.x > 0.0f || options.minimumSize.y > 0.0f)
			ImGui::SetNextWindowSize(ResolveOverlaySize(options, scale), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSizeConstraints(minimum, maximum);
		ImGui::SetNextWindowBgAlpha(options.opacity);
		const auto arrangementEnabled =
			a_input != ManagedOverlayInput::kPassive && options.allowArrangement;
		auto flags =
			ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing |
			ImGuiWindowFlags_NoNav;
		if (!arrangementEnabled)
			flags |= focused ?
				ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize :
				ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove;
		// A click on empty space clears window focus; keep keyboard input with the focused overlay.
		if (a_input == ManagedOverlayInput::kFocusGranted || (focused && !GImGui->NavWindow))
			ImGui::SetNextWindowFocus();
		if (!movable)
			flags |= ImGuiWindowFlags_NoMove;
		if (!options.backgroundVisible)
			flags |= ImGuiWindowFlags_NoBackground;
		if (!options.borderVisible)
			flags |= ImGuiWindowFlags_NoDecoration;
		SetContentScale(options.contentScale);
		const auto opened = ImGui::Begin(windowLabel.c_str(), nullptr, flags);
		if (wasFocused && !focused)
		{
			// A shell opened over a lost focus must not keep typing into this overlay.
			auto* window = ImGui::GetCurrentWindow();
			if (GImGui->ActiveIdWindow && GImGui->ActiveIdWindow->RootWindow == window)
				ImGui::ClearActiveID();
			if (GImGui->NavWindow && GImGui->NavWindow->RootWindow == window)
				ImGui::FocusWindow(nullptr);
		}

		const auto currentPosition = ImGui::GetWindowPos();
		const auto currentSize = ImGui::GetWindowSize();
		auto& service = GetOverlayService();
		const std::scoped_lock lock{ service.mutex };
		auto* overlay = FindOverlay(service, a_page);
		if (overlay)
		{
			const auto changed =
				overlay->placement.position.x != currentPosition.x ||
				overlay->placement.position.y != currentPosition.y ||
				overlay->placement.size.x != currentSize.x ||
				overlay->placement.size.y != currentSize.y;
			overlay->placement.position = {
				currentPosition.x,
				currentPosition.y
			};
			overlay->placement.size = { currentSize.x, currentSize.y };
			if (!anchored || moving)
			{
				const auto offset = MirrorToAnchor(options.anchor, viewport, currentSize,
					anchored ? onScreen(currentPosition, currentSize) : currentPosition);
				overlay->placement.offset = { offset.x / scales.offset, offset.y / scales.offset };
				overlay->offsetArranged |= moving;
			}
			overlay->placement.visible = 1u;
			if (changed)
				++overlay->placement.changeGeneration;
			if (arrangementEnabled && changed && (moving || resizing))
				overlay->arrangementInProgress = true;
			overlay->placement.arrangementCompleted =
				arrangementEnabled &&
				overlay->arrangementInProgress &&
				ImGui::IsMouseReleased(ImGuiMouseButton_Left) ?
				1u :
				0u;
			if (overlay->placement.arrangementCompleted)
			{
				overlay->arrangementInProgress = false;
				overlay->size = { currentSize.x / scale, currentSize.y / scale };
				if (!overlay->key.empty())
				{
					try
					{
						service.saved[overlay->key] = {
							options.anchor, options.measure, overlay->placement.offset,
							overlay->size, !anchored || overlay->offsetArranged, true
						};
						ImGui::MarkIniSettingsDirty();
					}
					catch (...)
					{
						REX::ERROR("DearModdingUI: overlay arrangement could not be retained");
					}
				}
			}
		}
		return opened ?
			ManagedOverlayBeginResult::kVisible :
			ManagedOverlayBeginResult::kHidden;
	}

	void EndManagedOverlay() noexcept
	{
		ImGui::End();
		SetContentScale(1.0f);
	}
}
