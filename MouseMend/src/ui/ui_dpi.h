#pragma once

// The system DPI, for the few places that draw or place things in pixels.
//
// Dialogs written in dialog units already scale themselves; what does not are the
// numbers a control's own paint code uses, and the sizes a window is created with.
// Those must be multiplied by dpi/96 or they stay at their 96 dpi size while
// everything around them grows - a chart occupying the top two thirds of its box, an
// input box smaller than the dialog inside it.
//
// The program is system DPI aware (see MouseMend.manifest), so this value is fixed
// for the lifetime of the process: it is read once and cached, and changing the
// display scaling requires a restart - which is also what Windows does to a system
// aware application.
int ui_dpi(void);

// Scale a 96 dpi pixel value to the current DPI.
int ui_dpi_scale(int pixels);
