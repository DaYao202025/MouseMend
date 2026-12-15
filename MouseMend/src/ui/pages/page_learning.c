#include "../settings_shell.h"

#include "../language.h"
#include "../ui_tooltip.h"
#include "../ui_dpi.h"
#include "../../../menu_ids.h"
#include "../../../resource.h"
#include "../../core/config.h"
#include <commctrl.h>
#include <stdlib.h>
#include <strsafe.h>

// The 自学习 page: the switch, one button's gap table, and the suggestion with its
// consequences.
//
// The detail view is a table, not a picture. The advice is one number, and what a
// user asks is "is it working, and should I change it" - a row per band of gaps,
// with the meaning spelled out beside the counts, answers that in words. A chart of
// the same numbers would answer a different question (what the distribution looks
// like) and would cost arithmetic that can be silently wrong.
//
// The bands are sixteen milliseconds wide: that is what fits a page at 96 dpi, not
// what the data can resolve. The counts in the rows are the numbers the engine
// counted, aggregated - no share, no percentage, no smoothing.

// The gap axis ends where the engine stops comparing: past THRESHOLD_MAX_VALUE
// a gap is not a decision any more, so a table row for 201..256 ms would describe
// something the program never acts on.
#define AXIS_FIRST_MS 1u
#define AXIS_LAST_MS ((uint32_t)THRESHOLD_MAX_VALUE)

// Width of one table band, in milliseconds. Sixteen keeps the whole axis at thirteen
// rows, which is under two pages; a narrower band would push the rows that matter
// off the page for no gain a reader can use.
#define TABLE_BAND_MS 16u

static LearningView view;
static SettingsMirror last_mirror;
static bool have_mirror;

static void set_text(HWND page, int control, const wchar_t *text)
{
	if (!text)
		return;

	wchar_t existing[256];
	GetDlgItemTextW(page, control, existing, ARRAYSIZE(existing));

	if (wcscmp(existing, text) != 0)
		SetDlgItemTextW(page, control, text);
}

static void tick(HWND page, int control, bool checked)
{
	if (IsDlgButtonChecked(page, control) != (checked ? BST_CHECKED : BST_UNCHECKED))
		CheckDlgButton(page, control, checked ? BST_CHECKED : BST_UNCHECKED);
}

static MouseButton selected_button(HWND page)
{
	const int index = (int)SendDlgItemMessageW(page, IDC_L_BUTTON, CB_GETCURSEL, 0, 0);

	if (index < 0 || index >= MOUSE_BUTTON_COUNT)
		return MOUSE_BUTTON_LEFT;

	return (MouseButton)index;
}

// Fill the picker once: every button is sampled, so every button can be looked at.
static void fill_picker(HWND page)
{
	HWND combo = GetDlgItem(page, IDC_L_BUTTON);

	if (!combo || SendMessageW(combo, CB_GETCOUNT, 0, 0) > 0)
		return;

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
		SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)lang_button_name((MouseButton)i));

	SendMessageW(combo, CB_SETCURSEL, 0, 0);
}

// ------------------------------------------------------------------ table ----
//
// The detail view: one row per band of gaps, with the meaning spelled out in a column.
//
// This replaced a two-panel histogram. The histogram showed the shape of the
// distribution, which is an engineer's question; what a user asks is "is it working,
// and should I change it". A table answers by listing what actually happened, and it
// costs no arithmetic that can be silently wrong - the numbers in it are the numbers
// the engine counted.
#define TABLE_BANDS ((AXIS_LAST_MS + TABLE_BAND_MS - 1) / TABLE_BAND_MS)

static HWND table_handle;

// Paging. A page is ten rows because that is what the panel shows at 96 dpi without
// scrolling; "show all" turns it off and lets the list scroll instead.
#define PAGE_ROWS 10
#define IDC_L_PAGE_TEXT 1400
#define IDC_L_PAGE_EDIT 1401
#define IDC_L_PAGE_ALL 1402
#define IDC_L_PAGE_GO 1403
#define IDC_L_ADVICE 1404

