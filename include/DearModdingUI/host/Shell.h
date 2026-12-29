#pragma once

#include <cstdint>
#if defined(DMUI_PREVIEW)
#include <optional>
#include <string>
#include <vector>
#endif

namespace DearModdingUI
{
	enum class HostPageKind : uint32_t;
	enum class SidebarLayoutKind : uint32_t;

#if defined(DMUI_PREVIEW)
	void ConfigurePreviewHostPage(HostPageKind a_page) noexcept;
	void ConfigurePreviewContentScroll(float a_scrollY) noexcept;
	void ConfigurePreviewSidebar(
		std::optional<SidebarLayoutKind> a_layout,
		std::optional<std::vector<std::string>> a_expandedClients) noexcept;
#endif
	void DrawShell() noexcept;
	void ApplyMenuEscapeDismissal() noexcept;
}
