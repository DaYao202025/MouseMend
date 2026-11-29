#include "settings_shell.h"

#include "about_window.h"
#include "language.h"
#include "../../menu_ids.h"
#include "../../resource.h"
#include <commctrl.h>
#include <strsafe.h>

// The pages, in tab order. Adding one is one line plus a dialog resource.
const SettingsPage SETTINGS_PAGES[SETTINGS_PAGE_COUNT] = {
	{IDD_PAGE_GENERAL, STR_SETTINGS_TAB_GENERAL, page_general_create, page_general_load},
};

static SettingsShell *get_shell(HWND hDlg)
{
	return (SettingsShell *)GetWindowLongPtrW(hDlg, GWLP_USERDATA);
}

// Put the page inside the tab control's display area.
//
// TabCtrl_AdjustRect is the only correct way to do this: the display rectangle
// depends on the number of rows of tabs, which depends on the width - so a
// hard-coded inset would be wrong the moment a seventh page is added.
static void layout_page(SettingsShell *shell)
{
	if (!shell || !shell->hwnd || !shell->page)
		return;

	HWND tab = GetDlgItem(shell->hwnd, IDC_SETTINGS_TAB);
	if (!tab)
		return;

	RECT rc;
	GetClientRect(tab, &rc);
	TabCtrl_AdjustRect(tab, FALSE, &rc);

	// The tab's client rect is in the tab's coordinates; the page is a sibling
	POINT origin = {rc.left, rc.top};
	ClientToScreen(tab, &origin);
	ScreenToClient(shell->hwnd, &origin);

	MoveWindow(shell->page, origin.x, origin.y, rc.right - rc.left, rc.bottom - rc.top, TRUE);
}

// One mirror, reused, not one per call.
//
// SettingsMirror is about 70 KB (the snapshot carries a bounded event list), which
// is far too much for a stack that lives on the UI thread that also owns the mouse
// hook - the analyzer says so, and it is right. There is exactly one settings
// window, created and refreshed on one thread, so one instance is not a compromise.
static SettingsMirror g_mirror;

static void load_page(SettingsShell *shell)
{
	if (!shell || !shell->ready || !shell->page)
		return;

	if (shell->collect)
	{
		ZeroMemory(&g_mirror, sizeof(g_mirror));
		shell->collect(&g_mirror, shell->collect_user);

		SETTINGS_PAGES[shell->page_index].load(shell->page, &g_mirror);
	}
}

void settings_shell_refresh(SettingsShell *shell)
{
	if (!shell)
		return;

	load_page(shell);
}

static void create_page(SettingsShell *shell)
{
	if (!shell || shell->page)
		return;

	const SettingsPage *page = &SETTINGS_PAGES[shell->page_index];

	// Parented to the shell rather than to the tab control on purpose: a child
	// dialog sends WM_COMMAND to its parent, and the tab control would swallow it.
	// As a sibling that is created after the tab it also draws on top, which is
	// what makes the display area look like a page.
	shell->page = page->create(shell->instance, shell->hwnd, shell->owner);
	layout_page(shell);
}

static void close_shell(SettingsShell *shell)
{
	if (shell && shell->hwnd)
		DestroyWindow(shell->hwnd);
}

