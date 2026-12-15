#include "../settings_shell.h"

#include "../language.h"
#include "../ui_tooltip.h"
#include "../../../menu_ids.h"
#include "../../../resource.h"
#include <commctrl.h>
#include <strsafe.h>

// The 常规 page.
//
// Two kinds of control live here, and the difference is the whole draft model:
//
//   * VALUE controls (the checkboxes) only change their own state. Nothing
//     reaches the program until 确定, so dragging through the window is free -
//     and 取消 has nothing to undo, which is what makes it safe.
//
//   * ACTION controls (pause, language, open the log folder) apply on the spot
//     and are labelled as such. Deferring them would be meaningless: "open the
//     folder" has no state to commit, and a language that only changes after
//     pressing 确定 would leave the dialog contradicted by its own text.
//
// A page never calls the engine. It forwards an IDM_* command to the shell, which
// passes it to the same handler the tray menu uses - one implementation per
// setting, so the two views cannot disagree about what a setting does.

// The countdown in the pause label. Once a second is enough: the label shows whole
// minutes, so a faster timer would only repaint the same text. The timer runs while
// the page is on screen and stops when it is not, the same rule the diagnostics
// page follows.
#define GENERAL_TIMER_ID 1
#define GENERAL_COUNTDOWN_MS 1000

// What each control means, when a caption alone cannot carry it. One table, one
// call from load(): the tooltip is rebuilt when the language changes and left alone
// otherwise, which is why calling it on every refresh costs one integer compare.
static const UiTooltipSpec GENERAL_TIPS[] = {
	{IDC_G_ENABLE, STR_TIP_ENABLE},
	{IDC_G_PAUSE, STR_TIP_PAUSE},
	{IDC_G_LANG, STR_TIP_LANGUAGE},
	{IDC_G_AUTOSTART, STR_TIP_AUTOSTART},
	{IDC_G_OPEN_ON_START, STR_TIP_OPEN_ON_START},
	{IDC_G_NOTIFY, STR_TIP_NOTIFY},
	{IDC_G_LOG, STR_TIP_LOG},
	{IDC_G_AUTO_REBUILD, STR_TIP_AUTO_REBUILD},
	{IDC_G_CONFIRM_EXIT, STR_TIP_CONFIRM_EXIT},
	{IDC_G_OPEN_LOG, STR_TIP_OPEN_LOG},
};

static HWND command_target(HWND page)
{
	return (HWND)GetWindowLongPtrW(page, GWLP_USERDATA);
}

static void draft_changed(HWND page)
{
	HWND shell = GetParent(page);

	if (shell)
		PostMessageW(shell, WM_SETTINGS_DIRTY, 0, 0);
}

static bool is_checked(HWND page, int control)
{
	return IsDlgButtonChecked(page, control) == BST_CHECKED;
}

static void set_check(HWND page, int control, bool checked)
{
	// Only when it differs: CheckDlgButton on an unchanged button still repaints,
	// and this page is refilled on every state change.
	if (is_checked(page, control) != checked)
		CheckDlgButton(page, control, checked ? BST_CHECKED : BST_UNCHECKED);
}

static void set_text(HWND page, int control, const wchar_t *text)
{
	if (!text)
		return;

	wchar_t existing[160];
	GetDlgItemTextW(page, control, existing, ARRAYSIZE(existing));

	if (wcscmp(existing, text) != 0)
		SetDlgItemTextW(page, control, text);
}

// Label plus the "applies immediately" marker, for the controls that cannot be
// drafted.
static void set_text_immediate_text(HWND page, int control, const wchar_t *label)
{
	wchar_t text[160];

	// A translation that outgrew this buffer must not blank the label: dropping the
	// marker is a smaller lie than showing nothing where the setting's name was.
	if (FAILED(StringCchPrintfW(text, ARRAYSIZE(text), L"%s %s", label ? label : L"",
								lang_str(STR_SETTINGS_IMMEDIATE))))
		StringCchCopyW(text, ARRAYSIZE(text), label ? label : L"");

	set_text(page, control, text);
}

static void set_text_immediate(HWND page, int control, LangStringId label)
{
	set_text_immediate_text(page, control, lang_str(label));
}

static void select_combo(HWND page, int control, int index)
{
	if ((int)SendDlgItemMessageW(page, control, CB_GETCURSEL, 0, 0) != index)
		SendDlgItemMessageW(page, control, CB_SETCURSEL, (WPARAM)index, 0);
}

