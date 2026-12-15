#include "settings_shell.h"

#include "about_window.h"
#include "language.h"
#include "../../menu_ids.h"
#include "../../resource.h"
#include <commctrl.h>
#include <strsafe.h>

// The pages, in tab order. Adding one is one line plus a dialog resource.
const SettingsPage SETTINGS_PAGES[SETTINGS_PAGE_COUNT] = {
	{IDD_PAGE_GENERAL, STR_SETTINGS_TAB_GENERAL, page_general_create, page_general_load,
	 page_general_dirty_count, page_general_commit},
	{IDD_PAGE_THRESHOLDS, STR_SETTINGS_TAB_THRESHOLDS, page_thresholds_create,
	 page_thresholds_load, page_thresholds_dirty_count, page_thresholds_commit},
	{IDD_PAGE_CONTEXT, STR_SETTINGS_TAB_WHITELIST, page_whitelist_create,
	 page_context_list_load, page_context_list_dirty_count, page_context_list_commit},
	{IDD_PAGE_CONTEXT, STR_SETTINGS_TAB_BLACKLIST, page_blacklist_create,
	 page_context_list_load, page_context_list_dirty_count, page_context_list_commit},
	{IDD_PAGE_LEARNING, STR_SETTINGS_TAB_LEARNING, page_learning_create, page_learning_load,
	 page_learning_dirty_count, page_learning_commit},
	{IDD_PAGE_DIAGNOSTICS, STR_SETTINGS_TAB_DIAGNOSTICS, page_diagnostics_create,
	 page_diagnostics_load, page_diagnostics_dirty_count, page_diagnostics_commit},
};

bool settings_page_erase_background(HWND page, HDC dc)
{
	RECT client;

	if (!page || !dc || !GetClientRect(page, &client))
		return false;

	FillRect(dc, &client, GetSysColorBrush(COLOR_3DFACE));
	return true;
}

static SettingsShell *get_shell(HWND hDlg)
{
	return (SettingsShell *)GetWindowLongPtrW(hDlg, GWLP_USERDATA);
}

// The window's own captions: title, the three buttons, the tab strip.
//
// Separate from WM_INITDIALOG because the language can change *while the window is
// open* - the general page offers exactly that, and it applies immediately. The pages
// retranslate themselves through load(), so without this the pages came back in the
// new language while the frame around them kept the old one: the dialog contradicting
// itself in a single screenshot.
//
// TabCtrl_SetItem, not delete-and-reinsert: reinserting would drop the selection and
// rebuild the strip under the user's pointer.
static void apply_shell_language(SettingsShell *shell)
{
	if (!shell || !shell->hwnd)
		return;

	SetWindowTextW(shell->hwnd, lang_str(STR_SETTINGS_WINDOW_TITLE));
	SetDlgItemTextW(shell->hwnd, IDC_SETTINGS_RESTORE, lang_str(STR_RESTORE_DEFAULTS));
	SetDlgItemTextW(shell->hwnd, IDC_SETTINGS_ABOUT, lang_str(STR_SETTINGS_ABOUT));
	SetDlgItemTextW(shell->hwnd, IDC_SETTINGS_OK, lang_str(STR_SETTINGS_OK));
	SetDlgItemTextW(shell->hwnd, IDC_SETTINGS_CANCEL, lang_str(STR_SETTINGS_CANCEL));

	HWND tab = GetDlgItem(shell->hwnd, IDC_SETTINGS_TAB);

	if (!tab)
		return;

	TCITEMW item;
	ZeroMemory(&item, sizeof(item));
	item.mask = TCIF_TEXT;

	for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
	{
		item.pszText = (LPWSTR)lang_str((LangStringId)SETTINGS_PAGES[i].tab_string);
		TabCtrl_SetItem(tab, i, &item);
	}
}

// ------------------------------------------------------------------ layout ---

static int dlu(HWND hDlg, int value, bool vertical)
{
	RECT rc = {0, 0, 0, 0};

	if (vertical)
		rc.bottom = value;
	else
		rc.right = value;

	MapDialogRect(hDlg, &rc);
	return vertical ? rc.bottom : rc.right;
}

