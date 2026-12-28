#include "Platform2.h"

#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <Platform/rendering/PlatformImGui.h>
#include <REX/REX.h>

#include <d3d11.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

namespace Abi2
{
	namespace
	{
		HostServices s_host{};
	}

	void SetHost(const HostServices& a_host) noexcept { s_host = a_host; }
	const HostServices& Host() noexcept { return s_host; }

	void Log(LogLevel a_level, const std::string& a_message) noexcept
	{
		s_host.log(a_level, a_message.c_str());
	}
}

// Stands in for the 0.2 platform and input files: the ABI 3 host owns the game.
namespace DearModdingUI
{
	bool ConsumeMenuEscapeTarget(MenuEscapeTarget) noexcept
	{
		Abi2::Host().consumeEscape();
		return true;
	}

	void ResetMenuEscapeRequest() noexcept {}
	bool DismissCapturedMenuDialog() noexcept { return false; }

	namespace ControllerNavigation
	{
		void FocusSelectedItem(bool) noexcept {}

		bool ResetFocusedRow(bool a_available, const ImVec2& a_min, const ImVec2& a_max) noexcept
		{
			return Abi2::Host().resetFocusedRow(a_available, a_min, a_max);
		}
	}

	namespace PlatformImGui
	{
		bool QueryVideoMemory(uint64_t& a_used, uint64_t& a_budget) noexcept
		{
			using Microsoft::WRL::ComPtr;
			a_used = 0;
			a_budget = 0;
			auto* device = Abi2::Host().device();
			ComPtr<IDXGIDevice> dxgi;
			ComPtr<IDXGIAdapter> adapter;
			ComPtr<IDXGIAdapter3> adapter3;
			DXGI_QUERY_VIDEO_MEMORY_INFO info{};
			if (!device || FAILED(device->QueryInterface(dxgi.GetAddressOf())) ||
				FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter.As(&adapter3)) ||
				FAILED(adapter3->QueryVideoMemoryInfo(
					0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)))
				return false;
			a_used = info.CurrentUsage;
			a_budget = info.Budget;
			return true;
		}
	}
}