// Which language the combo items were filled in. The list itself is text the
// *window* owns, so a language change has to rebuild it - the labels around it are
// retranslated by every load(), and a pause list still offering 不暂停 inside an
// English window is the same contradiction one level down.
static Language combo_language;

static void populate_combos(HWND page)
{
	// Order matters: the selection is mapped to a command by index in the
	// CBN_SELCHANGE handler, and "custom" is the last entry.
	static const LangStringId PAUSE_ITEMS[] = {
		STR_SETTINGS_PAUSE_OFF,		STR_SETTINGS_PAUSE_5,	 STR_SETTINGS_PAUSE_10,
		STR_SETTINGS_PAUSE_30,		STR_SETTINGS_PAUSE_CUSTOM};

	combo_language = language_get();

	SendDlgItemMessageW(page, IDC_G_PAUSE, CB_RESETCONTENT, 0, 0);

	for (int i = 0; i < ARRAYSIZE(PAUSE_ITEMS); i++)
		SendDlgItemMessageW(page, IDC_G_PAUSE, CB_ADDSTRING, 0,
							(LPARAM)lang_str(PAUSE_ITEMS[i]));

	// Endonyms, and the same two words in both translations: a language menu is
	// for the person who cannot read the current one.
	SendDlgItemMessageW(page, IDC_G_LANG, CB_RESETCONTENT, 0, 0);
	SendDlgItemMessageW(page, IDC_G_LANG, CB_ADDSTRING, 0, (LPARAM)L"中文");
	SendDlgItemMessageW(page, IDC_G_LANG, CB_ADDSTRING, 0, (LPARAM)L"English");
}

// Defined with the rest of the page's rendering below load(); the countdown timer
// in general_proc needs it first.
static void render_pause_label(HWND page, bool paused, uint32_t left_ms);

