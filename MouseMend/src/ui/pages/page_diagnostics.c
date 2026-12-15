#include "../settings_shell.h"

#include "../language.h"
#include "../log_format.h"
#include "../ui_dpi.h"
#include "../ui_tooltip.h"
#include "../../../menu_ids.h"
#include "../../../resource.h"
#include <commctrl.h>
#include <strsafe.h>

// The 诊断 page.
//
// Nothing here is a setting, so nothing here is drafted: the page shows what the
// program is doing and offers the two actions that belong next to that answer.
// Both of them apply immediately (the design's §14.4 list), which is why they are
// plain buttons rather than something that waits for 确定.
//
// Where the data comes from:
//
//   * the summary - from the same AppSnapshot every other view uses, rendered by
//     log_format_diagnostics_summary() so the wording is unit tested;
//   * the event list - from the always-on EventHistory ring, the same one the
//     check-up window's live pane reads. It is not a second recorder.
//
// The page asks the shell for the ring (settings_shell_copy_events) instead of
// reaching into the application: pages never touch engine state, and the shell is
// the only thing that knows how to get there.

#define DIAG_TIMER_ID 1

// Half a second: fast enough that a click appears while the user is still looking
// at the mouse, slow enough that reading a 96 entry ring twenty times a second is
// not what the UI thread spends its time on.
#define DIAG_REFRESH_MS 500

// The same budget the check-up window's panes use. One settings window exists at a
// time and the pages are never destroyed, so file scope is a safe place for the
// two buffers and the revision marker - and they must survive between messages,
// which is the whole point of remembering the revision.
#define DIAG_LOG_CHARS 16384
#define DIAG_SUMMARY_CHARS 1024

static uint64_t last_revision;

// The fixed pitch font the two panes use. Created in WM_INITDIALOG, deleted in
// WM_DESTROY: WM_SETFONT leaves ownership with the caller.
static HFONT font_handle;
static wchar_t log_text[DIAG_LOG_CHARS];
static wchar_t log_crlf[DIAG_LOG_CHARS];
static wchar_t summary_text[DIAG_SUMMARY_CHARS];
static wchar_t summary_crlf[DIAG_SUMMARY_CHARS];

static void set_text(HWND page, int control, const wchar_t *text)
{
	if (!text)
		return;

	wchar_t existing[DIAG_SUMMARY_CHARS];
	GetDlgItemTextW(page, control, existing, ARRAYSIZE(existing));

	if (wcscmp(existing, text) != 0)
		SetDlgItemTextW(page, control, text);
}

// The summary block. Rewritten only when the text really differs: this runs twice a
// second, and re-setting identical text in an edit control makes the caret and the
// scroll position jump for no reason.
static void show_summary(HWND page, const AppSnapshot *snapshot)
{
	if (!snapshot)
		return;

	log_format_diagnostics_summary(snapshot, summary_text, ARRAYSIZE(summary_text));
	log_format_lf_to_crlf(summary_text, summary_crlf, ARRAYSIZE(summary_crlf));
	set_text(page, IDC_D_STATS, summary_crlf);
}

// The event list. Skipped unless the ring changed, which is the rule the check-up
// window's live pane learned the hard way: rewriting a pane ten times a second
// with the same text makes it flicker and throws away the scroll position.
static void show_events(HWND page, const SettingsEvents *events)
{
	if (!events || events->revision == last_revision)
		return;

	log_format_live_pane(&events->snapshot, events->entries, events->count, log_text,
						 ARRAYSIZE(log_text));
	log_format_lf_to_crlf(log_text, log_crlf, ARRAYSIZE(log_crlf));

	set_text(page, IDC_D_LOG, log_crlf);
	last_revision = events->revision;
}

// One pass over both halves. The summary is refreshed every time (it is a handful
// of numbers), the list only when the ring moved.
static void refresh(HWND page)
{
	HWND shell = GetParent(page);
	SettingsEvents events;

	// A failed copy means the hook is writing at this instant. Keep what is on
	// screen: showing an empty list would read as "nothing is happening".
	if (!shell || !settings_shell_copy_events(shell, &events))
		return;

	show_summary(page, &events.snapshot);
	show_events(page, &events);
}

static void apply_language(HWND page)
{
	// The two buttons reuse the tray's own wording: the same action under two
	// names in two places is how a user concludes they are two features.
	set_text(page, IDC_D_EXPORT, lang_str(STR_EXPORT_SUPPORT));
	set_text(page, IDC_D_OPEN_LOG, lang_str(STR_OPEN_LOG_FOLDER));
	set_text(page, IDC_D_RESET_STATS, lang_str(STR_RESET_STATS));

	wchar_t header[SETTINGS_LINE_SIZE * 2];
	set_text(page, IDC_D_LOG_HDR, lang_format_log_header(header, ARRAYSIZE(header)));
}

