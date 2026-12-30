#include "HostLegacyAbi.h"

#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/presentation/Theme.h>
#include <DearModdingUI/host/Host.h>
#include <DearModdingUI/host/MenuDismissal.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/presentation/PresentationServices.h>

#include <Abi2Host.h>

#include <Windows.h>

#undef ERROR
#include <REX/REX.h>

#include <filesystem>

namespace DearModdingUI
{
	namespace
	{
		using namespace std::literals;

		void CopyLanguage(char* a_buffer, size_t a_capacity) noexcept
		{
			const auto language = Localization::Language();
			a_buffer[language.copy(a_buffer, a_capacity - 1)] = '\0';
		}

		void Log(Abi2::LogLevel a_level, const char* a_message) noexcept
		{
			switch (a_level)
			{
			case Abi2::LogLevel::kDebug: REX::DEBUG("[ABI 2] {}"sv, a_message); break;
			case Abi2::LogLevel::kInfo: REX::INFO("[ABI 2] {}"sv, a_message); break;
			case Abi2::LogLevel::kWarning: REX::WARN("[ABI 2] {}"sv, a_message); break;
			case Abi2::LogLevel::kError: REX::ERROR("[ABI 2] {}"sv, a_message); break;
			}
		}

		void ConsumeEscape() noexcept
		{
			(void)ConsumeMenuEscapeTarget(MenuEscapeTarget::kInteraction);
		}

		[[nodiscard]] Abi2::GetAPI Load() noexcept
		{
			try
			{
				HMODULE self{};
				wchar_t path[MAX_PATH]{};
				if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
							GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
						reinterpret_cast<const wchar_t*>(&Load), &self) ||
					!GetModuleFileNameW(self, path, MAX_PATH))
					return nullptr;
				// F4SE scans every DLL in its plugin folder, so this one sits below it.
				const auto file = std::filesystem::path{ path }.parent_path() /
					L"DearModdingUI" / L"DearModdingUI-ABI2.dll";
				const auto library = LoadLibraryW(file.c_str());
				if (!library)
				{
					REX::WARN("DearModdingUI: DearModdingUI-ABI2.dll did not load (error {})"sv,
						GetLastError());
					return nullptr;
				}
				return reinterpret_cast<Abi2::GetAPI>(GetProcAddress(library, Abi2::kGetAPIName));
			}
			catch (...)
			{
				return nullptr;
			}
		}

		[[nodiscard]] Abi2::GetAPI Entry() noexcept
		{
			static const auto getAPI = Load();
			return getAPI;
		}
	}

	bool LegacyHostLoaded() noexcept { return Entry() != nullptr; }

	const DMUI_HostAPI* LegacyHostAPI(uint32_t a_requested) noexcept
	{
		const auto getAPI = Entry();
		static const Abi2::HostServices services{
			.api = &HostAPI(),
			.device = &PresentationServices::Device,
			.language = &CopyLanguage,
			.log = &Log,
			.consumeEscape = &ConsumeEscape,
			.resetFocusedRow = &ControllerNavigation::ResetFocusedRow,
			.headingLook = +[](ImVec4& a_rest, ImVec4& a_hovered, float& a_minimizedFactor) noexcept {
				const auto& heading = Theme::ActiveLook().heading;
				a_rest = Theme::Resolve(heading.colorDefault);
				a_hovered = Theme::Resolve(heading.colorHovered);
				a_minimizedFactor = heading.minimizedFactor;
			}
		};
		return getAPI ? static_cast<const DMUI_HostAPI*>(getAPI(a_requested, &services)) : nullptr;
	}
}
