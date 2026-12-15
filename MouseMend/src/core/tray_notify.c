#include "tray_notify.h"

#include <shellapi.h>

TrayNotification tray_notification_classify(UINT notification)
{
	// Right click is the menu, and only the menu: opening it on a left click is
	// what made the icon feel backwards.
	if (notification == WM_CONTEXTMENU)
		return TRAY_NOTIFY_MENU;

	if (notification == NIN_SELECT)
		return TRAY_NOTIFY_SELECT;

	// Keyboard activation has no second click to wait for, and the balloon says
	// the window went to the tray - both open it immediately.
	if (notification == NIN_KEYSELECT || notification == NIN_BALLOONUSERCLICK)
		return TRAY_NOTIFY_SHOW;

	// The shell may ask just before the hover text is shown; the text is only
	// refreshed, never a window.
	if (notification == NIN_POPUPOPEN)
		return TRAY_NOTIFY_REFRESH_TIP;

	return TRAY_NOTIFY_NONE;
}

bool tray_select_is_double(uint64_t previous_tick, uint64_t now_tick, uint32_t double_click_ms)
{
	if (previous_tick == 0 || now_tick < previous_tick)
		return false;

	return (now_tick - previous_tick) <= (uint64_t)double_click_ms;
}
