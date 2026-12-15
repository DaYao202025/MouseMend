#pragma once

#include <windows.h>

// The system DPI, for the few places that draw or place things in pixels.
//
// Dialogs written in dialog units already scale themselves; what does not are the
// numbers a control's own paint code uses, and the sizes a window is created with.
// Those must be multiplied by dpi/96 or they stay at their 96 dpi size while
// everything around them grows - a chart occupying the top two thirds of its box, an
// input box smaller than the dialog inside it.
//
// The manifest asks for PerMonitorV2 (see MouseMend.manifest), so a window can sit
// on a monitor whose DPI differs from the value below. Anything created per window
// - a font, a measurement taken inside a dialog - must use ui_dpi_window() instead;
// this value is only the process-wide fallback.
int ui_dpi(void);

// The DPI of the monitor the window is on, read with GetDpiForWindow.
//
// Falls back to ui_dpi() where that export is missing (before Windows 10 1607) or
// when the window is not valid. The lookup is dynamic on purpose: the program still
// runs on systems that ignore the manifest's PerMonitorV2 request.
int ui_dpi_window(HWND window);

// Scale a 96 dpi pixel value to the current DPI.
int ui_dpi_scale(int pixels);
