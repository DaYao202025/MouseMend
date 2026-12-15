#include "../settings_shell.h"

#include "../language.h"
#include "../ui_tooltip.h"
#include "../../../menu_ids.h"
#include "../../../resource.h"
#include <commctrl.h>
#include <strsafe.h>

// The two program-list pages: 白名单 and 黑名单.
//
// One file and one dialog template serve both. What differs is a single value - the
// ContextMode the page shows - and that travels in the window's DWLP_USER slot. Two
// near-identical files would be the alternative, and the first thing to drift would
// be the mode group.
//
// The mode radios appear on both pages and act on the whole program, so whichever
// page the user is on, all three options are visible and the other page follows on
// its next load. That is also why the tray's two "off" entries became one option
// here: the page asks one question ("what gets filtered?") with three answers.
//
// Nothing on these pages is a draft. Adding, removing and switching the mode apply
// immediately (design §14.4), which is what the tray does too - a list that only
// took effect after 确定 would leave the user unable to check the result.

// Which list does this page show? Stored in DWLP_USER at creation.
static ContextMode page_list(HWND page)
{
	return (ContextMode)(LONG_PTR)GetWindowLongPtrW(page, DWLP_USER);
}

static void set_text(HWND page, int control, const wchar_t *text)
{
	if (!text)
		return;

	wchar_t existing[512];
	GetDlgItemTextW(page, control, existing, ARRAYSIZE(existing));

	if (wcscmp(existing, text) != 0)
		SetDlgItemTextW(page, control, text);
}

static void tick(HWND page, int control, bool checked)
{
	if (IsDlgButtonChecked(page, control) != (checked ? BST_CHECKED : BST_UNCHECKED))
		CheckDlgButton(page, control, checked ? BST_CHECKED : BST_UNCHECKED);
}

static const ContextPathList *list_of(const SettingsMirror *mirror, ContextMode list)
{
	return list == CONTEXT_MODE_WHITELIST ? &mirror->policy.whitelist : &mirror->policy.blacklist;
}

// Fill the list box. The index of an entry here is the index the removal command
// expects, which is why the box is rebuilt in policy order and nothing is sorted.
static void show_list(HWND page, const ContextPathList *paths)
{
	HWND box = GetDlgItem(page, IDC_CX_LIST);

	if (!box)
		return;

	// Rebuilding the box drops the user's selection, and 移除 acts on that
	// selection: any state message arriving between the click on an entry and the
	// click on 移除 would silently disarm the button. Keep the index across the
	// rebuild when it still exists.
	const int selected = (int)SendMessageW(box, LB_GETCURSEL, 0, 0);

	SendMessageW(box, LB_RESETCONTENT, 0, 0);

	if (paths->count == 0)
	{
		// An empty box looks like a control that failed to load. One inert line
		// says the list is simply empty; removing it is a no-op (see Remove below).
		SendMessageW(box, LB_ADDSTRING, 0, (LPARAM)lang_str(STR_CONTEXT_EMPTY));
	}
	else
	{
		for (uint32_t i = 0; i < paths->count && i < (uint32_t)CONTEXT_LIST_MAX; i++)
		{
			wchar_t shown[CONTEXT_PATH_CHARS];

			// The same shortening the tray menu uses: head and tail kept, middle
			// dropped, so the drive and the program name both survive.
			context_shorten_path(paths->paths[i], shown, ARRAYSIZE(shown));
			SendMessageW(box, LB_ADDSTRING, 0, (LPARAM)shown);
		}
	}

	if (selected >= 0 && selected < (int)SendMessageW(box, LB_GETCOUNT, 0, 0))
		SendMessageW(box, LB_SETCURSEL, (WPARAM)selected, 0);

	HWND remove = GetDlgItem(page, IDC_CX_REMOVE);
	EnableWindow(remove, paths->count > 0);
}

// Where "the current program" comes from, because it is not "the window in front":
//
// The context poller skips our own pid when it records recent_path/recent_name
// (context_service.c), so this window being in front does not erase the answer -
// otherwise the tray's "don't filter chrome.exe" entry could never appear. What the
// button therefore offers is "the last program that was in front that was not us".
//
// That is why the button carries the name instead of saying "current program": with
// the bare label the user has to guess which program will be added, and the guess
// is wrong exactly when it matters - right after startup, when nothing has been in
// front but us, the name is empty and there is nothing to add at all.
#define CURRENT_NAME_CELLS 13

