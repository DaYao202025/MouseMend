#include "../settings_shell.h"

#include "../language.h"
#include "../../../menu_ids.h"
#include "../../../resource.h"
#include <commctrl.h>

// Everything on this page mirrors a tray menu entry.
//
// The page does not call the engine: each control posts the same IDM_* command the
// tray posts, to the main window. One handler per setting means the two views
// cannot disagree about what a setting does - only about whether it is currently
// shown correctly, which is a display bug and not a behaviour bug.
static HWND get_target(HWND page)
{
	return (HWND)GetWindowLongPtrW(page, GWLP_USERDATA);
}

static void post_command(HWND page, UINT id)
{
	HWND target = get_target(page);

	if (target)
		PostMessageW(target, WM_COMMAND, MAKEWPARAM(id, 0), 0);
}

static void set_check(HWND page, int control, bool checked)
{
	// Only when it differs. CheckDlgButton on an unchanged button still repaints
	// it, and this page is refreshed on every state change - including the one a
	// window activation produces. Fifty needless repaints a minute is a window
	// that visibly flickers while the user is looking at it.
	UINT current = IsDlgButtonChecked(page, control);

	if ((current == BST_CHECKED) != checked)
		CheckDlgButton(page, control, checked ? BST_CHECKED : BST_UNCHECKED);
}

static void set_caption(HWND page, int control, LangStringId id)
{
	const wchar_t *text = lang_str(id);

	if (!text)
		return;

	wchar_t existing[128];
	GetDlgItemTextW(page, control, existing, ARRAYSIZE(existing));

	// Same reason as set_check: SetWindowText on identical text still causes a
	// repaint, and this runs on every state change.
	if (wcscmp(existing, text) != 0)
		SetDlgItemTextW(page, control, text);
}

// Fill a combo once, at creation. Rebuilding it on every refresh is what made the
// window flash: CB_RESETCONTENT empties the control, and the following CB_ADDSTRING
// calls repaint it - so any state change was visible as a blink.
static void populate_combo(HWND page, int control, const LangStringId *items, int count)
{
	SendDlgItemMessageW(page, control, CB_RESETCONTENT, 0, 0);

	for (int i = 0; i < count; i++)
		SendDlgItemMessageW(page, control, CB_ADDSTRING, 0, (LPARAM)lang_str(items[i]));
}

static void select_combo(HWND page, int control, int index)
{
	if ((int)SendDlgItemMessageW(page, control, CB_GETCURSEL, 0, 0) != index)
		SendDlgItemMessageW(page, control, CB_SETCURSEL, (WPARAM)index, 0);
}

static INT_PTR CALLBACK general_proc(HWND page, UINT message, WPARAM wParam, LPARAM lParam)
{
	(void)lParam;

	switch (message)
	{
	case WM_INITDIALOG:
	{
		// Filled once. The values are set on every refresh, the item lists are not.
		static const LangStringId PAUSE_ITEMS[] = {
			STR_SETTINGS_PAUSE_OFF, STR_SETTINGS_PAUSE_5, STR_SETTINGS_PAUSE_10,
			STR_SETTINGS_PAUSE_30};

		populate_combo(page, IDC_G_PAUSE, PAUSE_ITEMS, ARRAYSIZE(PAUSE_ITEMS));

		// The language entries are endonyms on purpose: "中文" and "English" are
		// how a user recognises their own language, and they are the same words in
		// both translations of this program.
		SendDlgItemMessageW(page, IDC_G_LANG, CB_RESETCONTENT, 0, 0);
		SendDlgItemMessageW(page, IDC_G_LANG, CB_ADDSTRING, 0, (LPARAM)L"中文");
		SendDlgItemMessageW(page, IDC_G_LANG, CB_ADDSTRING, 0, (LPARAM)L"English");

		return TRUE;
	}

	case WM_COMMAND:
	{
		const int control = LOWORD(wParam);
		const int notification = HIWORD(wParam);

		switch (control)
		{
		case IDC_G_ENABLE:
			post_command(page, IDM_TOGGLE_ENABLE);
			return TRUE;

		case IDC_G_AUTOSTART:
			post_command(page, IDM_TOGGLE_AUTOSTART);
			return TRUE;

		case IDC_G_OPEN_ON_START:
			post_command(page, IDM_TOGGLE_OPEN_ON_START);
			return TRUE;

		case IDC_G_NOTIFY:
			post_command(page, IDM_TOGGLE_NOTIFY);
			return TRUE;

		case IDC_G_LOG:
			post_command(page, IDM_TOGGLE_LOG);
			return TRUE;

		case IDC_G_OPEN_LOG:
			post_command(page, IDM_OPEN_LOG_FOLDER);
			return TRUE;

		case IDC_G_PAUSE:
			if (notification == CBN_SELCHANGE)
			{
				// The combo lists commands, not states: its first entry means
				// "resume now", which is also what it shows while paused.
				switch (SendDlgItemMessageW(page, IDC_G_PAUSE, CB_GETCURSEL, 0, 0))
				{
				case 1:
					post_command(page, IDM_PAUSE_5);
					break;
				case 2:
					post_command(page, IDM_PAUSE_10);
					break;
				case 3:
					post_command(page, IDM_PAUSE_30);
					break;
				default:
					post_command(page, IDM_PAUSE_RESUME);
					break;
				}

				return TRUE;
			}

			return FALSE;

		case IDC_G_LANG:
			if (notification == CBN_SELCHANGE)
			{
				bool english = SendDlgItemMessageW(page, IDC_G_LANG, CB_GETCURSEL, 0, 0) == 1;
				post_command(page, english ? IDM_LANG_EN : IDM_LANG_ZH);
				return TRUE;
			}

			return FALSE;

		default:
			return FALSE;
		}
	}

	default:
		return FALSE;
	}
}

