#include "../settings_shell.h"

#include "../chart.h"
#include "../language.h"
#include "../ui_dpi.h"
#include "../../../menu_ids.h"
#include "../../../resource.h"
#include "../../core/config.h"
#include <commctrl.h>
#include <strsafe.h>

// The 自学习 page: the switch, one button's two histograms, and the suggestion with
// its consequences.
//
// What the chart is for: the advice is one number, and a number cannot show why it
// is that number. Two shapes can - a spike near zero (a switch bouncing) and a
// floor a hand produces are different pictures, and the gap between them is where
// the threshold belongs. The two rows are drawn separately and over a shared scale
// because they are two populations, not two parts of one total; stacking them would
// add clicks to bounces and mean nothing.
//
// Three constraints from the design, all of them about not costing the program
// anything: GDI only (no library), painted into a memory DC (no flicker), and only
// when the data actually changed (not on the state timer).

// The axis. Past THRESHOLD_MAX_VALUE a gap is not a decision any more - the engine
// never compares against it - so drawing 201..256 ms would add a flat tail that
// looks like data and answers nothing.
#define AXIS_FIRST_MS 1u
#define AXIS_LAST_MS ((uint32_t)THRESHOLD_MAX_VALUE)

// Gap between the two rows, in 96 dpi pixels: the rows themselves divide whatever
// height the control was given, so that part needs no constant.
#define ROW_GAP 8

// The shell is a singleton and pages are never destroyed, so file scope is where the
// last collected state lives. Both are statics because a SettingsMirror carries a
// ~65 KB ContextPolicy and two of them on the stack is a C6262.
static LearningView view;
static SettingsMirror last_mirror;
static bool have_mirror;
// What the chart currently shows, so an unchanged picture is not repainted.
typedef struct
{
	uint64_t sequence;	// advice.seq: recomputed evidence
	uint32_t button;	// which histogram is on screen
	uint32_t threshold; // the black marker
	uint32_t suggested; // the green marker
	uint32_t total;		// samples, so a recompute with the same advice still repaints
} ChartSignature;

static ChartSignature drawn_signature;

static bool signature_equal(const ChartSignature *a, const ChartSignature *b)
{
	return a->sequence == b->sequence && a->button == b->button &&
		   a->threshold == b->threshold && a->suggested == b->suggested &&
		   a->total == b->total;
}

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

// ---------------------------------------------------------------- painting ---

// A dotted vertical line over both rows: the threshold in force, or the suggestion
static void draw_marker(HDC dc, int width, int height, int x, COLORREF colour)
{
	if (!dc || x < 0 || x >= width)
		return;

	HPEN pen = CreatePen(PS_DOT, 1, colour);

	if (!pen)
		return;

	HGDIOBJ old = SelectObject(dc, pen);
	MoveToEx(dc, x, 0, NULL);
	LineTo(dc, x, height);
	SelectObject(dc, old);
	DeleteObject(pen);
}

