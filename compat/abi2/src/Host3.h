#pragma once

#include <imgui/imgui.h>

#include <array>
#include <cstdint>

// Both ABIs name their C structs alike, so only neutral types cross this seam.
namespace Abi2::Host3
{
	// DMUI_Result values are shared by both majors.
	using Result = int32_t;

	struct Client
	{
		const char* id;
		const char* displayName;
		const char* icon;
		const char* bridgeSourceLabel;
		uint32_t version;
		uint32_t origin;
	};

	struct Page
	{
		const char* id;
		const char* displayName;
		const char* categoryId;
		const char* summary;
		const char* icon;
		int32_t sortKey;
		uint32_t kind;
		uint64_t token;
	};

	struct Action
	{
		const char* id;
		const char* displayName;
		const char* icon;
		const char* tooltip;
		const char* suggestedChord;
		int32_t sortKey;
		uint32_t contextPolicy;
		bool bindable;
		uint64_t token;
	};

	struct State
	{
		uint32_t state;
		uint32_t unavailableReason;
		uint32_t registrationOpen;
		uint32_t clientCount;
		uint32_t pageCount;
		uint32_t demandedOverlayCount;
		uint32_t menuVisible;
	};

	struct Dialog
	{
		const char* title;
		const char* body;
		const char* acceptLabel;
		const char* cancelLabel;
		const char* hint;
		const char* initialText;
		uint32_t kind;
		uint32_t maximumTextBytes;
	};

	struct DialogEvent
	{
		uint64_t submissionId;
		uint32_t kind;
		uint32_t requiredTextCapacity;
	};

	struct Overlay
	{
		uint32_t anchor;
		ImVec2 offset;
		ImVec2 size;
		ImVec2 minimumSize;
		ImVec2 maximumSize;
		float opacity;
		float contentScale;
		uint32_t backgroundVisible;
		uint32_t borderVisible;
		uint32_t allowArrangement;
	};

	struct OverlayInfo
	{
		uint32_t anchor;
		ImVec2 offset;
		ImVec2 position;
		ImVec2 size;
		uint64_t changeGeneration;
		uint32_t arrangementCompleted;
		uint32_t visible;
		uint32_t focused;
		uint32_t focusEndReason;
		uint64_t focusGeneration;
	};

	struct Pointer
	{
		uint32_t active;
		uint32_t captured;
		uint32_t down;
		uint32_t pressed;
		uint32_t released;
		ImVec2 position;
		ImVec2 viewport;
		ImVec2 wheel;
	};

	struct RoleFont
	{
		ImFont* font{};
		float size{};
	};

	struct Theme
	{
		std::array<RoleFont, 6> roles{};
		uint32_t accent{};
		uint32_t icon{};
		uint32_t info{};
		uint32_t warning{};
		uint32_t error{};
	};

	// What the ABI 3 host calls back; tokens are ABI 2 handles.
	struct Callbacks
	{
		void (*ready)() noexcept;
		void (*unavailable)(uint32_t a_reason) noexcept;
		bool (*drawPage)(uint64_t a_page, const Theme& a_theme) noexcept;
		void (*frame)(uint64_t a_observer) noexcept;
		// ABI 3 page handles, unlike the tokens.
		void (*pageActivity)(uint64_t a_previous, uint64_t a_active) noexcept;
		Result (*action)(uint64_t a_action, bool a_pressed) noexcept;
	};

	void Connect(const void* a_api, const Callbacks& a_callbacks) noexcept;

	[[nodiscard]] Result RegisterClient(const Client& a_client, uint64_t& a_handle) noexcept;
	[[nodiscard]] Result RegisterCategory(uint64_t a_client, const char* a_id,
		const char* a_displayName, const char* a_icon, int32_t a_sortKey) noexcept;
	[[nodiscard]] Result RegisterPage(
		uint64_t a_client, const Page& a_page, uint64_t& a_handle) noexcept;
	[[nodiscard]] Result RegisterFrameObserver(
		uint64_t a_client, uint64_t a_token) noexcept;
	[[nodiscard]] Result RegisterPageActivityObserver(uint64_t a_client) noexcept;
	[[nodiscard]] Result RegisterAction(
		uint64_t a_client, const Action& a_action, uint64_t& a_handle) noexcept;
	[[nodiscard]] Result UnregisterAction(uint64_t a_client, uint64_t a_action) noexcept;
	[[nodiscard]] Result SetActionEnabled(
		uint64_t a_client, uint64_t a_action, bool a_enabled) noexcept;
	[[nodiscard]] Result GetActionBinding(uint64_t a_client, uint64_t a_action,
		uint32_t& a_state, char (&a_chord)[32]) noexcept;

	[[nodiscard]] Result GetState(State& a_state) noexcept;
	[[nodiscard]] Result SelectPage(uint64_t a_client, uint64_t a_page) noexcept;
	[[nodiscard]] Result SetFrameDemand(
		uint64_t a_client, uint64_t a_page, bool a_demanded) noexcept;

	[[nodiscard]] Result SetStatus(
		uint64_t a_client, uint32_t a_severity, const char* a_message) noexcept;
	[[nodiscard]] Result PostNotification(uint64_t a_client, uint32_t a_severity,
		const char* a_title, const char* a_message, uint32_t a_milliseconds) noexcept;
	[[nodiscard]] Result ReportDiagnostic(uint64_t a_client, uint32_t a_severity,
		const char* a_scope, const char* a_summary, const char* a_detail) noexcept;
	[[nodiscard]] Result ResolveText(const char* a_owner, const char* a_key,
		char* a_buffer, uint32_t a_capacity, uint32_t* a_required) noexcept;

	[[nodiscard]] Result RequestDialog(
		uint64_t a_client, const Dialog& a_dialog, uint64_t& a_handle) noexcept;
	[[nodiscard]] Result PollDialog(uint64_t a_client, uint64_t a_dialog,
		DialogEvent& a_event, char* a_text, uint32_t a_capacity) noexcept;
	[[nodiscard]] Result ResolveDialog(uint64_t a_client, uint64_t a_dialog,
		uint64_t a_submission, uint32_t a_accepted, const char* a_error) noexcept;
	[[nodiscard]] Result CancelDialog(uint64_t a_client, uint64_t a_dialog) noexcept;

	[[nodiscard]] Result ConfigureOverlay(
		uint64_t a_client, uint64_t a_page, const Overlay& a_overlay) noexcept;
	[[nodiscard]] Result ResetOverlay(uint64_t a_client, uint64_t a_page) noexcept;
	[[nodiscard]] Result SetOverlayFocus(
		uint64_t a_client, uint64_t a_page, bool a_focused) noexcept;
	[[nodiscard]] Result GetOverlayInfo(
		uint64_t a_client, uint64_t a_page, OverlayInfo& a_info) noexcept;

	[[nodiscard]] Result GetPointer(uint64_t a_client, Pointer& a_pointer) noexcept;
}
