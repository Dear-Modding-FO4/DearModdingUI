#pragma once

#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/navigation/Sidebar.h>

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
		// Unset is 4K in a picture, and the last size in a window.
		std::optional<uint32_t> width;
		std::optional<uint32_t> height;
		uint32_t frames{ 90 };
		std::optional<std::filesystem::path> screenshot;
		std::optional<std::string> page;
		std::optional<DearModdingUI::HostPageKind> hostPage;
		std::optional<uint32_t> contentScrollY;
		std::string pageSearch;
		std::string revealRow;
		bool changedOnly{};
		std::optional<std::vector<std::string>> expandedMods;
		std::optional<DearModdingUI::SidebarLayoutKind> sidebarOverride;
		bool navigationStress{};
		bool syntheticHealth{};
		// A DLL with one mod's menu, shown in place of the examples.
		std::optional<std::filesystem::path> menu;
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