static void show_current_program(HWND page, const SettingsMirror *mirror,
								 const ContextPathList *paths)
{
	const bool known = mirror->policy.recent_name[0] != L'\0';
	wchar_t text[256];

	// The button is 100 DLU wide; a name longer than that is cut rather than
	// allowed to push its own label out of the button. The line underneath shows
	// the full name, so nothing is lost.
	wchar_t shown[CONTEXT_NAME_CHARS] = {0};

	if (known)
	{
		StringCchCopyW(shown, ARRAYSIZE(shown), mirror->policy.recent_name);

		if (wcslen(shown) > CURRENT_NAME_CELLS)
		{
			shown[CURRENT_NAME_CELLS] = L'…';
			shown[CURRENT_NAME_CELLS + 1] = L'\0';
		}
	}

	set_text(page, IDC_CX_ADD_CURRENT,
			 lang_format_add_current(text, ARRAYSIZE(text), shown, known));

	// Nothing has been in front of us yet, or the program in front could not be
	// read (elevated). A greyed button next to the reason is honest; an enabled one
	// that silently adds nothing - which is what the command does with no path - is
	// not.
	EnableWindow(GetDlgItem(page, IDC_CX_ADD_CURRENT), known ? TRUE : FALSE);

	const bool listed = known && context_path_list_contains(paths, mirror->policy.recent_path,
														    mirror->policy.recent_name);

	set_text(page, IDC_CX_FOREGROUND,
			 lang_format_current_program(text, ARRAYSIZE(text), mirror->policy.recent_name,
										 known, listed));
}

static void apply_language(HWND page, ContextMode list)
{
	set_text(page, IDC_CX_HINT,
			 lang_str(list == CONTEXT_MODE_WHITELIST ? STR_WHITELIST_HINT : STR_BLACKLIST_HINT));

	set_text(page, IDC_CX_MODE_ALL, lang_str(STR_CONTEXT_MODE_ALL));
	set_text(page, IDC_CX_MODE_WHITE, lang_str(STR_CONTEXT_MODE_WHITELIST));
	set_text(page, IDC_CX_MODE_BLACK, lang_str(STR_CONTEXT_MODE_BLACKLIST));

	// The add-current label is NOT set here: it carries the program name, which
	// changes with the foreground program (see show_current_program).
	set_text(page, IDC_CX_ADD_FILE, lang_str(STR_CONTEXT_ADD));
	set_text(page, IDC_CX_REMOVE, lang_str(STR_CONTEXT_REMOVE));
}

static void layout_controls(HWND page)
{
	RECT client;
	GetClientRect(page, &client);

	if (client.right <= 0 || client.bottom <= 0)
		return;

	// Dialog units, converted per page: the shell stretches this page to the tab's
	// display area, so the template's 210 units are not the space available. The
	// list takes what is left above the anchored button row; without this the extra
	// height the shell adds below the template stays empty.
	RECT margin = {0, 0, 7, 7};
	RECT line = {0, 0, 336, 9};
	RECT button = {0, 0, 100, 14};
	RECT gap = {0, 0, 6, 6};
	RECT list = {7, 72, 343, 138};
	RECT add_current = {7, 0, 107, 14};
	RECT add_file = {112, 0, 202, 14};
	RECT remove = {207, 0, 277, 14};
	RECT foreground = {7, 0, 343, 9};

	MapDialogRect(page, &margin);
	MapDialogRect(page, &line);
	MapDialogRect(page, &button);
	MapDialogRect(page, &gap);
	MapDialogRect(page, &list);
	MapDialogRect(page, &add_current);
	MapDialogRect(page, &add_file);
	MapDialogRect(page, &remove);
	MapDialogRect(page, &foreground);

	const int current_top = client.bottom - margin.bottom - line.bottom;
	const int buttons_top = current_top - gap.bottom - button.bottom;
	int list_height = buttons_top - gap.bottom - list.top;

	// A window squeezed shorter than the template must not produce a negative
	// height: MoveWindow would then hide the list entirely.
	if (list_height < button.bottom)
		list_height = button.bottom;

	HWND box = GetDlgItem(page, IDC_CX_LIST);
	if (box)
		MoveWindow(box, list.left, list.top, list.right - list.left, list_height, TRUE);

	const struct
	{
		int id;
		const RECT *rect;
	} buttons[] = {
		{IDC_CX_ADD_CURRENT, &add_current},
		{IDC_CX_ADD_FILE, &add_file},
		{IDC_CX_REMOVE, &remove},
	};

	for (int i = 0; i < (int)(sizeof(buttons) / sizeof(buttons[0])); i++)
	{
		HWND control = GetDlgItem(page, buttons[i].id);

		if (control)
		{
			const RECT *r = buttons[i].rect;
			MoveWindow(control, r->left, buttons_top, r->right - r->left, button.bottom, TRUE);
		}
	}

	HWND line_control = GetDlgItem(page, IDC_CX_FOREGROUND);
	if (line_control)
		MoveWindow(line_control, foreground.left, current_top,
				   foreground.right - foreground.left, line.bottom, TRUE);
}

