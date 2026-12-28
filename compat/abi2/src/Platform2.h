#pragma once

#include <Abi2Host.h>

namespace Abi2
{
	void SetHost(const HostServices& a_host) noexcept;
	[[nodiscard]] const HostServices& Host() noexcept;
}