static void layout(SettingsShell *shell)
{
	if (!shell || !shell->hwnd)
		return;

	RECT client;
	GetClientRect(shell->hwnd, &client);

	const int margin = dlu(shell->hwnd, 7, false);
	const int gap = dlu(shell->hwnd, 6, true);
	const int button_height = dlu(shell->hwnd, 14, true);
	const int status_height = dlu(shell->hwnd, 16, true);

	const int status_y = client.bottom - status_height;
	const int button_y = status_y - gap - button_height;

	// Status bar first: it is the anchor everything else is measured from, and it
	// has to be repositioned by hand because a dialog does not do it.
	if (shell->status)
		MoveWindow(shell->status, 0, status_y, client.right, status_height, TRUE);

	HWND tab = GetDlgItem(shell->hwnd, IDC_SETTINGS_TAB);
	if (tab)
	{
		MoveWindow(tab, margin, margin, client.right - 2 * margin,
				   button_y - gap - margin, TRUE);

		RECT display;
		GetClientRect(tab, &display);
		TabCtrl_AdjustRect(tab, FALSE, &display);

		POINT origin = {display.left, display.top};
		ClientToScreen(tab, &origin);
		ScreenToClient(shell->hwnd, &origin);

		for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
		{
			if (shell->pages[i])
				MoveWindow(shell->pages[i], origin.x, origin.y,
						   display.right - display.left, display.bottom - display.top, TRUE);
		}
	}

	const int about_width = dlu(shell->hwnd, 50, false);
	const int restore_width = dlu(shell->hwnd, 76, false);
	const int cancel_width = dlu(shell->hwnd, 60, false);
	const int ok_width = dlu(shell->hwnd, 70, false);

	// Restore Defaults sits left of About, which is where the template puts it. It
	// used to be left at the template position while About was moved on top of it,
	// so the only visible part was an empty grey edge.
	HWND restore = GetDlgItem(shell->hwnd, IDC_SETTINGS_RESTORE);
	if (restore)
		MoveWindow(restore, margin, button_y, restore_width, button_height, TRUE);

	HWND about = GetDlgItem(shell->hwnd, IDC_SETTINGS_ABOUT);
	if (about)
		MoveWindow(about, margin + restore_width + gap, button_y, about_width, button_height, TRUE);

	HWND ok = GetDlgItem(shell->hwnd, IDC_SETTINGS_OK);
	if (ok)
		MoveWindow(ok, client.right - margin - ok_width, button_y, ok_width, button_height, TRUE);

	HWND cancel = GetDlgItem(shell->hwnd, IDC_SETTINGS_CANCEL);
	if (cancel)
		MoveWindow(cancel, client.right - margin - ok_width - gap - cancel_width, button_y,
				   cancel_width, button_height, TRUE);
}

// ---------------------------------------------------------------- status bar

static void status_set(SettingsShell *shell, int part, const wchar_t *text)
{
	if (!shell || !shell->status)
		return;

	SendMessageW(shell->status, SB_SETTEXTW, (WPARAM)part, (LPARAM)(text ? text : L""));
}

// Show the counts: unsaved changes, the hint, and the last result.
//
// The middle part never goes away: "按确定生效" is the sentence that makes the
// draft model discoverable. A user who does not know a change is pending reads
// the window as broken.
static void update_status(SettingsShell *shell, const wchar_t *result)
{
	if (!shell || !shell->status)
		return;

	uint32_t dirty = 0;

	for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
	{
		if (shell->pages[i])
			dirty += SETTINGS_PAGES[i].dirty_count(shell->pages[i], &shell->baseline);
	}

	wchar_t text[128];

	if (dirty == 0)
	{
		StringCchCopyW(text, ARRAYSIZE(text), lang_str(STR_SETTINGS_STATUS_CLEAN));
	}
	else if (FAILED(StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_SETTINGS_STATUS_DIRTY_FMT),
									 dirty)))
	{
		// A translation longer than this buffer would leave the bar empty, and an
		// empty bar reads as "nothing to report" - the opposite of the truth. The
		// number on its own still says there is something pending.
		StringCchPrintfW(text, ARRAYSIZE(text), L"%I32u", dirty);
	}

	status_set(shell, 0, text);
	status_set(shell, 1, dirty != 0 ? lang_str(STR_SETTINGS_STATUS_HINT) : L"");
	status_set(shell, 2, result ? result : L"");
}