static INT_PTR CALLBACK context_proc(HWND page, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_DESTROY:
		ui_tooltip_destroy(page);
		return TRUE;

	case WM_INITDIALOG:
		return TRUE;

	case WM_SIZE:
		layout_controls(page);
		return TRUE;

	case WM_ERASEBKGND:
		// Without this the page body keeps the tab control's pixels - see
		// settings_page_erase_background.
		return settings_page_erase_background(page, (HDC)wParam) ? TRUE : FALSE;

	case WM_COMMAND:
	{
		const int control = LOWORD(wParam);
		const ContextMode list = page_list(page);

		switch (control)
		{
		// The mode is a property of the whole program, not of this list: the white
		// page's "filter only these" and the black page's are the same switch.
		case IDC_CX_MODE_ALL:
			settings_shell_apply_now(page, IDM_CONTEXT_MODE_ALL_WHITE);
			return TRUE;

		case IDC_CX_MODE_WHITE:
			settings_shell_apply_now(page, IDM_CONTEXT_MODE_WHITELIST);
			return TRUE;

		case IDC_CX_MODE_BLACK:
			settings_shell_apply_now(page, IDM_CONTEXT_MODE_BLACKLIST);
			return TRUE;

		// Two ways in, and they differ in where the program comes from: the one in
		// front right now (the polling thread already has its path, so no file
		// dialog), or a file the user picks.
		case IDC_CX_ADD_CURRENT:
			settings_shell_apply_now(page, list == CONTEXT_MODE_WHITELIST ? IDM_ONLY_CURRENT
																		 : IDM_EXCLUDE_CURRENT);
			return TRUE;

		case IDC_CX_ADD_FILE:
			settings_shell_apply_now(page, list == CONTEXT_MODE_WHITELIST ? IDM_CONTEXT_ADD_WHITE
																		 : IDM_CONTEXT_ADD_BLACK);
			return TRUE;

		case IDC_CX_REMOVE:
		{
			// Removal is by position, the same encoding the tray's list uses. When
			// the box shows the greyed "nothing added" line the index is 0 and the
			// list is empty, so the command removes nothing - which is why that
			// placeholder cannot do any harm.
			const int index = (int)SendDlgItemMessageW(page, IDC_CX_LIST, LB_GETCURSEL, 0, 0);

			if (index < 0 || index >= IDM_CONTEXT_LIST_MAX)
				return TRUE;

			settings_shell_apply_now(page, (UINT)((list == CONTEXT_MODE_WHITELIST
													   ? IDM_CONTEXT_LIST_WHITE
													   : IDM_CONTEXT_LIST_BLACK) +
												  index));
			return TRUE;
		}

		default:
			return FALSE;
		}
	}

	default:
		return FALSE;
	}
}

// Shared by the two exports below: the only difference is the list.
static HWND create_page(HINSTANCE instance, HWND parent, HWND target, ContextMode list)
{
	HWND page = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PAGE_CONTEXT), parent,
								   context_proc, 0);

	if (page)
	{
		SetWindowLongPtrW(page, GWLP_USERDATA, (LONG_PTR)target);
		SetWindowLongPtrW(page, DWLP_USER, (LONG_PTR)list);
		ShowWindow(page, SW_SHOW);
	}

	return page;
}

HWND page_whitelist_create(HINSTANCE instance, HWND parent, HWND target)
{
	return create_page(instance, parent, target, CONTEXT_MODE_WHITELIST);
}

HWND page_blacklist_create(HINSTANCE instance, HWND parent, HWND target)
{
	return create_page(instance, parent, target, CONTEXT_MODE_BLACKLIST);
}

// What each control means. The three mode radios share one hint: they are one
// setting with three answers, and repeating the difference on every radio would
// read as three separate features.
static const UiTooltipSpec CONTEXT_LIST_TIPS[] = {
	{IDC_CX_MODE_ALL, STR_TIP_MODE, 3},
	{IDC_CX_LIST, STR_TIP_LIST},
	{IDC_CX_ADD_CURRENT, STR_TIP_ADD_CURRENT},
	{IDC_CX_ADD_FILE, STR_TIP_ADD_FILE},
	{IDC_CX_REMOVE, STR_TIP_REMOVE},
};

void page_context_list_load(HWND page, const SettingsMirror *mirror)
{
	if (!page || !mirror)
		return;

	const ContextMode list = page_list(page);
	const ContextPathList *paths = list_of(mirror, list);

	apply_language(page, list);

	tick(page, IDC_CX_MODE_ALL, mirror->policy.mode == CONTEXT_MODE_ALL);
	tick(page, IDC_CX_MODE_WHITE, mirror->policy.mode == CONTEXT_MODE_WHITELIST);
	tick(page, IDC_CX_MODE_BLACK, mirror->policy.mode == CONTEXT_MODE_BLACKLIST);

	show_list(page, paths);
	show_current_program(page, mirror, paths);

	ui_tooltip_attach(page, CONTEXT_LIST_TIPS, ARRAYSIZE(CONTEXT_LIST_TIPS));
}

uint32_t page_context_list_dirty_count(HWND page, const SettingsMirror *baseline)
{
	// Every control here applies on the spot, so there is never anything pending.
	(void)page;
	(void)baseline;
	return 0;
}

void page_context_list_commit(HWND page, const SettingsMirror *baseline, HWND target)
{
	(void)page;
	(void)baseline;
	(void)target;
}
