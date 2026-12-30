#pragma once

#include <cstddef>
#include <cstdint>

struct ID3D11Device;
struct ImVec2;
struct ImVec4;

namespace Abi2
{
	enum class LogLevel : uint32_t
	{
		kDebug,
		kInfo,
		kWarning,
		kError
	};

	// A toolbar action: a title bar button, of which an ABI 2 mod has any number.
	inline constexpr uint32_t kToolbarAction{ 0x80000000u };

	// Lent to DearModdingUI-ABI2.dll; both ship together, so it has no version.
	struct HostServices
	{
		// The ABI 3 table, untyped because ABI 2 code uses the same type names.
		const void* api;
		ID3D11Device* (*device)() noexcept;
		void (*language)(char* a_buffer, size_t a_capacity) noexcept;
		void (*log)(LogLevel a_level, const char* a_message) noexcept;
		// Keeps Escape in the text field that asked for it.
		void (*consumeEscape)() noexcept;
		bool (*resetFocusedRow)(bool a_available, const ImVec2& a_min, const ImVec2& a_max) noexcept;
		void (*headingLook)(ImVec4& a_rest, ImVec4& a_hovered, float& a_minimizedFactor) noexcept;
	};

	// The ABI 2 host table, or null for a minor it does not serve.
	using GetAPI = const void* (*)(uint32_t a_requested, const HostServices* a_host) noexcept;
	inline constexpr char kGetAPIName[]{ "DMUI_GetAbi2API" };
}