static uint32_t dirty_count(const SettingsShell *shell)
{
	uint32_t dirty = 0;

	for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
	{
		if (shell->pages[i])
			dirty += SETTINGS_PAGES[i].dirty_count(shell->pages[i], &((SettingsShell *)shell)->baseline);
	}

	return dirty;
}

// ------------------------------------------------------------------- pages ---

static void show_page(SettingsShell *shell, int index)
{
	if (!shell)
		return;

	for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
	{
		if (!shell->pages[i])
			continue;

		const bool showing = i == index;

		ShowWindow(shell->pages[i], showing ? SW_SHOW : SW_HIDE);

		// ShowWindow paints, but it does not erase: a page that was covered (or
		// never painted at its final size) keeps the tab control's pixels in the
		// parts no control happens to sit on - the pale body this window showed
		// before. Asking for an erase is what reaches WM_ERASEBKGND, and that is
		// where a DS_CONTROL page paints its face.
		if (showing)
			InvalidateRect(shell->pages[i], NULL, TRUE);
	}

	shell->page_index = index;
}

static void create_pages(SettingsShell *shell)
{
	if (!shell)
		return;

	for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
	{
		if (shell->pages[i])
			continue;

		HWND page = SETTINGS_PAGES[i].create(shell->instance, shell->hwnd, shell->command_target);

		shell->pages[i] = page;

		// A page must sit above the tab strip. The tab paints its own body, and a
		// page below it is covered by that paint wherever no control happens to
		// sit - which showed as a pale page with an inverted border, while the
		// controls themselves stayed visible (children always paint after the tab).
		if (page)
			SetWindowPos(page, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}

	show_page(shell, shell->page_index);
}

static void load_pages(SettingsShell *shell, const SettingsMirror *mirror)
{
	if (!shell)
		return;

	// The frame follows the pages. The language can change while this window is open
	// (the general page offers it, and applies immediately), and a window whose pages
	// are English while its buttons say 取消 is worse than one that did not translate
	// at all: it looks like two programs.
	apply_shell_language(shell);

	for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
	{
		if (shell->pages[i])
			SETTINGS_PAGES[i].load(shell->pages[i], mirror);
	}
}

// -------------------------------------------------------------- close paths ---

static void close_now(SettingsShell *shell)
{
	if (shell && shell->hwnd)
		DestroyWindow(shell->hwnd);
}

// Ask before throwing away a draft. No question when there is nothing to lose:
// a confirmation on an empty window trains people to dismiss confirmations.
bool settings_shell_confirm_discard(SettingsShell *shell)
{
	if (!shell || !shell->hwnd)
		return true;

	const uint32_t dirty = dirty_count(shell);

	if (dirty == 0)
		return true;

	wchar_t message[256];
	StringCchPrintfW(message, ARRAYSIZE(message), lang_str(STR_SETTINGS_DISCARD_FMT), dirty);

	return MessageBoxW(shell->hwnd, message, lang_str(STR_SETTINGS_WINDOW_TITLE),
					   MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}

static void request_close(SettingsShell *shell)
{
	if (!shell || !shell->hwnd)
		return;

	if (settings_shell_confirm_discard(shell))
		close_now(shell);
}

// 确定: write the differences, then close if they all landed.
//
// The post-check is what makes a partial failure visible instead of a window
// that closes on a lie. It compares the live state against the baseline and
// reports what is still different; the window stays open with those controls
// still dirty, so the user can retry or cancel deliberately.
static void commit_and_close(SettingsShell *shell)
{
	if (!shell || !shell->hwnd)
		return;

	if (dirty_count(shell) == 0)
	{
		close_now(shell);
		return;
	}

	for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
	{
		if (shell->pages[i])
			SETTINGS_PAGES[i].commit(shell->pages[i], &shell->baseline, shell->command_target);
	}

	// static, not a local: the mirror carries a ~65 KB ContextPolicy copy, which is
	// C6262 over the 16 KB stack frame limit. One window, UI thread only, and the
	// value is used before the function returns.
	static SettingsMirror now;
	ZeroMemory(&now, sizeof(now));

	if (shell->sources.mirror)
		shell->sources.mirror(&now, shell->sources.mirror_user);

	// The baseline moves to what the program now holds, and then the controls are
	// asked whether they agree with it.
	//
	// Comparing the new state against the OLD baseline is the obvious mistake here -
	// it reports failure for every commit, because the user just changed something.
	// After adoption, a control still differing from the baseline is precisely a
	// setting that refused to be written (a registry policy, a Run key that cannot
	// be created), and nothing else.
	shell->baseline = now;
	shell->last_live = now;

	if (dirty_count(shell) != 0)
	{
		// Say so and stay: closing here would report success for a change that did
		// not happen, and the user would go looking for it later.
		MessageBoxW(shell->hwnd, lang_str(STR_SETTINGS_APPLY_FAILED),
					lang_str(STR_SETTINGS_WINDOW_TITLE), MB_OK | MB_ICONERROR);

		update_status(shell, lang_str(STR_SETTINGS_STATUS_FAILED));
		return;
	}

	close_now(shell);
}

// ---------------------------------------------------------------- refresh ---

static void refresh(SettingsShell *shell)
{
	if (!shell || !shell->hwnd || !shell->sources.mirror)
		return;

	// static for the same reason as in commit_and_close(): ~65 KB of ContextPolicy
	// that the analyzer will not accept on the stack.
	static SettingsMirror now;
	ZeroMemory(&now, sizeof(now));
	shell->sources.mirror(&now, shell->sources.mirror_user);

	// No "was this me?" counter here any more. A counter has to be decremented by
	// exactly the right event, and an immediate-apply command that changes nothing
	// (open the log folder) would leave a credit behind that swallows the next real
	// tray edit - quietly turning the one rule this window has into a suggestion.
	// Changes made here are adopted into last_live the moment they happen, so this
	// comparison only ever sees edits from elsewhere.
	bool settings_changed = !settings_mirror_same_settings(&now, &shell->last_live);

	if (!settings_changed)
	{
		// Refill only when there is no draft.
		//
		// Unconditional refilling is what made 确定 appear to do nothing: any
		// background refresh (the state timer, a tray tooltip update) rewrote the
		// checkboxes from the live values, silently erasing the draft - so the next
		// 确定 found nothing dirty and closed the window without writing a thing.
		// A draft belongs to the user until 确定 or 取消.
		if (dirty_count(shell) == 0)
			load_pages(shell, &now);

		shell->last_live = now;
		update_status(shell, NULL);
		return;
	}

	uint32_t dirty = dirty_count(shell);

	if (dirty != 0)
	{
		// The tray wins. Not a merge dialog, not a per-field choice: closing is the
		// one action that cannot leave the two views disagreeing about what is in
		// force.
		//
		// Told to the command target - the tray's message window - and NOT to the
		// owner. The owner is whichever window the settings dialog was opened from,
		// and only the tray window handles this message; sent to the check-up window
		// the note was silently dropped, so a draft disappeared with no explanation,
		// which is the one thing this rule promises not to do.
		HWND listener = shell->command_target ? shell->command_target : shell->owner;

		if (listener)
			PostMessageW(listener, WM_APP_SETTINGS_TRAY_WON, 0, 0);

		close_now(shell);
		return;
	}

	// Clean: there is no draft to protect, so the controls follow reality and the
	// baseline moves with them. Without moving it, following would immediately
	// look like a draft ("controls differ from baseline") and the next keystroke
	// would commit values the user never chose.
	shell->baseline = now;
	shell->last_live = now;
	load_pages(shell, &now);
	update_status(shell, NULL);
}

// ------------------------------------------------------------------- proc ---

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
		apply_shell_language(shell);

		shell->status = GetDlgItem(hDlg, IDC_SETTINGS_STATUS);
		if (shell->status)
		{
			// Three parts: unsaved count, the hint that explains the model, result.
			int parts[3] = {dlu(hDlg, 120, false), dlu(hDlg, 300, false), -1};
			SendMessageW(shell->status, SB_SETPARTS, 3, (LPARAM)parts);
		}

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

		// S0 and the "last seen live" start as the same snapshot: the window opens
		// in agreement with the program.
		ZeroMemory(&shell->baseline, sizeof(shell->baseline));
		if (shell->sources.mirror)
		{
			shell->sources.mirror(&shell->baseline, shell->sources.mirror_user);
			shell->last_live = shell->baseline;
		}

		shell->ready = true;
		create_pages(shell);
		load_pages(shell, &shell->baseline);
		layout(shell);
		update_status(shell, NULL);
		return TRUE;
	}

	case WM_SIZE:
		layout(shell);
		return TRUE;

	case WM_NOTIFY:
	{
		const NMHDR *header = (const NMHDR *)lParam;

		if (header && header->idFrom == IDC_SETTINGS_TAB && header->code == TCN_SELCHANGE)
		{
			int selected = TabCtrl_GetCurSel(header->hwndFrom);

			if (selected >= 0 && selected < SETTINGS_PAGE_COUNT)
			{
				// Show/hide, never destroy: the controls are the draft, and
				// destroying them would silently discard the edits on the page the
				// user just left.
				show_page(shell, selected);
				layout(shell);
				update_status(shell, NULL);
			}

			return TRUE;
		}

		return FALSE;
	}

	case WM_COMMAND:
	{
		const int id = LOWORD(wParam);

		if (id == IDC_SETTINGS_OK)
		{
			commit_and_close(shell);
			return TRUE;
		}

		if (id == IDC_SETTINGS_CANCEL || id == IDCANCEL)
		{
			request_close(shell);
			return TRUE;
		}

		if (id == IDC_SETTINGS_RESTORE)
		{
			// Global, so it sits here rather than on a page: restoring the defaults
			// is not a property of diagnostics or of thresholds. The command handler
			// asks for confirmation itself, and the refresh below pulls the pages
			// back to what the program now holds - otherwise the window would keep
			// showing a draft the user can no longer apply.
			if (shell && shell->command_target)
			{
				SendMessageW(shell->command_target, WM_COMMAND,
							 MAKEWPARAM(IDM_RESTORE_DEFAULTS, 0), 0);
				settings_shell_refresh(shell);
			}

			return TRUE;
		}

		if (id == IDC_SETTINGS_ABOUT)
		{
			// Owned by this window: above it by definition, and modal to it, so the
			// settings window cannot be raised over it.
			if (shell && shell->hwnd)
				about_window_show(shell->hwnd, shell->instance);

			return TRUE;
		}

		// Anything else is a value control changing its own state: the draft is
		// different, the counts in the status bar are stale.
		//
		// Note what is NOT here: no "id >= WM_USER means a forwarded command". That
		// test looked reasonable and was wrong - IDM_RESTORE_DEFAULTS is 1104, the
		// same number as this dialog's Cancel button, so a command forwarded that
		// way was answered by request_close() and the window vanished without a word.
		// Commands arrive as WM_SETTINGS_APPLY_COMMAND instead, where control ids
		// cannot collide with them.
		update_status(shell, NULL);
		return FALSE;
	}

	case WM_SETTINGS_APPLY_COMMAND:
	{
		// Something that applies immediately (pause, language, open the folder,
		// export, restore defaults), sent by a page.
		//
		// The change is adopted BEFORE any refresh can look at it: SendMessage is
		// synchronous, so reading the state right here is exact, and the change then
		// belongs to the baseline instead of looking like somebody else edited it -
		// which would close this window the moment the user paused something.
		const UINT command_id = (UINT)wParam;

		if (!shell || !shell->command_target || command_id < WM_USER)
			return TRUE;

		SendMessageW(shell->command_target, WM_COMMAND, MAKEWPARAM(command_id, 0), 0);

		// The baseline moves only when there is no draft. Moving it always would
		// silently accept whichever values the action touched and could make a
		// pending edit look applied.
		//
		// static: ~65 KB of ContextPolicy, C6262 on the stack. The collector runs
		// synchronously and the value is used before this returns.
		static SettingsMirror now;
		ZeroMemory(&now, sizeof(now));

		if (shell->sources.mirror)
		{
			shell->sources.mirror(&now, shell->sources.mirror_user);
			shell->last_live = now;

			if (dirty_count(shell) == 0)
			{
				shell->baseline = now;

				// Refill the controls as well, and not only the baseline: an
				// immediate command can be refused (switching to the whitelist mode
				// with an empty list asks first, and "no" leaves the mode as it
				// was). Without this the radio the user clicked would stay ticked
				// while the program was still in the old mode.
				load_pages(shell, &now);
			}
		}

		update_status(shell, NULL);
		return TRUE;
	}

	case WM_SETTINGS_DIRTY:
		// A value control changed its own state: the count and the hint in the
		// status bar are stale. Nothing else to do - the draft lives in the
		// controls, and the program is not told anything until 确定.
		update_status(shell, NULL);
		return TRUE;

	case WM_CLOSE:
		request_close(shell);
		return TRUE;

	case WM_DESTROY:
		if (shell)
		{
			if (shell->disabled_owner)
			{
				EnableWindow(shell->disabled_owner, TRUE);
				SetActiveWindow(shell->disabled_owner);
				shell->disabled_owner = NULL;
			}

			// The pages are children, so Windows destroys them with the dialog. The
			// handles are cleared so a later open does not reuse them.
			for (int i = 0; i < SETTINGS_PAGE_COUNT; i++)
				shell->pages[i] = NULL;

			shell->hwnd = NULL;
			shell->status = NULL;
			shell->ready = false;
		}

		return TRUE;
	}

	return FALSE;
}

