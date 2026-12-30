#include "PreviewOptions.h"

#include "Scenarios.h"

#include <DearModdingUI/navigation/Sidebar.h>

#include <Windows.h>

#include <algorithm>
#include <iostream>
#include <optional>
#include <string_view>

namespace DearModdingUIPreview
{
	using namespace DearModdingUI;

	namespace
	{
		inline constexpr uint32_t kMaximumDimension{ 16384 };
		inline constexpr uint32_t kMaximumFrames{ 10000 };

		[[nodiscard]] bool ParseUnsigned(
			std::wstring_view a_text,
			uint32_t a_maximum,
			uint32_t& a_value) noexcept
		{
			if (a_text.empty())
				return false;
			uint64_t result{};
			for (const auto character : a_text)
			{
				if (character < L'0' || character > L'9')
					return false;
				result = result * 10u +
					static_cast<uint64_t>(character - L'0');
				if (result > a_maximum)
					return false;
			}
			if (result == 0)
				return false;
			a_value = static_cast<uint32_t>(result);
			return true;
		}

		[[nodiscard]] bool ParseNonNegative(
			std::wstring_view a_text,
			uint32_t a_maximum,
			uint32_t& a_value) noexcept
		{
			if (a_text.empty())
				return false;
			uint64_t result{};
			for (const auto character : a_text)
			{
				if (character < L'0' || character > L'9')
					return false;
				result = result * 10u +
					static_cast<uint64_t>(character - L'0');
				if (result > a_maximum)
					return false;
			}
			a_value = static_cast<uint32_t>(result);
			return true;
		}

		[[nodiscard]] std::optional<std::string> WideToUtf8(
			std::wstring_view a_text)
		{
			if (a_text.empty())
				return std::string{};
			const auto length = WideCharToMultiByte(
				CP_UTF8,
				WC_ERR_INVALID_CHARS,
				a_text.data(),
				static_cast<int>(a_text.size()),
				nullptr,
				0,
				nullptr,
				nullptr);
			if (length <= 0)
				return std::nullopt;
			std::string result(static_cast<size_t>(length), '\0');
			if (WideCharToMultiByte(
					CP_UTF8,
					WC_ERR_INVALID_CHARS,
					a_text.data(),
					static_cast<int>(a_text.size()),
					result.data(),
					length,
					nullptr,
					nullptr) != length)
				return std::nullopt;
			return result;
		}
	}

	void PrintPreviewUsage()
	{
		std::wcout
			<< L"Usage: dmui-preview [options]\n"
			<< L"  --screenshot <path.png>  Capture a PNG and exit\n"
			<< L"  --frames <n>             Frames before capture (default 3)\n"
			<< L"  --width <n>              Backbuffer width (default 3840)\n"
			<< L"  --height <n>             Backbuffer height (default 2160)\n"
			<< L"  --page <client-id/page-id>  Open a registered settings page\n"
			<< L"  --host-page <home|health|settings|changelog>  Open a host page\n"
			<< L"  --scroll-y <pixels>      Scroll the page content before capture\n"
			<< L"  --page-search <text>     Filter the page's rows by text\n"
			<< L"  --changed-only           Show only the page's changed rows\n"
			<< L"  --reveal <row-id>        Reveal one row of the page\n"
			<< L"  --sidebar <tree|twopane|drilldown|iconrail>  Select the sidebar layout\n"
			<< L"  --navigation-stress      Add many mods and long names to the sidebar\n"
			<< L"  --menu-closed            Show only overlays and notifications\n"
			<< L"  --backdrop <image>       Show a game screenshot behind the menu\n"
			<< L"  --abi2-mod <dll>         Load an ABI 2 mod in place of the example\n"
			<< L"  --press-action <id>      Press an action on frame 5; repeat for more\n"
			<< L"  --point <x,y>            Move the pointer, 10 frames per step\n"
			<< L"  --click <x,y>            Move the pointer and click\n"
			<< L"  --type <text>            Type into the focused field\n"
			<< L"  --key <name>             Press an ImGui key, such as Escape\n"
			<< L"  --health-scenario <synthetic>  Add labeled synthetic Health states\n"
			<< L"  --expand <client-id>      Expand a tree mod or enter a drill-down mod\n"
			<< L"  --collapse-all            Collapse the tree or show the drill-down root\n"
			<< L"  --controller-navigation   Start with controller focus and hints\n"
			<< L"  --hotkey-state <capture|conflict>  Exercise controller binding UI\n"
			<< L"  --mcm-state <ready|no-save>  Availability of bridged MCM mods\n"
			<< L"  --language <code>        Load <code> translation files\n"
			<< L"  --help                   Show this help\n";
	}