static INT_PTR CALLBACK diagnostics_proc(HWND page, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_INITDIALOG:
	{
		// Force the first refresh to paint: without this a reopened window would
		// compare against the revision it saw before it was closed and stay empty.
		last_revision = (uint64_t)-1;

		// The panes are monospaced for the same reason the check-up window's are:
		// the columns are padded in cells, which only lines up in a fixed pitch
		// font at the size the widths were measured at. The height has to follow
		// the monitor the page is on, not the login-time system DPI.
		int height = -MulDiv(LOG_PANE_FONT_PIXELS, ui_dpi_window(page), 96);

		HFONT font = CreateFontW(height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
								 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
								 FIXED_PITCH | FF_MODERN, L"Consolas");

		if (font)
		{
			// Kept so WM_DESTROY can delete it: WM_SETFONT does not hand ownership to
			// the control, so a font created here would leak once per window open.
			font_handle = font;
			SendDlgItemMessageW(page, IDC_D_LOG, WM_SETFONT, (WPARAM)font, TRUE);
			SendDlgItemMessageW(page, IDC_D_LOG_HDR, WM_SETFONT, (WPARAM)font, TRUE);
		}

		apply_language(page);
		SetTimer(page, DIAG_TIMER_ID, DIAG_REFRESH_MS, NULL);
		refresh(page);
		return TRUE;
	}

	case WM_TIMER:
		if (wParam != DIAG_TIMER_ID)
			return FALSE;

		refresh(page);
		return TRUE;

	case WM_SHOWWINDOW:
		// The timer only runs while the user is looking at the page: a hidden page
		// that re-renders a 96 row log twice a second is pure cost.
		if (wParam)
		{
			SetTimer(page, DIAG_TIMER_ID, DIAG_REFRESH_MS, NULL);
			refresh(page);
		}
		else
		{
			KillTimer(page, DIAG_TIMER_ID);
		}

		return TRUE;

	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_D_EXPORT:
			settings_shell_apply_now(page, IDM_EXPORT_SUPPORT);
			return TRUE;

		case IDC_D_OPEN_LOG:
			// Same command the tray uses, so the folder logic lives in one place.
			settings_shell_apply_now(page, IDM_OPEN_LOG_FOLDER);
			return TRUE;

		case IDC_D_RESET_STATS:
			// Counters only, not settings - and no confirmation, because the tray has
			// always done it without one and nothing here is irreversible beyond a
			// number that restarts at zero.
			settings_shell_apply_now(page, IDM_RESET_STATS);
			return TRUE;

		default:
			return FALSE;
		}

	case WM_DESTROY:
		KillTimer(page, DIAG_TIMER_ID);

		if (font_handle)
		{
			DeleteObject(font_handle);
			font_handle = NULL;
		}

		ui_tooltip_destroy(page);

		return TRUE;

	case WM_ERASEBKGND:
		// Without this the page body keeps the tab control's pixels - see
		// settings_page_erase_background.
		return settings_page_erase_background(page, (HDC)wParam) ? TRUE : FALSE;

	default:
		return FALSE;
	}
}

HWND page_diagnostics_create(HINSTANCE instance, HWND parent, HWND target)
{
	HWND page = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PAGE_DIAGNOSTICS), parent,
								   diagnostics_proc, 0);

	if (page)
	{
		SetWindowLongPtrW(page, GWLP_USERDATA, (LONG_PTR)target);
		ShowWindow(page, SW_SHOW);
	}

	return page;
}

// What each control means. The log pane's hint is about the one thing its labels
// cannot say: which end is the newest.
static const UiTooltipSpec DIAGNOSTICS_TIPS[] = {
	{IDC_D_EXPORT, STR_TIP_EXPORT},
	{IDC_D_OPEN_LOG, STR_TIP_OPEN_LOG},
	{IDC_D_LOG, STR_TIP_LOG_PANE},
};

void page_diagnostics_load(HWND page, const SettingsMirror *mirror)
{
	// The mirror is not used: everything on this page comes from the event
	// callback, which also carries its own snapshot. Kept in the signature because
	// every page implements the same three functions.
	(void)mirror;

	if (!page)
		return;

	apply_language(page);
	refresh(page);

	ui_tooltip_attach(page, DIAGNOSTICS_TIPS, ARRAYSIZE(DIAGNOSTICS_TIPS));
}

uint32_t page_diagnostics_dirty_count(HWND page, const SettingsMirror *baseline)
{
	// Nothing on this page is a draft: there is nothing to commit, so nothing can
	// be unsaved. Both actions are immediate and say so.
	(void)page;
	(void)baseline;
	return 0;
}

void page_diagnostics_commit(HWND page, const SettingsMirror *baseline, HWND target)
{
	(void)page;
	(void)baseline;
	(void)target;
}
