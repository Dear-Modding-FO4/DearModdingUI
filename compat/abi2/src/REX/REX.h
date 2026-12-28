#pragma once

#include <Abi2Host.h>

#include <format>
#include <string>

#undef ERROR

// The 0.2 host logs through REX; here each line goes to the ABI 3 host's log.
namespace Abi2
{
	void Log(LogLevel a_level, const std::string& a_message) noexcept;

	template <class... Args>
	void Log(LogLevel a_level, std::format_string<Args...> a_format, Args&&... a_args) noexcept
	{
		try
		{
			Log(a_level, std::format(a_format, std::forward<Args>(a_args)...));
		}
		catch (...)
		{
		}
	}
}

namespace REX
{
	template <class... Args>
	void DEBUG(std::format_string<Args...> a_format, Args&&... a_args) noexcept
	{
		Abi2::Log(Abi2::LogLevel::kDebug, a_format, std::forward<Args>(a_args)...);
	}

	template <class... Args>
	void INFO(std::format_string<Args...> a_format, Args&&... a_args) noexcept
	{
		Abi2::Log(Abi2::LogLevel::kInfo, a_format, std::forward<Args>(a_args)...);
	}

	template <class... Args>
	void WARN(std::format_string<Args...> a_format, Args&&... a_args) noexcept
	{
		Abi2::Log(Abi2::LogLevel::kWarning, a_format, std::forward<Args>(a_args)...);
	}

	template <class... Args>
	void ERROR(std::format_string<Args...> a_format, Args&&... a_args) noexcept
	{
		Abi2::Log(Abi2::LogLevel::kError, a_format, std::forward<Args>(a_args)...);
	}
}