static int page_index;
static bool page_show_all;
static int page_count = 1;

static void table_set_headers(void)
{
	static const LangStringId HEAD[] = {STR_LEARNING_TABLE_RANGE, STR_LEARNING_TABLE_CHATTER,
										STR_LEARNING_TABLE_CLICKS, STR_LEARNING_TABLE_MEANING};
	static const int WIDTH[] = {80, 44, 44, 164};

	if (!table_handle)
		return;

	for (int i = 0; i < 4; i++)
	{
		wchar_t title[64];
		StringCchCopyW(title, ARRAYSIZE(title), lang_str(HEAD[i]));

		LVCOLUMNW column;
		ZeroMemory(&column, sizeof(column));
		column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
		column.fmt = LVCFMT_LEFT;
		column.cx = ui_dpi_scale(WIDTH[i]);
		column.pszText = title;

		if (ListView_GetColumnWidth(table_handle, i) > 0)
			ListView_SetColumn(table_handle, i, &column);
		else
			ListView_InsertColumn(table_handle, i, &column);
	}
}

// Enter in the page box. A press of Enter in a child dialog becomes IDOK for the
// settings window, not for this page, so the box has to catch the key itself instead
// of hoping the command arrives here.
static LRESULT CALLBACK page_edit_proc(HWND edit, UINT message, WPARAM wParam, LPARAM lParam,
                                      UINT_PTR id, DWORD_PTR ref)
{
	(void)ref;

	if (message == WM_NCDESTROY)
		RemoveWindowSubclass(edit, page_edit_proc, id);

	if (message == WM_KEYDOWN && wParam == VK_RETURN)
	{
		HWND page = GetParent(edit);

		if (page)
			SendMessageW(page, WM_COMMAND, MAKEWPARAM(IDC_L_PAGE_GO, BN_CLICKED),
						 (LPARAM)GetDlgItem(page, IDC_L_PAGE_GO));

		return 0;
	}

	return DefSubclassProc(edit, message, wParam, lParam);
}

static void table_create(HWND page)
{
	// The page dialog is destroyed when the settings window closes, and this static
	// keeps the old handle across that. A fresh page then found it non-NULL and
	// skipped creating a table it no longer had - which is why the table appeared
	// once and was missing from the second open on.
	if (table_handle && !IsWindow(table_handle))
		table_handle = NULL;

	if (table_handle || !page)
		return;

	table_handle = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
								   WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL |
									   LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
								   0, 0, 0, 0, page, NULL, NULL, NULL);

	if (!table_handle)
		return;

	ListView_SetExtendedListViewStyle(table_handle, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

	HFONT font = (HFONT)SendMessageW(page, WM_GETFONT, 0, 0);

	if (font)
		SendMessageW(table_handle, WM_SETFONT, (WPARAM)font, TRUE);

	table_set_headers();

	// The paging row is created here rather than in the template: it belongs to the
	// table, and the table itself is created at runtime.
	CreateWindowExW(0, L"Static", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
				   0, 0, 0, 0, page, (HMENU)(INT_PTR)IDC_L_PAGE_TEXT, NULL, NULL);
	CreateWindowExW(WS_EX_CLIENTEDGE, L"Edit", L"",
				   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_CENTER, 0, 0, 0, 0, page,
				   (HMENU)(INT_PTR)IDC_L_PAGE_EDIT, NULL, NULL);
	CreateWindowExW(0, L"Button", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0,
				   page, (HMENU)(INT_PTR)IDC_L_PAGE_ALL, NULL, NULL);
	CreateWindowExW(0, L"Button", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 0, 0,
				   page, (HMENU)(INT_PTR)IDC_L_PAGE_GO, NULL, NULL);
	CreateWindowExW(0, L"Static", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
				   0, 0, 0, 0, page, (HMENU)(INT_PTR)IDC_L_ADVICE, NULL, NULL);

	HWND edit = GetDlgItem(page, IDC_L_PAGE_EDIT);

	if (font)
	{
		SendDlgItemMessageW(page, IDC_L_PAGE_TEXT, WM_SETFONT, (WPARAM)font, TRUE);
		SendDlgItemMessageW(page, IDC_L_PAGE_ALL, WM_SETFONT, (WPARAM)font, TRUE);
		SendDlgItemMessageW(page, IDC_L_PAGE_GO, WM_SETFONT, (WPARAM)font, TRUE);
		SendDlgItemMessageW(page, IDC_L_ADVICE, WM_SETFONT, (WPARAM)font, TRUE);

		if (edit)
			SendMessageW(edit, WM_SETFONT, (WPARAM)font, TRUE);

	if (edit)
		SetWindowSubclass(edit, page_edit_proc, 1, 0);
	}
}