	bool ParsePreviewOptions(
		int a_argumentCount,
		wchar_t** a_arguments,
		PreviewOptions& a_options,
		std::wstring& a_error)
	{
		for (int index = 1; index < a_argumentCount; ++index)
		{
			const std::wstring_view argument{ a_arguments[index] };
			if (argument == L"--help")
			{
				a_options.help = true;
				continue;
			}
			if (argument == L"--controller-navigation")
			{
				a_options.controllerNavigation = true;
				continue;
			}
			if (argument == L"--menu-closed")
			{
				a_options.menuClosed = true;
				continue;
			}
			if (argument == L"--navigation-stress")
			{
				a_options.navigationStress = true;
				continue;
			}
			if (argument == L"--changed-only")
			{
				a_options.changedOnly = true;
				continue;
			}
			if (argument == L"--collapse-all")
			{
				a_options.expandedMods.emplace();
				continue;
			}
			if (index + 1 >= a_argumentCount)
			{
				a_error = L"Missing value for " + std::wstring{ argument } + L".";
				return false;
			}
			const std::wstring_view value{ a_arguments[++index] };
			if (argument == L"--screenshot")
			{
				if (value.empty())
				{
					a_error = L"Screenshot path cannot be empty.";
					return false;
				}
				a_options.screenshot = std::filesystem::path{ value };
			}
			else if (argument == L"--frames")
			{
				if (!ParseUnsigned(value, kMaximumFrames, a_options.frames))
				{
					a_error = L"Frame count must be between 1 and 10000.";
					return false;
				}
			}
			else if (argument == L"--width")
			{
				if (!ParseUnsigned(value, kMaximumDimension, a_options.width))
				{
					a_error = L"Width must be between 1 and 16384.";
					return false;
				}
			}
			else if (argument == L"--height")
			{
				if (!ParseUnsigned(value, kMaximumDimension, a_options.height))
				{
					a_error = L"Height must be between 1 and 16384.";
					return false;
				}
			}
			else if (argument == L"--page")
			{
				const auto page = WideToUtf8(value);
				if (!page)
				{
					a_error = L"Page selector is not valid UTF-8.";
					return false;
				}
				const auto separator = page->find('/');
				if (separator == std::string::npos ||
					separator == 0 ||
					separator + 1 == page->size())
				{
					a_error = L"Page selector must be <client-id>/<page-id>.";
					return false;
				}
				a_options.page = *page;
			}
			else if (argument == L"--language")
			{
				const auto language = WideToUtf8(value);
				if (!language || language->empty())
				{
					a_error = L"Language must be a nonempty code such as ru.";
					return false;
				}
				a_options.language = *language;
			}
			else if (argument == L"--host-page")
			{
				const auto page = WideToUtf8(value);
				if (!page)
				{
					a_error = L"Host page selector is not valid UTF-8.";
					return false;
				}
				if (*page == "home")
					a_options.hostPage = HostPageKind::kHome;
				else if (*page == "health")
					a_options.hostPage = HostPageKind::kHealth;
				else if (*page == "settings")
					a_options.hostPage = HostPageKind::kSettings;
				else if (*page == "changelog")
					a_options.hostPage = HostPageKind::kChangelog;
				else
				{
					a_error = L"Host page must be home, health, settings, or changelog.";
					return false;
				}
			}
			else if (argument == L"--page-search" || argument == L"--reveal")
			{
				const auto text = WideToUtf8(value);
				if (!text || text->empty())
				{
					a_error = L"The page search and the row to reveal must be nonempty UTF-8.";
					return false;
				}
				(argument == L"--reveal" ? a_options.revealRow : a_options.pageSearch) = *text;
			}
			else if (argument == L"--scroll-y")
			{
				uint32_t scrollY{};
				if (!ParseNonNegative(
						value,
						kMaximumDimension * 16u,
						scrollY))
				{
					a_error =
						L"Content scroll must be between 0 and 262144 pixels.";
					return false;
				}
				a_options.contentScrollY = scrollY;
			}
			else if (argument == L"--sidebar")
			{
				const auto name = WideToUtf8(value);
				const auto layout = name ?
					ParseSidebarLayout(*name) :
					std::nullopt;
				if (!layout)
				{
					a_error =
						L"Sidebar layout must be tree, twopane, drilldown, or iconrail.";
					return false;
				}
				a_options.sidebarOverride = *layout;
			}
			else if (argument == L"--hotkey-state")
			{
				if (value != L"capture" && value != L"conflict")
				{
					a_error = L"Hotkey state must be capture or conflict.";
					return false;
				}
				a_options.hotkeyState = *WideToUtf8(value);
			}
			else if (argument == L"--mcm-state")
			{
				if (value != L"ready" && value != L"no-save")
				{
					a_error = L"MCM state must be ready or no-save.";
					return false;
				}
				a_options.mcmState = { value == L"ready" };
			}
			else if (argument == L"--backdrop")
				a_options.backdrop = std::filesystem::absolute(value);
			else if (argument == L"--abi2-mod")
				a_options.abi2Mod = std::filesystem::absolute(value);
			else if (argument == L"--press-action")
				a_options.pressedActions.push_back(*WideToUtf8(value));
			else if (argument == L"--point" || argument == L"--click")
			{
				PreviewInput input{ argument == L"--click" ?
					PreviewInput::Kind::kClick : PreviewInput::Kind::kPoint };
				if (swscanf_s(value.data(), L"%f,%f", &input.x, &input.y) != 2)
				{
					a_error = L"A pointer position must be x,y.";
					return false;
				}
				a_options.inputs.push_back(std::move(input));
			}
			else if (argument == L"--type" || argument == L"--key")
				a_options.inputs.push_back({
					.kind = argument == L"--type" ?
						PreviewInput::Kind::kType : PreviewInput::Kind::kKey,
					.text = WideToUtf8(value).value_or(std::string{}) });
			else if (argument == L"--health-scenario")
			{
				if (value != L"synthetic")
				{
					a_error = L"Health scenario must be synthetic.";
					return false;
				}
				a_options.syntheticHealth = true;
			}
			else if (argument == L"--expand")
			{
				const auto client = WideToUtf8(value);
				if (!client || client->empty())
				{
					a_error = L"Expanded mod ID is not valid UTF-8.";
					return false;
				}
				if (!a_options.expandedMods)
					a_options.expandedMods.emplace();
				a_options.expandedMods->push_back(*client);
			}
			else
			{
				a_error = L"Unknown option " + std::wstring{ argument } + L".";
				return false;
			}
		}
		if (a_options.hotkeyState && (!a_options.screenshot ||
			a_options.hostPage != HostPageKind::kSettings))
		{
			a_error = L"--hotkey-state requires --screenshot and --host-page settings.";
			return false;
		}
		if (!a_options.screenshot &&
			(!a_options.inputs.empty() || !a_options.pressedActions.empty()))
		{
			a_error = L"--point, --click, --type, --key, and --press-action require --screenshot.";
			return false;
		}
		// The last step needs its own frames, and one more to show its effect.
		if (!a_options.inputs.empty())
			a_options.frames = (std::max)(a_options.frames,
				static_cast<uint32_t>(a_options.inputs.size() + 1) * Scenarios::kFramesPerInput);
		if (!a_options.pressedActions.empty())
			a_options.frames = (std::max)(a_options.frames, Scenarios::kActionFrame + 3);
		if (a_options.hotkeyState == "capture")
		{
			a_options.controllerNavigation = true;
			a_options.frames = (std::max)(a_options.frames, Scenarios::kHotkeyInputFrames + 2);
		}
		return true;
	}
}