bool settings_shell_learning_view(HWND shell_hwnd, int button, uint32_t candidate_ms,
								  LearningView *out)
{
	SettingsShell *shell = shell_hwnd ? get_shell(shell_hwnd) : NULL;

	if (!shell || !shell->sources.learning || !out)
		return false;

	return shell->sources.learning(button, candidate_ms, out, shell->sources.learning_user);
}

void settings_shell_apply_now(HWND page, UINT command_id)
{
	HWND shell = page ? GetParent(page) : NULL;

	if (shell)
		PostMessageW(shell, WM_SETTINGS_APPLY_COMMAND, (WPARAM)command_id, 0);
}

bool settings_shell_copy_events(HWND shell_hwnd, SettingsEvents *out)
{
	SettingsShell *shell = shell_hwnd ? get_shell(shell_hwnd) : NULL;

	if (!shell || !shell->sources.events || !out)
		return false;

	return shell->sources.events(out, shell->sources.events_user);
}

bool settings_shell_open(SettingsShell *shell, HINSTANCE instance, HWND owner,
						 HWND command_target, const SettingsSources *sources)
{
	if (!shell || !instance || !sources || !sources->mirror)
		return false;

	if (shell->hwnd)
	{
		ShowWindow(shell->hwnd, SW_SHOW);
		SetForegroundWindow(shell->hwnd);
		settings_shell_refresh(shell);
		return true;
	}

	shell->owner = owner;
	shell->command_target = command_target;
	shell->instance = instance;
	shell->sources = *sources;
	shell->page_index = 0;

	HWND hDlg = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_SETTINGS_MAIN), owner,
								   shell_proc, (LPARAM)shell);

	if (!hDlg)
		return false;

	// Modal to the parent window. `owner` alone only keeps this window above it -
	// it says nothing about focus, so the parent could still be clicked and this
	// window would grey out and lose the caret.
	if (owner && IsWindow(owner) && IsWindowEnabled(owner))
	{
		EnableWindow(owner, FALSE);
		shell->disabled_owner = owner;
	}

	// Centre over the owner: the program is where the user is looking, and on a
	// multi-monitor setup the screen centre is often a different monitor.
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

			SetWindowPos(hDlg, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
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

void settings_shell_refresh(SettingsShell *shell)
{
	refresh(shell);
}