static void table_fill(const SettingsMirror *mirror, MouseButton button)
{
	if (!table_handle || !mirror)
		return;

	ListView_DeleteAllItems(table_handle);

	const uint32_t threshold = mirror->snapshot.thresholds[button];

	// Two passes: the count decides the page count and clamps the current page, the
	// second fills only the visible slice.
	int rows = 0;

	for (uint32_t first = AXIS_FIRST_MS; first <= AXIS_LAST_MS; first += TABLE_BAND_MS)
	{
		uint32_t last = first + TABLE_BAND_MS - 1;

		if (last > AXIS_LAST_MS)
			last = AXIS_LAST_MS;

		uint32_t total_in_band = 0;

		for (uint32_t ms = first; ms <= last; ms++)
			total_in_band += view.chatter[ms - 1] + view.clicks[ms - 1];

		if (total_in_band > 0)
			rows++;
	}

	page_count = (rows + PAGE_ROWS - 1) / PAGE_ROWS;

	if (page_count < 1)
		page_count = 1;

	if (page_index >= page_count)
		page_index = page_count - 1;

	if (page_index < 0)
		page_index = 0;

	const int first_row = page_show_all ? 0 : page_index * PAGE_ROWS;
	const int last_row = page_show_all ? rows : first_row + PAGE_ROWS;

	int row = 0;

	for (uint32_t first = AXIS_FIRST_MS; first <= AXIS_LAST_MS; first += TABLE_BAND_MS)
	{
		uint32_t last = first + TABLE_BAND_MS - 1;

		if (last > AXIS_LAST_MS)
			last = AXIS_LAST_MS;

		uint32_t chatter = 0;
		uint32_t clicks = 0;

		for (uint32_t ms = first; ms <= last; ms++)
		{
			chatter += view.chatter[ms - 1];
			clicks += view.clicks[ms - 1];
		}

		// Empty bands are left out: a row of zeroes is not information, and thirteen of
		// them push the rows that matter off the visible part of the list.
		if (chatter == 0 && clicks == 0)
			continue;

		if (row < first_row || row >= last_row)
		{
			row++;
			continue;
		}

		// What happened to this band, in words - decided by where the threshold falls, not
		// by which classes happen to be present.
		//
		// The first version keyed on "does this band hold both chatter and clicks", which
		// labelled almost every row "both in one band" and said nothing: the two classes
		// coexist across the whole axis, because the class describes the press *before*
		// this gap, not this gap. The question a reader has is "was this band held back
		// or let through, and was that the right call", and the threshold answers it.
		//
		// The counts still matter inside that answer: clicks inside the blocked zone were
		// eaten, chatter outside it was let through. Those are the two numbers that say
		// whether the current setting is costing the user anything.
		LangStringId meaning;
		uint32_t highlighted = 0;

		if (first <= threshold && last > threshold)
			meaning = STR_LEARNING_MEANING_MIXED;
		else if (last <= threshold)
		{
			meaning = (clicks > 0) ? STR_LEARNING_MEANING_HIT : STR_LEARNING_MEANING_BLOCKED;
			highlighted = clicks;
		}
		else
		{
			meaning = (chatter > 0) ? STR_LEARNING_MEANING_OPEN : STR_LEARNING_MEANING_OK;
			highlighted = chatter;
		}

		wchar_t range[32];
		StringCchPrintfW(range, ARRAYSIZE(range), L"%u-%u", (unsigned)first, (unsigned)last);

		wchar_t chatter_text[16];
		StringCchPrintfW(chatter_text, ARRAYSIZE(chatter_text), L"%u", (unsigned)chatter);

		wchar_t clicks_text[16];
		StringCchPrintfW(clicks_text, ARRAYSIZE(clicks_text), L"%u", (unsigned)clicks);

		LVITEMW item;
		ZeroMemory(&item, sizeof(item));
		item.mask = LVIF_TEXT;
		item.iItem = row - first_row;
		item.pszText = range;

		const int index = ListView_InsertItem(table_handle, &item);

		if (index < 0)
			continue;

		// One format call for all five: three of the sentences carry a number, two do not,
		// and passing an unused argument is what printf does anyway.
		wchar_t meaning_text[192];
		StringCchPrintfW(meaning_text, ARRAYSIZE(meaning_text), lang_str(meaning),
						 (unsigned)highlighted);

		ListView_SetItemText(table_handle, index, 1, chatter_text);
		ListView_SetItemText(table_handle, index, 2, clicks_text);
		ListView_SetItemText(table_handle, index, 3, meaning_text);

		row++;
	}
}

