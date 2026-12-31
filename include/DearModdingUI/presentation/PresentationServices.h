#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/CUIAPI.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

struct ID3D11Device;
struct ID3D11ShaderResourceView;

namespace DearModdingUI { class Registry; }

namespace DearModdingUI::PresentationServices
{
	[[nodiscard]] DMUI_Result LoadImageFile(
		DMUI_ClientHandle a_client, const char* a_utf8Path, DMUI_ImageHandle* a_image) noexcept;

	void SetDevice(ID3D11Device* a_device) noexcept;
	[[nodiscard]] ID3D11Device* Device() noexcept;
	void InvalidateDevice() noexcept;
	void BeginFrame() noexcept;
	void CompleteRenderSubmission() noexcept;
	void DiscardFrame() noexcept;

	[[nodiscard]] uint64_t DeviceGeneration() noexcept;

	[[nodiscard]] DMUI_Result ImportD3D11Image(
		DMUI_ClientHandle a_client,
		const DMUI_D3D11ImageDescriptor* a_descriptor,
		DMUI_ImageHandle* a_image) noexcept;
	[[nodiscard]] DMUI_Result CreateImage(
		DMUI_ClientHandle a_client,
		const DMUI_ImageDescriptor* a_descriptor,
		DMUI_ImageHandle* a_image) noexcept;
	[[nodiscard]] DMUI_Result UpdateImage(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image,
		const DMUI_ImageDescriptor* a_descriptor) noexcept;
	[[nodiscard]] DMUI_Result DrawImage(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image,
		const DMUI_ImageDrawOptions* a_options,
		uint32_t* a_drawn) noexcept;
	[[nodiscard]] DMUI_Result ReleaseImage(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image) noexcept;
	[[nodiscard]] DMUI_Result QueryImage(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image,
		DMUI_ImageInfo* a_info) noexcept;
#if defined(DMUI_UI_TESTING)
	[[nodiscard]] ID3D11ShaderResourceView* RetainImageViewForTests(
		DMUI_ClientHandle a_client,
		DMUI_ImageHandle a_image) noexcept;
#endif

	[[nodiscard]] DMUI_Result ConfigureOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		const DMUI_ManagedOverlayOptions* a_options,
		std::string_view a_clientId = {},
		std::string_view a_pageId = {}) noexcept;
	void RegisterOverlaySettings() noexcept;
	[[nodiscard]] DMUI_Result ResetOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		std::string_view a_clientId = {},
		std::string_view a_pageId = {}) noexcept;
	[[nodiscard]] DMUI_Result QueryOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		DMUI_OverlayInfo* a_placement) noexcept;
	[[nodiscard]] bool KeepsGameRunning(DMUI_PageHandle a_overlay) noexcept;
	enum class ManagedOverlayBeginResult
	{
		kNotConfigured,
		kHidden,
		kVisible
	};

	enum class ManagedOverlayInput : uint32_t
	{
		kPassive,
		kArrangement,
		kFocused,
		kFocusGranted
	};

	[[nodiscard]] ManagedOverlayBeginResult BeginManagedOverlay(
		DMUI_ClientHandle a_client,
		DMUI_PageHandle a_page,
		std::string_view a_label,
		ManagedOverlayInput a_input) noexcept;
	void EndManagedOverlay() noexcept;

	[[nodiscard]] DMUI_Result PostNotification(
		const Registry& a_registry,
		DMUI_ClientHandle a_client,
		const DMUI_NotificationDescriptor* a_descriptor) noexcept;
	// A toast from the host itself, outside the client duration bounds.
	void PostHostNotification(
		DMUI_Severity a_severity,
		std::string_view a_title,
		std::string_view a_message,
		std::chrono::milliseconds a_duration) noexcept;
	void DrawNotifications(bool a_cursorActive) noexcept;

	// Checks the whole draw() buffer first; a_draw false stops there. May throw.
	[[nodiscard]] DMUI_Result DrawShapes(
		DMUI_ClientHandle a_client,
		std::string_view a_clientId,
		DMUI_DrawTarget a_target,
		std::span<const std::byte> a_commands,
		bool a_draw);

	inline constexpr size_t kPlotReferenceLimit{ 64 };

	// a_overlayText is drawn as passed; null for none.
	[[nodiscard]] DMUI_Result DrawAnnotatedPlot(
		DMUI_ClientHandle a_client,
		const char* a_id,
		const DMUI_PlotDescriptor& a_plot,
		std::span<const DMUI_PlotReferenceLine> a_referenceLines,
		const char* a_overlayText) noexcept;

	[[nodiscard]] DMUI_Result RequestDialog(
		DMUI_ClientHandle a_client,
		std::string_view a_clientId,
		const DMUI_DialogDescriptor* a_descriptor,
		DMUI_DialogHandle* a_dialog,
		bool a_menuVisible) noexcept;
	[[nodiscard]] DMUI_Result PollDialogEvent(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog,
		DMUI_DialogEvent* a_event,
		char* a_textBuffer,
		uint32_t a_textCapacity) noexcept;
	[[nodiscard]] DMUI_Result ResolveDialogSubmission(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog,
		uint64_t a_submissionId,
		uint32_t a_accepted,
		const char* a_error) noexcept;
	[[nodiscard]] DMUI_Result CancelDialog(
		DMUI_ClientHandle a_client,
		DMUI_DialogHandle a_dialog) noexcept;
	[[nodiscard]] DMUI_Result SubmitDialog(
		DMUI_DialogHandle a_dialog) noexcept;
	void DrawDialog(bool a_menuVisible) noexcept;
	void NotifyMenuClosed() noexcept;

	[[nodiscard]] bool HasFrameDemand() noexcept;
	// Frees the dialog when the page or observer that asked is disabled.
	void AbandonDialog(DMUI_ClientHandle a_client, DMUI_PageHandle a_page) noexcept;
	[[nodiscard]] bool HasActiveDialog() noexcept;
	[[nodiscard]] uint32_t ActiveDialogPopupId() noexcept;
}
