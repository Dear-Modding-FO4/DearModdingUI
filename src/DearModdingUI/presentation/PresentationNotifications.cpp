#include <DearModdingUI/presentation/PresentationServices.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/controls/FieldFeedback.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/Registry.h>
#include <DearModdingUI/localization/Localization.h>
#include <Support/BoundedString.h>
#include <Support/PublishingLock.h>
#include "PresentationServiceOwners.h"
#include "notifications/Queue.h"

#include <imgui/imgui.h>
#include <REX/REX.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <cmath>
#include <mutex>
#include <ranges>

namespace DearModdingUI::PresentationServices
{
	namespace
	{
		struct NotificationService
		{
			std::mutex mutex;
			Notifications::Queue queue;
			std::atomic<bool> queued{};
		};

		[[nodiscard]] NotificationService& GetNotificationService() noexcept
		{
			static NotificationService service;
			return service;
		}

		[[nodiscard]] auto LockNotifications(NotificationService& a_service)
		{
			return Support::PublishingLock{ a_service.mutex, [&a_service]() noexcept {
				a_service.queued.store(!a_service.queue.Empty(), std::memory_order_release);
			} };
		}

		struct ToastLayout
		{
			float height;
			float nameHeight;
			float titleHeight;
			float messageHeight;
			float nameWidth;
		};

