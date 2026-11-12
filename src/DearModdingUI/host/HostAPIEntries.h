#pragma once

#include <DearModdingUI/API.h>

#include <type_traits>

namespace DearModdingUI::HostAPIInternal
{
	using std::remove_pointer_t;

	// Derive declarations from the public entries so adapter signatures cannot drift.
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::registerClient)> ApiRegisterClient;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::registerCategory)> ApiRegisterCategory;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::registerPage)> ApiRegisterPage;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::getState)> ApiGetState;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::selectPage)> ApiSelectPage;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::setFrameDemand)> ApiSetFrameDemand;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::registerFrameObserver)> ApiRegisterFrameObserver;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::registerPageActivityObserver)> ApiRegisterPageActivityObserver;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::declareFields)> ApiDeclareFields;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::revealField)> ApiRevealField;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::registerAction)> ApiRegisterAction;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::unregisterAction)> ApiUnregisterAction;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::setActionEnabled)> ApiSetActionEnabled;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::getActionBinding)> ApiGetActionBinding;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::setStatus)> ApiSetStatus;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::postNotification)> ApiPostNotification;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::reportDiagnostic)> ApiReportDiagnostic;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::requestDialog)> ApiRequestDialog;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::pollDialogEvent)> ApiPollDialogEvent;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::resolveDialogSubmission)> ApiResolveDialogSubmission;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::cancelDialog)> ApiCancelDialog;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::createImage)> ApiCreateImage;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::updateImage)> ApiUpdateImage;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::releaseImage)> ApiReleaseImage;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::getImageInfo)> ApiGetImageInfo;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::configureOverlay)> ApiConfigureOverlay;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::resetOverlay)> ApiResetOverlay;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::setOverlayFocus)> ApiSetOverlayFocus;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::getOverlayInfo)> ApiGetOverlayInfo;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::resolveText)> ApiResolveText;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::resolveIconGlyph)> ApiResolveIconGlyph;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::openExternal)> ApiOpenExternal;
	[[nodiscard]] remove_pointer_t<decltype(DMUI_HostAPI::attachSwapChain)> ApiAttachSwapChain;
}
