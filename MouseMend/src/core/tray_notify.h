#pragma once

#include <windows.h>
#include <stdbool.h>
#include <stdint.h>

// What the shell asked for when it notified the tray icon.
//
// The window procedure used to decide this with five chained ifs inside
// WM_NOTIFYICON - code that runs only when a human actually clicks the icon, so
// it was the part of the tray a test could never reach. Moving the mapping here
// also makes the "two clicks form a double click" rule visible instead of buried.
typedef enum
{
	TRAY_NOTIFY_NONE = 0,	 // unknown, or a notification this program ignores
	TRAY_NOTIFY_MENU,		 // right click: show the context menu
	TRAY_NOTIFY_SELECT,		 // left click: only the second of a pair opens a window
	TRAY_NOTIFY_SHOW,		 // keyboard activation or balloon click: open now
	TRAY_NOTIFY_REFRESH_TIP	 // the shell is about to show the hover text
} TrayNotification;

TrayNotification tray_notification_classify(UINT notification);

// Is this the second click of a double click?
//
// previous_tick == 0 means "no earlier click". A clock that went backwards
// reports false rather than treating the wrap-around as an infinite gap - the
// cost of a missed double click is one more click, the cost of a false one is a
// window opening on its own.
bool tray_select_is_double(uint64_t previous_tick, uint64_t now_tick, uint32_t double_click_ms);
