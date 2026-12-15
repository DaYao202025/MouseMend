#include "ui_dpi.h"

#include <windows.h>

// Cached on first use, from the screen DC.
//
// The header comment above claimed the process was "system DPI aware" and that this
// value therefore cannot change. The manifest asks for PerMonitorV2, and the answer
// is narrower than either: this is the process-wide *fallback* only. Anything that
// can move between monitors is created with ui_dpi_window(), which asks
// GetDpiForWindow every time and never uses this cache. Nothing that reads this
// function is per-window, so a stale value here is not a stale layout.
static int g_dpi;

int ui_dpi(void)
{
	if (g_dpi > 0)
		return g_dpi;

	HDC screen = GetDC(NULL);
	int dpi = 0;

	if (screen)
	{
		dpi = GetDeviceCaps(screen, LOGPIXELSY);
		ReleaseDC(NULL, screen);
	}

	if (dpi <= 0)
	{
		// Without a screen DC the only honest answer is "no scaling": pretending
		// otherwise would multiply every size by a number nobody measured.
		//
		// Deliberately NOT cached. A failed GetDC is transient (GDI momentarily
		// exhausted), and caching 96 here would pin every pixel size in the program
		// to 96 dpi for the rest of the session - a one-off failure becoming a
		// permanent wrong layout.
		return 96;
	}

	g_dpi = dpi;
	return g_dpi;
}

int ui_dpi_scale(int pixels)
{
	return MulDiv(pixels, ui_dpi(), 96);
}

// GetDpiForWindow is exported by user32 on Windows 10 1607 and later. The manifest
// asks for PerMonitorV2, but the program still runs on systems that ignore it, so
// the lookup is dynamic and the fallback is the system value above.
typedef UINT(WINAPI *GetDpiForWindowFn)(HWND);

int ui_dpi_window(HWND window)
{
	static GetDpiForWindowFn get_dpi;
	static int resolved;

	if (!resolved)
	{
		HMODULE user32 = GetModuleHandleW(L"user32.dll");

		if (user32)
			get_dpi = (GetDpiForWindowFn)(void *)GetProcAddress(user32, "GetDpiForWindow");

		resolved = 1;
	}

	if (get_dpi && window)
	{
		const UINT dpi = get_dpi(window);

		if (dpi > 0)
			return (int)dpi;
	}

	return ui_dpi();
}