static void paint_chart(const DRAWITEMSTRUCT *item)
{
	if (!item)
		return;

	const int width = (int)(item->rcItem.right - item->rcItem.left);
	const int height = (int)(item->rcItem.bottom - item->rcItem.top);

	if (width <= 0 || height <= 0)
		return;

	HDC target = item->hDC;
	HDC memory = CreateCompatibleDC(target);
	HBITMAP bitmap = memory ? CreateCompatibleBitmap(target, width, height) : NULL;
	HGDIOBJ old_bitmap = NULL;
	bool buffered = false;

	// The double buffer is an optimisation, not a requirement: if it cannot be
	// created the chart is drawn straight onto the target. SelectObject is part of
	// "cannot be created" - a DC without the bitmap in it would swallow every
	// drawing call and BltBlt back a blank rectangle, which looks like "the chart
	// found no samples" instead of "GDI is exhausted".
	if (memory && bitmap)
	{
		old_bitmap = SelectObject(memory, bitmap);
		buffered = (old_bitmap != NULL && old_bitmap != HGDI_ERROR);
	}

	HDC dc = buffered ? memory : target;

	RECT all = {0, 0, width, height};
	FillRect(dc, &all, GetSysColorBrush(COLOR_WINDOW));

	// One scale for both rows, so their heights can be compared: a row scaled to its
	// own peak would make 2 bounces look as tall as 40 clicks.
	uint32_t peak = 0;

	for (int i = 0; i < SIGNAL_RING_BUCKET_COUNT; i++)
	{
		if (view.chatter[i] > peak)
			peak = view.chatter[i];

		if (view.clicks[i] > peak)
			peak = view.clicks[i];
	}

	const uint32_t scale = chart_nice_ceiling(peak);

	// The rows fill whatever height the control has: the control is a dialog unit
	// box and grows with the DPI, while these two numbers are pixels. Splitting the
	// measured height keeps the chart the same shape at 120 and 144 dpi instead of
	// leaving it stuck at its 96 dpi size in the top two thirds of the box.
	const int gap = ui_dpi_scale(ROW_GAP);
	int row_height = (height - gap) / 2;

	if (row_height < 1)
		row_height = 1;

	const int chatter_bottom = row_height;
	const int clicks_top = row_height + gap;
	const int clicks_bottom = clicks_top + row_height;

	HBRUSH chatter_brush = CreateSolidBrush(RGB(192, 64, 64));
	HBRUSH click_brush = CreateSolidBrush(RGB(64, 96, 160));

	for (uint32_t ms = AXIS_FIRST_MS; ms <= AXIS_LAST_MS; ms++)
	{
		const uint32_t index = ms - 1;

		if (index >= SIGNAL_RING_BUCKET_COUNT)
			break;

		const int x = chart_x_for_ms(ms, AXIS_FIRST_MS, AXIS_LAST_MS, width);
		const int next = chart_x_for_ms(ms + 1, AXIS_FIRST_MS, AXIS_LAST_MS, width);
		const int bar_width = (next > x) ? next - x : 1;

		const int chatter_height = chart_bar_height(view.chatter[index], scale, row_height);

		if (chatter_height > 0 && chatter_brush)
		{
			RECT bar = {x, chatter_bottom - chatter_height, x + bar_width, chatter_bottom};
			FillRect(dc, &bar, chatter_brush);
		}

		const int click_height = chart_bar_height(view.clicks[index], scale, row_height);

		if (click_height > 0 && click_brush)
		{
			RECT bar = {x, clicks_bottom - click_height, x + bar_width, clicks_bottom};
			FillRect(dc, &bar, click_brush);
		}
	}

	if (chatter_brush)
		DeleteObject(chatter_brush);

	if (click_brush)
		DeleteObject(click_brush);

	// Baselines: an empty row has to look empty, not broken.
	HPEN line_pen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DSHADOW));
	HGDIOBJ old_pen = line_pen ? SelectObject(dc, line_pen) : NULL;

	if (line_pen)
	{
		MoveToEx(dc, 0, chatter_bottom, NULL);
		LineTo(dc, width, chatter_bottom);
		MoveToEx(dc, 0, clicks_bottom, NULL);
		LineTo(dc, width, clicks_bottom);
		SelectObject(dc, old_pen);
		DeleteObject(line_pen);
	}

	// The two values the picture exists to compare: the threshold in force and the
	// one the samples would support. Drawn over both rows because they apply to both.
	//
	// Guarded by have_mirror: the first paint can arrive before the first load (the
	// page is shown, then filled), and without the guard that frame would draw a
	// "current threshold 0" line pinned to the left edge and look like data.
	if (have_mirror)
	{
		const MouseButton button = selected_button(GetParent(item->hwndItem));
		const uint32_t threshold = last_mirror.snapshot.thresholds[button];
		const uint32_t suggested = last_mirror.advice.suggested_ms[button];

		draw_marker(dc, width, height,
					chart_x_for_ms(threshold, AXIS_FIRST_MS, AXIS_LAST_MS, width), RGB(0, 0, 0));

		if (suggested > 0)
			draw_marker(dc, width, height,
						chart_x_for_ms(suggested, AXIS_FIRST_MS, AXIS_LAST_MS, width),
						RGB(0, 130, 60));
	}

	if (buffered)
		BitBlt(target, 0, 0, width, height, memory, 0, 0, SRCCOPY);

	if (memory)
	{
		if (bitmap)
		{
			// Only the DC that still holds it needs the restore; deleting a bitmap
			// that is selected into a DC fails, so the order is not optional.
			if (buffered)
				SelectObject(memory, old_bitmap);

			DeleteObject(bitmap);
		}

		DeleteDC(memory);
	}
}

