#include "tray_icon.h"
#include "language.h"
#include "../../menu_ids.h"
#include "../../resource.h"
#include <shellapi.h>
#include <strsafe.h>
#include <commctrl.h>

// The shared sizes must match the shell structure
typedef char tray_tooltip_size_check[(ARRAYSIZE(((NOTIFYICONDATA *)0)->szTip) == TRAY_TOOLTIP_MAX_CHARS) ? 1 : -1];
typedef char tray_balloon_size_check[(ARRAYSIZE(((NOTIFYICONDATA *)0)->szInfo) == TRAY_BALLOON_MAX_CHARS) ? 1 : -1];

// One retry chain is enough: the application owns a single tray icon, and the
// chain stays bound to the manager it was started for.
static UINT_PTR s_version_timer;
static TrayIconManager *s_version_manager;
static int s_version_retries;

static void version_retry_stop(void);

// Initialize tray icon manager
bool tray_icon_init(TrayIconManager *manager, HWND hwnd, HINSTANCE hInstance, int icon_id)
{
	if (!manager || !hwnd)
		return false;

	manager->hwnd = hwnd;
	manager->hInstance = hInstance;
	manager->icon_id = icon_id;
	manager->added = false;

	// Initialize NOTIFYICONDATA
	memset(&manager->notify_data, 0, sizeof(NOTIFYICONDATA));
	manager->notify_data.cbSize = sizeof(NOTIFYICONDATA);
	manager->notify_data.hWnd = hwnd;
	manager->notify_data.uID = (UINT)icon_id;
	manager->notify_data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
	manager->notify_data.uCallbackMessage = WM_NOTIFYICON;
	manager->notify_data.uVersion = NOTIFYICON_VERSION_4;

	// Load icon
	if (FAILED(LoadIconMetric(hInstance, MAKEINTRESOURCE(icon_id), LIM_SMALL, &manager->notify_data.hIcon)))
	{
		return false;
	}

	// Register taskbar created message (sent after an Explorer restart)
	manager->taskbar_created_msg = RegisterWindowMessage(L"TaskbarCreated");

	return true;
}

// Add icon to system tray
bool tray_icon_add(TrayIconManager *manager)
{
	if (!manager)
		return false;

	if (!manager->notify_data.hIcon)
		return false;

	if (!Shell_NotifyIcon(NIM_ADD, &manager->notify_data))
		return false;

	manager->added = true;

	// NOTIFYICON_VERSION_4 is only honoured through NIM_SETVERSION, and that call
	// only takes effect once the shell has registered the icon. Issued straight
	// after NIM_ADD it can fail - most reliably while Explorer is rebuilding the
	// notification area after a scaling change, which is exactly when the icon is
	// being restored. A failed version leaves the icon alive but speaking the old
	// protocol: the callback carries an icon id instead of cursor coordinates and
	// the menu lands near the screen corner. Hence the retry: the failure is a
	// race with the shell, not a missing capability.
	(void)tray_icon_reassert_version(manager);
	return true;
}

// Remove icon from system tray
void tray_icon_remove(TrayIconManager *manager)
{
	if (!manager)
		return;

	// A pending version retry would outlive the icon it was started for.
	version_retry_stop();

	if (manager->added)
	{
		Shell_NotifyIcon(NIM_DELETE, &manager->notify_data);
		manager->added = false;
	}

	if (manager->notify_data.hIcon)
	{
		DestroyIcon(manager->notify_data.hIcon);
		manager->notify_data.hIcon = NULL;
	}
}

// Stop a pending version retry. Called when the chain finishes and before the
// icon it points at is destroyed.
static void version_retry_stop(void)
{
	if (s_version_timer)
	{
		KillTimer(NULL, s_version_timer);
		s_version_timer = 0;
	}

	s_version_manager = NULL;
	s_version_retries = 0;
}

