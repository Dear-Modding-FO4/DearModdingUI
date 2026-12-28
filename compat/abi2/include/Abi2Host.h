#pragma once

#include <cstddef>
#include <cstdint>

struct ID3D11Device;
struct ImVec2;

namespace Abi2
{
	enum class LogLevel : uint32_t
	{
		kDebug,
		kInfo,
		kWarning,
		kError
	};

	// What DearModdingUI.dll lends DearModdingUI-ABI2.dll. They ship as one
	// package, so this struct carries no version.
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
	};

	// The ABI 2 host table, or null for a minor it does not serve.
	using GetAPI = const void* (*)(uint32_t a_requested, const HostServices* a_host) noexcept;
	inline constexpr char kGetAPIName[]{ "DMUI_GetAbi2API" };
}
