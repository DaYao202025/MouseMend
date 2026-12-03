#include "ui_dpi.h"

#include <windows.h>

// Cached on first use. The process is system DPI aware, so this cannot change while
// it runs; a window straddling two monitor DPIs is a per-monitor concern and this
// program deliberately is not one (see the manifest).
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
