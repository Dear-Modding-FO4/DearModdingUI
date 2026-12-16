#pragma once

#include <Windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <stdexcept>

namespace DearModdingUI::Media
{
	struct GdiSession
	{
		ULONG_PTR token{};
		GdiSession()
		{
			Gdiplus::GdiplusStartupInput options;
			if (Gdiplus::GdiplusStartup(&token, &options, nullptr) != Gdiplus::Ok)
				throw std::runtime_error("GDI+ unavailable");
		}
		GdiSession(const GdiSession&) = delete;
		GdiSession& operator=(const GdiSession&) = delete;
		~GdiSession() { Gdiplus::GdiplusShutdown(token); }
	};
}