static void render(HWND page, const SettingsMirror *mirror)
{
	if (!page || !mirror)
		return;

	const MouseButton button = selected_button(page);
	const uint32_t threshold = mirror->snapshot.thresholds[button];
	const uint32_t suggested = mirror->advice.suggested_ms[button];
	const bool learning_on = mirror->prefs.learning_enabled;

	tick(page, IDC_L_ENABLE, learning_on);

	// The chart's data: one call, one button, including the consequences of the
	// candidate value the page is showing.
	if (!settings_shell_learning_view(GetParent(page), (int)button, suggested, &view))
		memset(&view, 0, sizeof(view));

	wchar_t text[256];

	// Copied out of lang_format_ms(): it returns a pointer into one shared buffer per
	// language, so two calls in the same expression would both print the second value.
	wchar_t ms_current[32];
	StringCchCopyW(ms_current, ARRAYSIZE(ms_current), lang_format_ms((int)threshold));

	wchar_t ms_suggested[32];
	StringCchCopyW(ms_suggested, ARRAYSIZE(ms_suggested), lang_format_ms((int)suggested));

	if (suggested > 0)
		StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_VALUES_FMT), ms_current,
						 ms_suggested);
	else if (mirror->advice.samples[button] < LEARNING_MIN_SAMPLES)
		StringCchCopyW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_NO_ADVICE));
	else
		// Enough evidence and still no number: the two populations overlap. Saying "not
		// enough samples" here was wrong and sent the reader looking for a wait that
		// would never end.
		StringCchCopyW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_NO_SAFE_VALUE));

	set_text(page, IDC_L_VALUES, text);

	const uint32_t total = view.chatter_total + view.clicks_total;
	StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_SAMPLES_FMT),
					 (unsigned)total, (unsigned)view.chatter_total, (unsigned)view.clicks_total);
	set_text(page, IDC_L_SAMPLES, text);

	// The "with X ms: N more blocked, M kept" line used to be written here, into a
	// control that every layout hid. The table says the same thing per band - "held
	// back, but N real clicks eaten" - which is both visible and more precise than a
	// single total. The numbers stay in the data feed (LearningView keeps
	// would_block / would_unblock) so a future view can use them without re-deriving.

	// Adopt is a program-wide action (the tray's "adopt all"), so it is enabled by
	// any of the three buttons the tray shows - not only by the one on display.
	bool adoptable = false;

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		if (i == MOUSE_BUTTON_X1 || i == MOUSE_BUTTON_X2)
			continue;

		if (mirror->advice.suggested_ms[i] > 0)
			adoptable = true;
	}

	EnableWindow(GetDlgItem(page, IDC_L_ADOPT), adoptable ? TRUE : FALSE);

	// The table is the detail view now, so it is rebuilt whenever the numbers can have
	// changed: a stale row would be a wrong number, not a stale picture.
	table_fill(mirror, button);

	// The pager is part of the table, so it is refreshed with it.
	wchar_t pager[96];
	StringCchPrintfW(pager, ARRAYSIZE(pager), lang_str(STR_LEARNING_PAGE_FMT),
					 (unsigned)(page_index + 1), (unsigned)page_count);
	set_text(page, IDC_L_PAGE_TEXT,
			  page_show_all ? lang_str(STR_LEARNING_ALL_SHOWN) : pager);
	set_text(page, IDC_L_PAGE_GO, lang_str(STR_LEARNING_JUMP));

	// What adopting would do, in one line under the buttons: the buttons are the only
	// place this decision is taken, so the number has to be next to them.
	if (suggested > 0)
	{
		StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_ADVICE_FMT), ms_current,
						 ms_suggested);
		set_text(page, IDC_L_ADVICE, text);
	}
	else
		set_text(page, IDC_L_ADVICE, lang_str(STR_LEARNING_ADVICE_NONE));
	set_text(page, IDC_L_PAGE_ALL,
			  lang_str(page_show_all ? STR_LEARNING_SHOW_ONE : STR_LEARNING_SHOW_ALL));

	HWND pager_edit = GetDlgItem(page, IDC_L_PAGE_EDIT);

	if (pager_edit)
		EnableWindow(pager_edit, page_show_all ? FALSE : TRUE);
}