// ------------------------------------------------------------------ render ---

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
	else
		StringCchCopyW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_NO_ADVICE));

	set_text(page, IDC_L_VALUES, text);

	const uint32_t total = view.chatter_total + view.clicks_total;
	StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_SAMPLES_FMT),
					 (unsigned)total, (unsigned)view.chatter_total, (unsigned)view.clicks_total);
	set_text(page, IDC_L_SAMPLES, text);

	// What the suggestion would do to these very samples. Silent when there is
	// nothing to say: a "0 more blocked, 0 kept" line would read like a measurement
	// instead of an absence of one.
	if (!learning_on)
		set_text(page, IDC_L_SHADOW, lang_str(STR_LEARNING_OFF_HINT));
	else if (suggested > 0)
	{
		StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_LEARNING_SHADOW_FMT), ms_suggested,
						 (unsigned)view.would_block, (unsigned)view.would_unblock);
		set_text(page, IDC_L_SHADOW, text);
	}
	else
		set_text(page, IDC_L_SHADOW, L"");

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

	// Repaint only when the picture would differ: this runs on every state message,
	// and repainting an unchanged chart throws away the user's eye position for no
	// reason.
	// Compared field by field, not XORed into one number. An XOR of shifted fields
	// collides whenever one field grows as another shrinks - and "threshold 40 ->
	// 41 while the suggestion goes 41 -> 40" is exactly the kind of small step this
	// page exists to show. A signature that misses it would leave the two marker
	// lines where they were, which is worse than repainting too often.
	ChartSignature next;
	next.sequence = mirror->advice.seq;
	next.button = (uint32_t)button;
	next.threshold = threshold;
	next.suggested = suggested;
	next.total = total;

	if (!signature_equal(&next, &drawn_signature))
	{
		drawn_signature = next;
		InvalidateRect(GetDlgItem(page, IDC_L_CHART), NULL, TRUE);
	}
}

static void apply_language(HWND page)
{
	set_text(page, IDC_L_BUTTON_LABEL, lang_str(STR_LOG_COL_BUTTON));
	set_text(page, IDC_L_CHATTER, lang_str(STR_LEARNING_CHART_CHATTER));
	set_text(page, IDC_L_CLICKS, lang_str(STR_LEARNING_CHART_CLICK));
	set_text(page, IDC_L_ENABLE, lang_str(STR_LEARNING_ENABLE));
	set_text(page, IDC_L_ADOPT, lang_str(STR_ADOPT_LEARNING));
	set_text(page, IDC_L_CLEAR, lang_str(STR_LEARNING_CLEAR));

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

static INT_PTR CALLBACK learning_proc(HWND page, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_INITDIALOG:
		fill_picker(page);
		return TRUE;

	case WM_ERASEBKGND:
		// Without this the page body keeps the tab control's pixels - see
		// settings_page_erase_background.
		return settings_page_erase_background(page, (HDC)wParam) ? TRUE : FALSE;

	case WM_DRAWITEM:
	{
		const DRAWITEMSTRUCT *item = (const DRAWITEMSTRUCT *)lParam;

		if (item && item->CtlID == IDC_L_CHART)
		{
			paint_chart(item);
			return TRUE;
		}

		return FALSE;
	}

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
				ZeroMemory(&drawn_signature, sizeof(drawn_signature));
				render(page, &last_mirror);
			}

			return TRUE;

		case IDC_L_ADOPT:
			// The tray's own command: it adopts every button the menu shows, which
			// is what the button's wording says ("adopt all").
			settings_shell_apply_now(page, IDM_ADOPT_LEARNING);
			return TRUE;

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

void page_learning_load(HWND page, const SettingsMirror *mirror)
{
	if (!page || !mirror)
		return;

	apply_language(page);

	// A copy, because the picker can change without the shell collecting again.
	last_mirror = *mirror;
	have_mirror = true;

	render(page, mirror);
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