static INT_PTR CALLBACK general_proc(HWND page, UINT message, WPARAM wParam, LPARAM lParam)
{
	(void)lParam;

	switch (message)
	{
	case WM_INITDIALOG:
		populate_combos(page);
		SetTimer(page, GENERAL_TIMER_ID, GENERAL_COUNTDOWN_MS, NULL);
		return TRUE;

	case WM_TIMER:
		if (wParam != GENERAL_TIMER_ID)
			return FALSE;

		// The countdown, read from the same snapshot every other view uses. A failed
		// copy means the hook is writing at this instant: keep the number that is on
		// screen for one more second rather than blanking it.
		{
			HWND shell = GetParent(page);
			SettingsEvents events;

			if (shell && settings_shell_copy_events(shell, &events))
				render_pause_label(page, events.snapshot.context_paused,
								   events.snapshot.context_pause_left_ms);
		}

		return TRUE;

	case WM_SHOWWINDOW:
		// Only while the page is on screen: a hidden page counting down is pure cost.
		if (wParam)
			SetTimer(page, GENERAL_TIMER_ID, GENERAL_COUNTDOWN_MS, NULL);
		else
			KillTimer(page, GENERAL_TIMER_ID);

		return TRUE;

	case WM_DESTROY:
		ui_tooltip_destroy(page);
		return TRUE;

	case WM_ERASEBKGND:
		// Without this the page body keeps the tab control's pixels - see
		// settings_page_erase_background.
		return settings_page_erase_background(page, (HDC)wParam) ? TRUE : FALSE;

	case WM_COMMAND:
	{
		const int control = LOWORD(wParam);
		const int notification = HIWORD(wParam);

		switch (control)
		{
		// Value controls: the checkbox already holds the new state, so all that is
		// left is to tell the shell the draft changed.
		case IDC_G_ENABLE:
		case IDC_G_AUTOSTART:
		case IDC_G_OPEN_ON_START:
		case IDC_G_NOTIFY:
		case IDC_G_LOG:
		case IDC_G_AUTO_REBUILD:
		case IDC_G_CONFIRM_EXIT:
			if (notification == BN_CLICKED)
				draft_changed(page);

			return TRUE;

		// Actions: nothing to draft.
		case IDC_G_OPEN_LOG:
			settings_shell_apply_now(page, IDM_OPEN_LOG_FOLDER);
			return TRUE;

		case IDC_G_PAUSE:
			if (notification == CBN_SELCHANGE)
			{
				// The combo lists commands, never states: with a pause in force the
				// label says so, and the combo still offers "do not pause" as the way
				// out. A duration list cannot also display "another 3 minutes".
				switch (SendDlgItemMessageW(page, IDC_G_PAUSE, CB_GETCURSEL, 0, 0))
				{
				case 1:
					settings_shell_apply_now(page, IDM_PAUSE_5);
					break;
				case 2:
					settings_shell_apply_now(page, IDM_PAUSE_10);
					break;
				case 3:
					settings_shell_apply_now(page, IDM_PAUSE_30);
					break;
				case 4:
					// 1..720 minutes, asked for by the input box the tray already uses.
					// Without this the window would be the less capable of the two.
					settings_shell_apply_now(page, IDM_PAUSE_CUSTOM);
					break;
				default:
					settings_shell_apply_now(page, IDM_PAUSE_RESUME);
					break;
				}

				// Back to the resting entry: the selection was a command, not a state.
				select_combo(page, IDC_G_PAUSE, 0);
				return TRUE;
			}

			return FALSE;

		case IDC_G_LANG:
			if (notification == CBN_SELCHANGE)
			{
				bool english = SendDlgItemMessageW(page, IDC_G_LANG, CB_GETCURSEL, 0, 0) == 1;
				settings_shell_apply_now(page, english ? IDM_LANG_EN : IDM_LANG_ZH);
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

HWND page_general_create(HINSTANCE instance, HWND parent, HWND target)
{
	HWND page = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PAGE_GENERAL), parent,
								   general_proc, 0);

	if (page)
	{
		SetWindowLongPtrW(page, GWLP_USERDATA, (LONG_PTR)target);
		ShowWindow(page, SW_SHOW);
	}

	return page;
}

// The pause label carries the state; the combo carries the command.
//
// While paused the label also says how much is left: the combo can only offer
// durations ("5 minutes"), never "another 3 minutes", so without this the window
// would show a pause in force and no way to tell whether it ends soon.
//
// Split out of load() because the number changes once a second while nobody is
// clicking anything. The timer re-renders this label alone and deliberately does
// not go through load(): that would refill every control, and a draft the user is
// still editing would be overwritten from under them.
static void render_pause_label(HWND page, bool paused, uint32_t left_ms)
{
	if (paused && left_ms > 0)
	{
		const uint32_t left_min = (left_ms + 59999u) / 60000u;
		wchar_t label[128];
		StringCchPrintfW(label, ARRAYSIZE(label), lang_str(STR_SETTINGS_PAUSE_LEFT_FMT),
						 (unsigned)left_min);
		set_text_immediate_text(page, IDC_G_PAUSE_LABEL, label);
	}
	else if (paused)
	{
		set_text_immediate(page, IDC_G_PAUSE_LABEL, STR_SETTINGS_PAUSE_PAUSED);
	}
	else
	{
		set_text_immediate(page, IDC_G_PAUSE_LABEL, STR_SETTINGS_PAUSE);
	}
}

void page_general_load(HWND page, const SettingsMirror *mirror)
{
	if (!page || !mirror)
		return;

	set_text(page, IDC_G_ENABLE, lang_str(STR_SETTINGS_ENABLE));
	set_text(page, IDC_G_AUTOSTART, lang_str(STR_SETTINGS_AUTOSTART));
	set_text(page, IDC_G_OPEN_ON_START, lang_str(STR_SETTINGS_OPEN_ON_START));
	set_text(page, IDC_G_NOTIFY, lang_str(STR_SETTINGS_NOTIFY));
	set_text(page, IDC_G_LOG, lang_str(STR_SETTINGS_LOG));
	set_text(page, IDC_G_AUTO_REBUILD, lang_str(STR_SETTINGS_AUTO_REBUILD));
	set_text(page, IDC_G_CONFIRM_EXIT, lang_str(STR_SETTINGS_CONFIRM_EXIT));

	// The pause label carries the state; the combo carries the command. Both are
	// marked, because both apply immediately. See render_pause_label for why the
	// label gets a timer of its own.
	render_pause_label(page, mirror->paused, mirror->snapshot.context_pause_left_ms);

	set_text_immediate(page, IDC_G_LANG_LABEL, STR_SETTINGS_LANGUAGE);
	set_text_immediate(page, IDC_G_OPEN_LOG, STR_SETTINGS_OPEN_LOG);

	// "Protection" means "at least one button is being filtered", not "the hook
	// happens to be installed": with every button disabled the hook is still
	// there, and showing the box ticked would claim protection the user had
	// turned off - then commit the opposite of what they clicked.
	set_check(page, IDC_G_ENABLE, settings_protection_enabled(&mirror->snapshot));
	set_check(page, IDC_G_AUTOSTART, mirror->autostart);
	set_check(page, IDC_G_NOTIFY, mirror->prefs.notify_blocks);
	set_check(page, IDC_G_LOG, mirror->prefs.log_blocks);
	set_check(page, IDC_G_AUTO_REBUILD, mirror->prefs.auto_rebuild_windows);
	set_check(page, IDC_G_CONFIRM_EXIT, mirror->prefs.confirm_on_exit);
	set_check(page, IDC_G_OPEN_ON_START, mirror->prefs.open_window_on_start);

	// A child of a disabled parent is meaningless, so it is greyed rather than
	// hidden: a control that disappears looks like a missing feature, a grey one
	// looks like a consequence.
	HWND open_on_start = GetDlgItem(page, IDC_G_OPEN_ON_START);
	if (open_on_start && (IsWindowEnabled(open_on_start) != 0) != mirror->autostart)
		EnableWindow(open_on_start, mirror->autostart);

	HWND open_log = GetDlgItem(page, IDC_G_OPEN_LOG);
	if (open_log && (IsWindowEnabled(open_log) != 0) != mirror->prefs.log_blocks)
		EnableWindow(open_log, mirror->prefs.log_blocks);

	// Rebuild the combo items when the language changed under us; the selection is
	// re-applied right after, so this cannot show the wrong entry.
	if (combo_language != language_get())
		populate_combos(page);

	select_combo(page, IDC_G_PAUSE, 0);
	select_combo(page, IDC_G_LANG, mirror->prefs.language == LANG_EN ? 1 : 0);

	ui_tooltip_attach(page, GENERAL_TIPS, ARRAYSIZE(GENERAL_TIPS));
}

uint32_t page_general_dirty_count(HWND page, const SettingsMirror *baseline)
{
	if (!page || !baseline)
		return 0;

	uint32_t count = 0;

	if (is_checked(page, IDC_G_ENABLE) != settings_protection_enabled(&baseline->snapshot))
		count++;

	if (is_checked(page, IDC_G_AUTOSTART) != baseline->autostart)
		count++;

	if (is_checked(page, IDC_G_OPEN_ON_START) != baseline->prefs.open_window_on_start)
		count++;

	if (is_checked(page, IDC_G_NOTIFY) != baseline->prefs.notify_blocks)
		count++;

	if (is_checked(page, IDC_G_LOG) != baseline->prefs.log_blocks)
		count++;

	if (is_checked(page, IDC_G_AUTO_REBUILD) != baseline->prefs.auto_rebuild_windows)
		count++;

	if (is_checked(page, IDC_G_CONFIRM_EXIT) != baseline->prefs.confirm_on_exit)
		count++;

	return count;
}

void page_general_commit(HWND page, const SettingsMirror *baseline, HWND target)
{
	if (!page || !baseline || !target)
		return;

	// Only the differences. A field the user never touched is not written, which is
	// what lets a tray change to an untouched field survive this commit.
	//
	// SendMessage rather than Post: the shell checks the result immediately after
	// this returns, and an asynchronous command would report a false failure.
	// The command behind this checkbox changes every button at once, so it may only
	// be sent when the aggregate state really differs - see settings_protection_enabled.
	//
	// It carries the state the user ticked rather than a flip: the per-button page
	// is committed after this one, and two flips on the same array cancel out.
	if (is_checked(page, IDC_G_ENABLE) != settings_protection_enabled(&baseline->snapshot))
		SendMessageW(target, WM_APP_SET_ALL_MONITORED, 0,
					 is_checked(page, IDC_G_ENABLE) ? 1 : 0);

	if (is_checked(page, IDC_G_AUTOSTART) != baseline->autostart)
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_TOGGLE_AUTOSTART, 0), 0);

	if (is_checked(page, IDC_G_OPEN_ON_START) != baseline->prefs.open_window_on_start)
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_TOGGLE_OPEN_ON_START, 0), 0);

	if (is_checked(page, IDC_G_NOTIFY) != baseline->prefs.notify_blocks)
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_TOGGLE_NOTIFY, 0), 0);

	if (is_checked(page, IDC_G_LOG) != baseline->prefs.log_blocks)
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_TOGGLE_LOG, 0), 0);

	if (is_checked(page, IDC_G_AUTO_REBUILD) != baseline->prefs.auto_rebuild_windows)
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_TOGGLE_AUTO_REBUILD, 0), 0);

	if (is_checked(page, IDC_G_CONFIRM_EXIT) != baseline->prefs.confirm_on_exit)
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_TOGGLE_CONFIRM_EXIT, 0), 0);
}