		[[nodiscard]] ToastLayout Measure(
			const Notifications::Toast& a_toast, float a_width, float a_maximumHeight)
		{
			const auto gap = ImGui::GetStyle().ItemSpacing.y;
			const auto fontSize = ImGui::GetFontSize();
			const auto nameWidth = a_width - (a_toast.count > 1 ? fontSize * 7.0f : 0.0f);
			float name{};
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubtext };
				name = (std::min)(
					ImGui::CalcTextSize(a_toast.clientName.c_str(), nullptr, false, nameWidth).y,
					fontSize * 3.0f);
			}
			float title{};
			if (!a_toast.title.empty())
			{
				const Theme::FontGuard font{ Theme::FontRole::kSubheading };
				title = (std::min)(
					ImGui::CalcTextSize(a_toast.title.c_str(), nullptr, false, a_width).y,
					ImGui::GetFontSize() * 3.0f) + gap;
			}
			const auto available = (std::max)(fontSize, a_maximumHeight - name - gap - title);
			const auto message = (std::min)(
				ImGui::CalcTextSize(a_toast.message.c_str(), nullptr, false, a_width).y, available);
			return { name + gap + title + message, name, title, message, nameWidth };
		}

		[[nodiscard]] float Visibility(
			const Notifications::Toast& a_toast, Notifications::Clock::time_point a_now) noexcept
		{
			if (Motion::IsReduced())
				return 1.0f;
			using Seconds = std::chrono::duration<float>;
			const auto age = Seconds{ a_now - a_toast.appeared.value_or(a_now) }.count();
			const auto left = Seconds{ a_toast.remaining }.count();
			return (std::min)(Motion::EaseOut(age / Theme::kToastDefaults.fadeInSeconds),
				std::clamp(left / Theme::kToastDefaults.fadeOutSeconds, 0.0f, 1.0f));
		}

		template <class Callback>
		void ForEachToast(const Notifications::Queue& a_queue, Callback&& a_callback)
		{
			const auto* viewport = ImGui::GetMainViewport();
			const auto fontSize = ImGui::GetFontSize();
			const auto& look = Theme::kToastDefaults;
			const ImVec2 padding{ look.padding.x * Theme::Scale(), look.padding.y * Theme::Scale() };
			const auto width = (std::min)(fontSize * 25.0f, viewport->WorkSize.x - fontSize * 2.0f);
			const auto textWidth = width - padding.x * 2.0f;
			const auto right = viewport->WorkPos.x + viewport->WorkSize.x - fontSize;
			auto y = viewport->WorkPos.y + viewport->WorkSize.y - fontSize;
			for (auto toast : a_queue.Visible() | std::views::reverse)
			{
				for (auto* text : { &toast.clientName, &toast.title, &toast.message })
					Localization::Translate(*text, toast.clientId);
				const auto layout = Measure(toast, textWidth,
					viewport->WorkSize.y - fontSize * 2.0f - padding.y * 2.0f);
				const auto height = layout.height + padding.y * 2.0f;
				const ImVec2 minimum{ right - width, y - height };
				const ImVec2 maximum{ right, y };
				if (minimum.y < viewport->WorkPos.y + fontSize)
					continue;
				a_callback(toast, layout, minimum, maximum, textWidth, padding);
				y -= height + ImGui::GetStyle().ItemSpacing.y;
			}
		}

		void DrawText(
			ImDrawList& a_draw, const std::string& a_text, ImVec2 a_position,
			ImU32 a_color, float a_width, float a_height)
		{
			const auto fontSize = ImGui::GetFontSize();
			const auto overflow = ImGui::CalcTextSize(a_text.c_str(), nullptr, false, a_width).y > a_height;
			const auto height = overflow ?
				(std::max)(0.0f, std::floor(a_height / fontSize) - 1.0f) * fontSize : a_height;
			a_draw.PushClipRect(a_position, { a_position.x + a_width, a_position.y + height }, true);
			a_draw.AddText(ImGui::GetFont(), fontSize, a_position, a_color, a_text.c_str(), nullptr, a_width);
			a_draw.PopClipRect();
			if (overflow)
				a_draw.AddText({ a_position.x, a_position.y + height }, a_color, "...");
		}

		void Enqueue(Notifications::Toast a_toast)
		{
			auto& service = GetNotificationService();
			const auto lock = LockNotifications(service);
			if (service.queue.Post(std::move(a_toast)))
				REX::DEBUG("DearModdingUI: notification queue full; dropped oldest queued toast");
		}

		[[nodiscard]] ImVec4 SeverityColor(DMUI_Severity a_severity) noexcept
		{
			switch (a_severity)
			{
			case DMUI_SEVERITY_INFO:
				return FieldFeedback::SeverityColor(DMUI_SEVERITY_INFO);
			case DMUI_SEVERITY_WARNING:
				return FieldFeedback::SeverityColor(DMUI_SEVERITY_WARNING);
			case DMUI_SEVERITY_ERROR:
				return FieldFeedback::SeverityColor(DMUI_SEVERITY_ERROR);
			default:
				return Theme::StatusTextColor(a_severity);
			}
		}
	}

	DMUI_Result PostNotification(
		const Registry& a_registry,
		DMUI_ClientHandle a_client,
		const DMUI_NotificationDescriptor* a_descriptor) noexcept
	{
		if (!a_descriptor || a_client == DMUI_INVALID_CLIENT_HANDLE ||
			a_descriptor->severity > DMUI_SEVERITY_ERROR ||
			!(a_descriptor->durationSeconds >= 0.0f))
			return DMUI_RESULT_INVALID_ARGUMENT;
		try
		{
			Notifications::Toast toast;
			auto ownerResult = a_registry.CopyClientDisplayName(a_client, toast.clientName);
			if (ownerResult == DMUI_RESULT_OK)
				ownerResult = a_registry.CopyClientId(a_client, toast.clientId);
			if (ownerResult != DMUI_RESULT_OK)
				return ownerResult;
			toast.owner = a_client;
			toast.severity = a_descriptor->severity;
			if (!Support::CopyBoundedString(a_descriptor->message, 1024, false, toast.message) ||
				!Support::CopyBoundedString(a_descriptor->title, 256, true, toast.title))
				return DMUI_RESULT_INVALID_DESCRIPTOR;
			const auto seconds = a_descriptor->durationSeconds > 0.0f ?
				(std::clamp)(a_descriptor->durationSeconds, 0.25f, 30.0f) :
				5.0f;
			toast.duration = std::chrono::milliseconds{ std::lround(seconds * 1000.0f) };
			Enqueue(std::move(toast));
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	void PostHostNotification(
		DMUI_Severity a_severity,
		std::string_view a_title,
		std::string_view a_message,
		std::chrono::milliseconds a_duration) noexcept
	{
		try
		{
			Notifications::Toast toast;
			toast.severity = a_severity;
			toast.clientName = kHostDisplayName;
			toast.title = a_title;
			toast.message = a_message;
			toast.duration = a_duration;
			Enqueue(std::move(toast));
		}
		catch (...)
		{
			REX::WARN("DearModdingUI: host notification could not be queued");
		}
	}

	void DrawNotifications(bool a_cursorActive) noexcept
	{
		try
		{
			auto& service = GetNotificationService();
			const auto lock = LockNotifications(service);
			const auto now = Notifications::Clock::now();
			const auto& style = ImGui::GetStyle();
			const auto fontSize = ImGui::GetFontSize();
			uint64_t hovered{};
			if (a_cursorActive)
				ForEachToast(service.queue, [&](const auto& a_toast, const auto&, ImVec2 a_minimum,
					ImVec2 a_maximum, float, const ImVec2&) {
					if (ImGui::IsMouseHoveringRect(a_minimum, a_maximum, false))
						hovered = a_toast.id;
				});
			service.queue.Advance(now, hovered);
			auto* draw = ImGui::GetForegroundDrawList();
			ForEachToast(service.queue, [&](const auto& toast, const auto& layout, ImVec2 minimum,
				ImVec2 maximum, float textWidth, const ImVec2& padding) {
				const auto& look = Theme::kToastDefaults;
				const auto scale = Theme::Scale();
				const auto rounding = style.FrameRounding * look.roundingRatio;
				const auto visibility = Visibility(toast, now);
				ImGui::PushStyleVar(ImGuiStyleVar_Alpha, style.Alpha * visibility);
				const auto spread = look.shadowSpread * scale;
				draw->AddRectFilled(
					{ minimum.x + look.shadowOffset.x * scale - spread,
						minimum.y + look.shadowOffset.y * scale - spread },
					{ maximum.x + look.shadowOffset.x * scale + spread,
						maximum.y + look.shadowOffset.y * scale + spread },
					ImGui::GetColorU32({ 0.0f, 0.0f, 0.0f, look.shadowOpacity }),
					rounding + spread);
				const auto severity = SeverityColor(toast.severity);
				draw->AddRectFilled(
					minimum, maximum, ImGui::GetColorU32(Theme::SurfaceColor()), rounding);
				draw->AddRect(minimum, maximum,
					ImGui::GetColorU32(Theme::WithOpacity(severity, look.borderOpacity)),
					rounding, look.borderSize * scale);
				const auto accent = ImGui::GetColorU32(severity);
				const auto stripe = look.stripeWidth * scale;
				draw->AddRectFilled({ minimum.x + padding.x * 0.4f, minimum.y + padding.y },
					{ minimum.x + padding.x * 0.4f + stripe, maximum.y - padding.y },
					accent, stripe * 0.5f);
				ImVec2 position{ minimum.x + padding.x, minimum.y + padding.y };
				{
					const Theme::FontGuard font{ Theme::FontRole::kSubtext };
					DrawText(*draw, toast.clientName, position, accent, layout.nameWidth, layout.nameHeight);
				}
				position.y += layout.nameHeight + style.ItemSpacing.y;
				if (!toast.title.empty())
				{
					const Theme::FontGuard font{ Theme::FontRole::kSubheading };
					DrawText(*draw, toast.title, position, ImGui::GetColorU32(ImGuiCol_Text),
						textWidth, layout.titleHeight - style.ItemSpacing.y);
					position.y += layout.titleHeight;
				}
				// A dimmer body keeps the title as the toast's first read.
				DrawText(*draw, toast.message, position,
					ImGui::GetColorU32(ImGuiCol_Text, toast.title.empty() ? 1.0f : 0.78f),
					textWidth, layout.messageHeight);
				if (toast.count > 1)
				{
					std::array<char, 16> count{};
					std::snprintf(count.data(), count.size(), "x%u", toast.count);
					const auto size = ImGui::CalcTextSize(count.data());
					const ImVec2 badge{ maximum.x - padding.x - size.x, minimum.y + padding.y };
					draw->AddRectFilled({ badge.x - 4.0f, badge.y - 2.0f },
						{ maximum.x - padding.x + 4.0f, badge.y + size.y + 2.0f },
						ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
					draw->AddText(badge, ImGui::GetColorU32(ImGuiCol_Text), count.data());
				}
				ImGui::PopStyleVar();
				service.queue.Presented(toast.id, now);
			});
		}
		catch (...)
		{}
	}

	namespace Notifications
	{
		void Clear() noexcept
		{
			auto& service = GetNotificationService();
			const auto lock = LockNotifications(service);
			service.queue = {};
		}

		bool HasFrameDemand() noexcept
		{
			return GetNotificationService().queued.load(std::memory_order_acquire);
		}

#if defined(DMUI_UI_TESTING)
		Queue Snapshot()
		{
			auto& service = GetNotificationService();
			const std::scoped_lock lock{ service.mutex };
			return service.queue;
		}
#endif
	}
}