static void apply_language(HWND page)
{
	set_text(page, IDC_L_BUTTON_LABEL, lang_str(STR_LOG_COL_BUTTON));
	set_text(page, IDC_L_ENABLE, lang_str(STR_LEARNING_ENABLE));
	set_text(page, IDC_L_ADOPT, lang_str(STR_ADOPT_LEARNING));
	set_text(page, IDC_L_CLEAR, lang_str(STR_LEARNING_CLEAR));

	// Column titles live in the control, not in a dialog template, so a language
	// change has to set them again.
	table_set_headers();

	// The picker's items are button names; a language change has to rebuild them.
	HWND combo = GetDlgItem(page, IDC_L_BUTTON);

	if (combo)
	{
		const int selected = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
		SendMessageW(combo, CB_RESETCONTENT, 0, 0);

		for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
			SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)lang_button_name((MouseButton)i));

		SendMessageW(combo, CB_SETCURSEL, selected < 0 ? 0 : selected, 0);
	}
}

// The shell stretches this page to the tab's display area; a dialog keeps its
// controls where the template put them, so the space below the chart used to be
// dead. The chart takes it and the legend stays anchored to the button row.
static int dlu_px(HWND page, int units)
{
	RECT r = {0, 0, 0, units};
	MapDialogRect(page, &r);
	return r.bottom - r.top;
}