// NIM_SETVERSION answers FALSE while Explorer is rebuilding the notification
// area. That rebuild is transient, so the answer is worth asking again; a timer
// keeps the attempts off the path that is handling the broadcast.
static VOID CALLBACK version_retry_proc(HWND hwnd, UINT message, UINT_PTR timer_id, DWORD ticks)
{
	(void)hwnd;
	(void)message;
	(void)timer_id;
	(void)ticks;

	if (!s_version_manager)
	{
		version_retry_stop();
		return;
	}

	const bool versioned = Shell_NotifyIcon(NIM_SETVERSION, &s_version_manager->notify_data) != 0;

	if (versioned || --s_version_retries <= 0)
		version_retry_stop();
}

// Re-assert NOTIFYICON_VERSION_4 without touching the registration.
// A scaling change makes Explorer rebuild the notification area, and during that
// window both NIM_SETVERSION and a fresh NIM_ADD answer FALSE. Deleting the icon
// only widens the race, so the version is renegotiated in place and retried.
bool tray_icon_reassert_version(TrayIconManager *manager)
{
	if (!manager || !manager->added)
		return false;

	if (Shell_NotifyIcon(NIM_SETVERSION, &manager->notify_data))
	{
		// An earlier attempt may still be waiting; its work is now done.
		if (s_version_timer && s_version_manager == manager)
			version_retry_stop();

		return true;
	}

	// One chain is enough: a second call while it runs only repeats the immediate
	// attempt, which is harmless but would not make the shell answer sooner.
	if (!s_version_timer)
	{
		s_version_manager = manager;
		s_version_retries = 4;
		s_version_timer = SetTimer(NULL, 0, 400, version_retry_proc);

		if (!s_version_timer)
			s_version_manager = NULL;
	}

	return false;
}

// The icon handle is reloaded when missing, otherwise the tray icon would stay
// blank after every Explorer restart.
bool tray_icon_restore(TrayIconManager *manager)
{
	if (!manager)
		return false;

	if (manager->added)
	{
		Shell_NotifyIcon(NIM_DELETE, &manager->notify_data);
		manager->added = false;
	}

	if (!manager->notify_data.hIcon)
	{
		if (FAILED(LoadIconMetric(manager->hInstance, MAKEINTRESOURCE(manager->icon_id), LIM_SMALL, &manager->notify_data.hIcon)))
			return false;
	}

	const bool added = tray_icon_add(manager);

	return added;
}

// Update tooltip text
bool tray_icon_set_tooltip(TrayIconManager *manager, const wchar_t *tooltip)
{
	if (!manager || !tooltip)
		return false;

	StringCchCopy(manager->notify_data.szTip, ARRAYSIZE(manager->notify_data.szTip), tooltip);

	if (manager->added)
		return Shell_NotifyIcon(NIM_MODIFY, &manager->notify_data) != 0;

	return true;
}

// Show a balloon notification
// The sizes passed to StringCchCopy are character counts taken from the struct, so
// an overlong title or text is truncated instead of overflowing the buffers.
bool tray_icon_show_balloon(TrayIconManager *manager, const wchar_t *title, const wchar_t *text, DWORD info_flags)
{
	if (!manager || !text)
		return false;

	// A balloon needs a live icon in the tray
	if (!manager->added)
		return false;

	StringCchCopy(manager->notify_data.szInfoTitle, ARRAYSIZE(manager->notify_data.szInfoTitle), title ? title : L"");
	StringCchCopy(manager->notify_data.szInfo, ARRAYSIZE(manager->notify_data.szInfo), text);
	manager->notify_data.dwInfoFlags = info_flags;
	manager->notify_data.uTimeout = 5000;
	manager->notify_data.uFlags |= NIF_INFO;

	bool shown = Shell_NotifyIcon(NIM_MODIFY, &manager->notify_data) != 0;

	// Do not repeat the balloon on every later NIM_MODIFY call
	manager->notify_data.uFlags &= ~NIF_INFO;

	return shown;
}
