#pragma once

#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/navigation/SidebarComparison.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace DearModdingUIPreview
{
	// One input step of a capture; the steps run in the order given.
	struct PreviewInput
	{
		enum class Kind
		{
			kPoint,
			kClick,
			kType,
			kKey
		};

		Kind kind{};
		float x{};
		float y{};
		// What is typed, or the name of the key.
		std::string text;
	};

	struct PreviewOptions
	{
		uint32_t width{ 3840 };
		uint32_t height{ 2160 };
		uint32_t frames{ 3 };
		std::optional<std::filesystem::path> screenshot;
		std::optional<std::string> page;
		std::optional<DearModdingUI::HostPageKind> hostPage;
		std::optional<uint32_t> contentScrollY;
		std::string pageSearch;
		std::string revealRow;
		bool changedOnly{};
		std::optional<std::vector<std::string>> expandedMods;
		std::optional<DearModdingUI::SidebarLayoutKind> sidebarOverride;
		std::optional<DearModdingUI::NavigationPresentationKind>
			navigationOverride;
		std::optional<DMUI_ClientOrigin> navigationOrigin;
		bool syntheticHealth{};
		// A mod DLL built for ABI 2, loaded in place of the example.
		std::optional<std::filesystem::path> abi2Mod;
		std::optional<std::filesystem::path> backdrop;
		std::vector<std::string> pressedActions;
		std::vector<PreviewInput> inputs;
		bool menuClosed{};
		bool controllerNavigation{};
		std::optional<std::string> hotkeyState;
		std::string language;
		DearModdingUI::MCM::McmState mcmState{ true };
		bool help{};
	};

	[[nodiscard]] bool ParsePreviewOptions(
		int a_argumentCount,
		wchar_t** a_arguments,
		PreviewOptions& a_options,
		std::wstring& a_error);
	void PrintPreviewUsage();
}