static void layout_controls(HWND page)
{
	RECT client;
	GetClientRect(page, &client);

	if (client.right <= 0 || client.bottom <= 0)
		return;

	RECT margin = {0, 0, 7, 2};
	RECT button = {0, 0, 126, 14};
	RECT line = {0, 0, 336, 9};
	RECT panel = {7, 46, 343, 128}; // the area the table and its two bands live in
	RECT adopt = {7, 0, 95, 14};
	RECT clear = {99, 0, 183, 14};

	MapDialogRect(page, &margin);
	MapDialogRect(page, &button);
	MapDialogRect(page, &line);
	MapDialogRect(page, &panel);
	MapDialogRect(page, &adopt);
	MapDialogRect(page, &clear);

	const int buttons_top = client.bottom - margin.bottom - button.bottom;

	// One line between the table and the advice: page info, jump box, show-all.
	// The row sits at the bottom of the page. Anchoring it to the buttons instead left
	// about seventy pixels of white underneath and cost the table the height it
	// needed for its tenth row.
	// Two fixed bands instead of one chain of derived positions. The table gets 230
	// pixels and fills them exactly - no margin, no content-dependent sizing, so it
	// does not get shorter on a page that holds fewer rows. The band below gets 60 for
	// the advice line and the pager, and nothing has to be computed from what is left.
	const int band_table_height = 230;
	const int band_table_top = panel.top;
	const int band_row_top = band_table_top + band_table_height;

	if (table_handle)
	{
		MoveWindow(table_handle, panel.left, band_table_top, panel.right - panel.left,
				   band_table_height, TRUE);

		// The last column takes whatever is left, so the table never hides a horizontal
		// scrollbar under its own right edge.
		RECT table_client;
		GetClientRect(table_handle, &table_client);

		int used = 0;

		for (int column = 0; column < 3; column++)
			used += ListView_GetColumnWidth(table_handle, column);

		int fill = table_client.right - used - GetSystemMetrics(SM_CXVSCROLL) - 2;

		if (fill < ui_dpi_scale(90))
			fill = ui_dpi_scale(90);

		ListView_SetColumnWidth(table_handle, 3, fill);
	}

	const int pager_h = 28;
	const int advice_h = 18;
	// Buttons first, the sentence they act on underneath it, five pixels clear.
	const int pager_top = band_row_top + 2;
	const int advice_top = pager_top + pager_h + 5;

	HWND advice = GetDlgItem(page, IDC_L_ADVICE);
	HWND adopt_button = GetDlgItem(page, IDC_L_ADOPT);
	HWND clear_button = GetDlgItem(page, IDC_L_CLEAR);
	HWND pager_text = GetDlgItem(page, IDC_L_PAGE_TEXT);
	HWND pager_edit = GetDlgItem(page, IDC_L_PAGE_EDIT);
	HWND pager_go = GetDlgItem(page, IDC_L_PAGE_GO);
	HWND pager_all = GetDlgItem(page, IDC_L_PAGE_ALL);

	if (advice)
		MoveWindow(advice, panel.left, advice_top, panel.right - panel.left, advice_h, TRUE);

	if (pager_text)
		MoveWindow(pager_text, panel.left, pager_top, 95, pager_h, TRUE);

	if (pager_edit)
		MoveWindow(pager_edit, panel.left + 100, pager_top, 50, pager_h, TRUE);

	if (pager_go)
		MoveWindow(pager_go, panel.left + 155, pager_top, 60, pager_h, TRUE);

	if (pager_all)
		MoveWindow(pager_all, panel.left + 220, pager_top, 90, pager_h, TRUE);

	const int panel_right = panel.left + (panel.right - panel.left);

	if (clear_button)
		MoveWindow(clear_button, panel_right - 120, pager_top, 120, pager_h, TRUE);

	if (adopt_button)
		MoveWindow(adopt_button, panel_right - 125 - 140, pager_top, 140, pager_h, TRUE);
}