static INT_PTR CALLBACK shell_proc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
	SettingsShell *shell = get_shell(hDlg);

	switch (message)
	{
	case WM_INITDIALOG:
	{
		shell = (SettingsShell *)lParam;
		SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)shell);

		shell->hwnd = hDlg;
		SetWindowTextW(hDlg, lang_str(STR_SETTINGS_WINDOW_TITLE));

		HWND tab = GetDlgItem(hDlg, IDC_SETTINGS_TAB);
		if (tab)
		{
			TCITEMW item;
			ZeroMemory(&item, sizeof(item));
			item.mask = TCIF_TEXT;

			for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
			{
				item.pszText = (LPWSTR)lang_str((LangStringId)SETTINGS_PAGES[i].tab_string);
				TabCtrl_InsertItem(tab, i, &item);
			}
		}

		SetDlgItemTextW(hDlg, IDC_SETTINGS_ABOUT, lang_str(STR_SETTINGS_ABOUT));
		SetDlgItemTextW(hDlg, IDC_SETTINGS_CLOSE, lang_str(STR_SETTINGS_CLOSE));

		shell->ready = true;
		create_page(shell);
		load_page(shell);
		return TRUE;
	}

	case WM_SIZE:
		layout_page(shell);
		return TRUE;

	case WM_NOTIFY:
	{
		const NMHDR *header = (const NMHDR *)lParam;

		if (header && header->idFrom == IDC_SETTINGS_TAB && header->code == TCN_SELCHANGE)
		{
			int selected = TabCtrl_GetCurSel(header->hwndFrom);

			if (selected >= 0 && selected < SETTINGS_PAGE_COUNT && shell &&
				selected != shell->page_index)
			{
				shell->page_index = selected;

				if (shell->page)
				{
					DestroyWindow(shell->page);
					shell->page = NULL;
				}

				create_page(shell);
				load_page(shell);
			}

			return TRUE;
		}

		return FALSE;
	}

	case WM_COMMAND:
	{
		const int id = LOWORD(wParam);

		if (id == IDC_SETTINGS_CLOSE || id == IDCANCEL)
		{
			close_shell(shell);
			return TRUE;
		}

		if (id == IDC_SETTINGS_ABOUT)
		{
			// Owned by THIS window, not forwarded to the main window.
			//
			// Forwarding it made the About dialog a sibling of the settings window
			// (both owned by the check-up window), and siblings have no fixed order:
			// clicking the settings window pushed About behind it. Owned by the
			// settings window, About is above it by definition and, being a modal
			// dialog, the settings window cannot be clicked until it is closed.
			if (shell && shell->hwnd)
				about_window_show(shell->hwnd, shell->instance);

			return TRUE;
		}

		// Everything else came from a page and has already been forwarded to the
		// main window by the page itself (that is where the command handlers are).
		// Nothing to do here, and deliberately no default branch that would
		// swallow it.
		return FALSE;
	}

	case WM_CLOSE:
		close_shell(shell);
		return TRUE;

	case WM_DESTROY:
		if (shell)
		{
			// Hand the parent back before this window disappears. Doing it in
			// WM_DESTROY rather than in the close handler means every path - the
			// button, Alt-F4, the app shutting down - restores it, and a parent left
			// disabled would be a program that looks frozen.
			if (shell->disabled_owner)
			{
				EnableWindow(shell->disabled_owner, TRUE);
				SetActiveWindow(shell->disabled_owner);
				shell->disabled_owner = NULL;
			}

			shell->hwnd = NULL;
			shell->page = NULL;
			shell->ready = false;
		}

		return TRUE;
	}

	return FALSE;
}

bool settings_shell_open(SettingsShell *shell, HINSTANCE instance, HWND owner,
						 SettingsMirrorFn collect, void *collect_user)
{
	if (!shell || !instance)
		return false;

	if (shell->hwnd)
	{
		ShowWindow(shell->hwnd, SW_SHOW);
		SetForegroundWindow(shell->hwnd);
		settings_shell_refresh(shell);
		return true;
	}

	shell->owner = owner;
	shell->instance = instance;
	shell->collect = collect;
	shell->collect_user = collect_user;
	shell->page_index = 0;

	HWND hDlg = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_SETTINGS_MAIN), owner,
								   shell_proc, (LPARAM)shell);

	if (!hDlg)
		return false;

	// Modal to the parent window.
	//
	// `owner` alone only guarantees this window stays above the owner - it says
	// nothing about focus, so clicking the parent used to move the focus there and
	// grey this window's caption. Disabling the parent is what actually makes the
	// window modal; the z-order is then a consequence rather than a hope.
	if (owner && IsWindow(owner) && IsWindowEnabled(owner))
	{
		EnableWindow(owner, FALSE);
		shell->disabled_owner = owner;
	}

	// Centre over the owner, not the screen.
	//
	// The owner is the check-up window whenever it exists, so "centre over the
	// owner" is "centre over the program" - which is where the user is looking.
	// Falling back to the screen centre would put this window on another monitor
	// on a multi-monitor setup, away from the window that opened it.
	if (owner && IsWindow(owner))
	{
		RECT owner_rc;
		RECT self_rc;

		if (GetWindowRect(owner, &owner_rc) && GetWindowRect(hDlg, &self_rc))
		{
			int width = self_rc.right - self_rc.left;
			int height = self_rc.bottom - self_rc.top;

			int x = owner_rc.left + ((owner_rc.right - owner_rc.left) - width) / 2;
			int y = owner_rc.top + ((owner_rc.bottom - owner_rc.top) - height) / 2;

			// Clamp to the monitor that owns the owner window, so a check-up window
			// near the screen edge does not push this one half off it
			HMONITOR monitor = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
			MONITORINFO info;
			info.cbSize = sizeof(info);

			if (monitor && GetMonitorInfoW(monitor, &info))
			{
				if (x + width > info.rcWork.right)
					x = info.rcWork.right - width;

				if (y + height > info.rcWork.bottom)
					y = info.rcWork.bottom - height;

				if (x < info.rcWork.left)
					x = info.rcWork.left;

				if (y < info.rcWork.top)
					y = info.rcWork.top;
			}

			SetWindowPos(hDlg, NULL, x, y, 0, 0,
						 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		}
	}

	ShowWindow(hDlg, SW_SHOW);
	SetForegroundWindow(hDlg);
	return true;
}

void settings_shell_close(SettingsShell *shell)
{
	if (shell && shell->hwnd)
		DestroyWindow(shell->hwnd);
}

bool settings_shell_is_open(const SettingsShell *shell)
{
	return shell && shell->hwnd != NULL;
}