HWND page_general_create(HINSTANCE instance, HWND parent, HWND command_target)
{
	HWND page = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PAGE_GENERAL), parent,
								   general_proc, 0);

	if (page)
	{
		SetWindowLongPtrW(page, GWLP_USERDATA, (LONG_PTR)command_target);
		ShowWindow(page, SW_SHOW);
	}

	return page;
}

void page_general_load(HWND page, const SettingsMirror *mirror)
{
	if (!page || !mirror)
		return;

	set_caption(page, IDC_G_ENABLE, STR_SETTINGS_ENABLE);
	set_caption(page, IDC_G_AUTOSTART, STR_SETTINGS_AUTOSTART);
	set_caption(page, IDC_G_OPEN_ON_START, STR_SETTINGS_OPEN_ON_START);
	set_caption(page, IDC_G_NOTIFY, STR_SETTINGS_NOTIFY);
	set_caption(page, IDC_G_LOG, STR_SETTINGS_LOG);
	set_caption(page, IDC_G_OPEN_LOG, STR_SETTINGS_OPEN_LOG);
	set_caption(page, IDC_G_LANG_LABEL, STR_SETTINGS_LANGUAGE);

	// The pause label carries the state, the combo carries the command: a combo
	// whose items are durations cannot also show "paused for another 3 minutes"
	// without inventing an item for every remaining value.
	if (mirror->paused)
		SetDlgItemTextW(page, IDC_G_PAUSE_LABEL, lang_str(STR_SETTINGS_PAUSE_PAUSED));
	else
		SetDlgItemTextW(page, IDC_G_PAUSE_LABEL, lang_str(STR_SETTINGS_PAUSE));

	set_check(page, IDC_G_ENABLE, mirror->snapshot.hook_active);
	set_check(page, IDC_G_AUTOSTART, mirror->autostart);
	set_check(page, IDC_G_NOTIFY, mirror->prefs.notify_blocks);
	set_check(page, IDC_G_LOG, mirror->prefs.log_blocks);

	// The child of a disabled parent is meaningless, so it is greyed rather than
	// hidden: a control that disappears looks like a missing feature, a grey one
	// looks like a consequence.
	set_check(page, IDC_G_OPEN_ON_START, mirror->prefs.open_window_on_start);

	HWND open_on_start = GetDlgItem(page, IDC_G_OPEN_ON_START);
	if (open_on_start && (IsWindowEnabled(open_on_start) != 0) != mirror->autostart)
		EnableWindow(open_on_start, mirror->autostart);

	HWND open_log = GetDlgItem(page, IDC_G_OPEN_LOG);
	if (open_log && (IsWindowEnabled(open_log) != 0) != mirror->prefs.log_blocks)
		EnableWindow(open_log, mirror->prefs.log_blocks);

	// The pause combo shows a command, never a duration: with a pause in force the
	// label says so, and the combo still offers "do not pause" as the way out.
	select_combo(page, IDC_G_PAUSE, 0);
	select_combo(page, IDC_G_LANG, mirror->prefs.language == LANG_EN ? 1 : 0);
}