static INT_PTR CALLBACK learning_proc(HWND page, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_DESTROY:
		ui_tooltip_destroy(page);
		// The control dies with the page; the handle must not outlive it.
		table_handle = NULL;
		return TRUE;

	case WM_INITDIALOG:
		// The chart state is process-wide, and this page is rebuilt every time the
		// settings window opens. Without this reset the first paint of a second
		// session would draw the previous session's threshold and advice markers,
		// which look like real data but belong to a window that is already gone.
		have_mirror = false;
		fill_picker(page);
		table_create(page);

		return TRUE;

	case WM_SIZE:
		layout_controls(page);
		return TRUE;

	case WM_ERASEBKGND:
		// Without this the page body keeps the tab control's pixels - see
		// settings_page_erase_background.
		return settings_page_erase_background(page, (HDC)wParam) ? TRUE : FALSE;

	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_L_ENABLE:
			// The switch is a real action (it starts or stops a thread and loads the
			// saved samples), so it applies now. If it fails, the reload puts the
			// box back where it was - the page never keeps a state of its own.
			settings_shell_apply_now(page, IDM_TOGGLE_LEARNING);
			return TRUE;

		case IDC_L_BUTTON:
			if (HIWORD(wParam) == CBN_SELCHANGE && have_mirror)
			{
				render(page, &last_mirror);
			}

			return TRUE;

		case IDC_L_ADOPT:
			// The tray's own command: it adopts every button the menu shows, which
			// is what the button's wording says ("adopt all").
			settings_shell_apply_now(page, IDM_ADOPT_LEARNING);
			return TRUE;

		case IDC_L_PAGE_ALL:
			page_show_all = !page_show_all;
			page_index = 0;

			if (have_mirror)
				render(page, &last_mirror);

			return TRUE;

		case IDC_L_PAGE_GO:
		{
			// Typing never navigates. Enter and this button are the only two ways in,
			// and both validate first: a page number that cannot exist gets a message
			// instead of a silent clamp, because landing somewhere else hides the typo.
			wchar_t typed[8];
			GetDlgItemTextW(page, IDC_L_PAGE_EDIT, typed, ARRAYSIZE(typed));

			int wanted = 0;
			bool digits = (typed[0] != 0);

			for (int i = 0; typed[i]; i++)
			{
				if (typed[i] < L'0' || typed[i] > L'9')
				{
					digits = false;
					break;
				}

				wanted = wanted * 10 + (typed[i] - L'0');
			}

			if (!digits || wanted < 1 || wanted > page_count)
			{
				wchar_t text[192];
				StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_PAGE_INVALID),
								 (unsigned)page_count);
				MessageBoxW(page, text, lang_str(STR_LEARNING_PAGE_BAD_TITLE),
							MB_OK | MB_ICONINFORMATION);

				SetFocus(GetDlgItem(page, IDC_L_PAGE_EDIT));
				SendDlgItemMessageW(page, IDC_L_PAGE_EDIT, EM_SETSEL, 0, -1);
				return TRUE;
			}

			if (wanted - 1 != page_index)
			{
				page_index = wanted - 1;

				if (have_mirror)
					render(page, &last_mirror);
			}

			return TRUE;
		}

		case IDC_L_CLEAR:
			// Irreversible: the command asks for confirmation itself.
			settings_shell_apply_now(page, IDM_RESET_LEARNING);
			return TRUE;

		default:
			return FALSE;
		}

	default:
		return FALSE;
	}
}

HWND page_learning_create(HINSTANCE instance, HWND parent, HWND target)
{
	HWND page = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PAGE_LEARNING), parent,
								   learning_proc, 0);

	if (page)
	{
		SetWindowLongPtrW(page, GWLP_USERDATA, (LONG_PTR)target);
		ShowWindow(page, SW_SHOW);
	}

	return page;
}

// What each control means. The table is the one thing here a caption cannot carry:
// four columns of numbers need a sentence to say what they are, and that sentence is
// the difference between "a list" and "an answer".
static const UiTooltipSpec LEARNING_TIPS[] = {
	{IDC_L_ENABLE, STR_TIP_LEARN},
	// Deliberately no entry for the table: a tooltip with TTF_SUBCLASS subclasses the
	// control to track the pointer, and a list view needs those messages itself for
	// selection and hover. The column headers already say what a tip would repeat.
	{IDC_L_ADOPT, STR_TIP_ADOPT},
	{IDC_L_CLEAR, STR_TIP_LEARN_CLEAR},
};

void page_learning_load(HWND page, const SettingsMirror *mirror)
{
	if (!page || !mirror)
		return;

	apply_language(page);

	// A copy, because the picker can change without the shell collecting again.
	last_mirror = *mirror;
	have_mirror = true;

	render(page, mirror);

	ui_tooltip_attach(page, LEARNING_TIPS, ARRAYSIZE(LEARNING_TIPS));
}

uint32_t page_learning_dirty_count(HWND page, const SettingsMirror *baseline)
{
	// Nothing here is a draft: the switch, adopt and clear all apply on the spot.
	(void)page;
	(void)baseline;
	return 0;
}

void page_learning_commit(HWND page, const SettingsMirror *baseline, HWND target)
{
	(void)page;
	(void)baseline;
	(void)target;
}
