#include "../settings_shell.h"

#include "../language.h"
#include "../ui_tooltip.h"
#include "../../../menu_ids.h"
#include "../../../resource.h"
#include <commctrl.h>
#include <strsafe.h>

// The 阈值与手感 page.
//
// One row per button - filter it, and how close two presses may be - plus the
// three Smart Drag settings underneath. What is different here compared with the
// 常规 page:
//
//   * Every control on this page is a VALUE control, so everything is drafted and
//     nothing is written until 确定. That also settles the "a slider drag would
//     write hundreds of registry values" worry from the design: a drag only moves
//     the thumb and repaints one label. The commit sends one message per changed
//     row, once.
//
//   * The number beside the slider is display-only. It is not an edit box on
//     purpose: a third input path would need its own validation (and its own way
//     to be wrong), while the slider plus the two buttons already reach every
//     value from 1 to 200.
//
// The row controls are addressed as BASE + button, the same encoding the menu ids
// use, so a row never has to know which of the seven buttons it is.

static void draft_changed(HWND page)
{
	HWND shell = GetParent(page);

	if (shell)
		PostMessageW(shell, WM_SETTINGS_DIRTY, 0, 0);
}

static HWND row_item(HWND page, int base, int button)
{
	return GetDlgItem(page, base + button);
}

static bool is_checked(HWND page, int control)
{
	return IsDlgButtonChecked(page, control) == BST_CHECKED;
}

static void set_check(HWND page, int control, bool checked)
{
	// Only when it differs: CheckDlgButton on an unchanged button still repaints,
	// and this page is refilled whenever the program's state changes.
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

static int slider_value(HWND page, int button)
{
	HWND slider = row_item(page, IDC_T_SLIDER_BASE, button);

	return slider ? (int)SendMessageW(slider, TBM_GETPOS, 0, 0) : THRESHOLD_MIN_VALUE;
}

static void set_slider_value(HWND page, int button, int value)
{
	HWND slider = row_item(page, IDC_T_SLIDER_BASE, button);

	if (!slider)
		return;

	if (value < THRESHOLD_MIN_VALUE)
		value = THRESHOLD_MIN_VALUE;

	if (value > THRESHOLD_MAX_VALUE)
		value = THRESHOLD_MAX_VALUE;

	if ((int)SendMessageW(slider, TBM_GETPOS, 0, 0) != value)
		SendMessageW(slider, TBM_SETPOS, TRUE, (LPARAM)value);
}

// The label beside the slider, e.g. "50 ms". Driven from the slider so the two
// can never disagree.
static void show_slider_value(HWND page, int button)
{
	set_text(page, IDC_T_VALUE_BASE + button, lang_format_ms(slider_value(page, button)));
}

// A row whose button is not filtered has nothing to configure: its slider and its
// two buttons are greyed rather than hidden, so the window keeps its shape and the
// greying reads as a consequence of the checkbox above it.
static void update_row_enabled(HWND page, int button)
{
	const bool on = is_checked(page, IDC_T_MON_BASE + button);

	int controls[3] = {IDC_T_SLIDER_BASE + button, IDC_T_MINUS_BASE + button,
					   IDC_T_PLUS_BASE + button};

	for (int i = 0; i < 3; i++)
	{
		HWND control = GetDlgItem(page, controls[i]);

		if (control && (IsWindowEnabled(control) != 0) != on)
			EnableWindow(control, on);
	}
}

static int combo_index(HWND page, int control)
{
	return (int)SendDlgItemMessageW(page, control, CB_GETCURSEL, 0, 0);
}

static void select_combo(HWND page, int control, int index)
{
	if (combo_index(page, control) != index)
		SendDlgItemMessageW(page, control, CB_SETCURSEL, (WPARAM)index, 0);
}

// Index of a stored value in a preset list, or the nearest entry when the stored
// value is not one of them. Nearest rather than "not found": a value written by an
// older build or by hand must still be displayable, and the comparison in the
// dirty check has to use the same answer or an untouched combo would look edited.
static int preset_index(const int *presets, int count, uint32_t value)
{
	int best = 0;
	uint32_t best_distance = 0xFFFFFFFFu;

	for (int i = 0; i < count; i++)
	{
		const uint32_t candidate = (uint32_t)(presets[i] < 0 ? 0 : presets[i]);
		const uint32_t distance = candidate > value ? candidate - value : value - candidate;

		if (distance < best_distance)
		{
			best_distance = distance;
			best = i;

			if (distance == 0)
				break;
		}
	}

	return best;
}

static uint32_t combo_value(const int *presets, int count, int index)
{
	if (index < 0 || index >= count)
		return (uint32_t)presets[0];

	return (uint32_t)(presets[index] < 0 ? 0 : presets[index]);
}

static uint32_t release_delay_of(int index)
{
	return combo_value(config_release_delay_presets(), RELEASE_DELAY_PRESET_COUNT, index);
}

// The two drag settings only mean anything while a release can be held back, so a
// release delay of 0 greys them out. Read from the combo rather than from the
// stored value: the user is looking at the combo.
static void update_tuning_enabled(HWND page)
{
	const bool on = release_delay_of(combo_index(page, IDC_T_RELEASE)) != 0;

	int controls[3] = {IDC_T_DRAG_LABEL, IDC_T_DRAG, IDC_T_HYBRID};

	for (int i = 0; i < 3; i++)
	{
		HWND control = GetDlgItem(page, controls[i]);

		if (control && (IsWindowEnabled(control) != 0) != on)
			EnableWindow(control, on);
	}
}

static void populate_combos(HWND page)
{
	const int *delays = config_release_delay_presets();
	const int *distances = config_drag_distance_presets();

	// Filled once, at creation: doing it in load() would rebuild the list on every
	// state change, which repaints the combo and closes it if the user has it open.
	SendDlgItemMessageW(page, IDC_T_RELEASE, CB_RESETCONTENT, 0, 0);

	for (int i = 0; i < RELEASE_DELAY_PRESET_COUNT; i++)
	{
		// 0 is not "0 ms" to the user, it is "off" - the same word the tray uses.
		const wchar_t *text = delays[i] == 0 ? lang_str(STR_TUNING_OFF) : lang_format_ms(delays[i]);
		SendDlgItemMessageW(page, IDC_T_RELEASE, CB_ADDSTRING, 0, (LPARAM)text);
	}

	SendDlgItemMessageW(page, IDC_T_DRAG, CB_RESETCONTENT, 0, 0);

	for (int i = 0; i < DRAG_DISTANCE_PRESET_COUNT; i++)
		SendDlgItemMessageW(page, IDC_T_DRAG, CB_ADDSTRING, 0, (LPARAM)lang_format_px(distances[i]));
}

// Which row does this trackbar belong to? -1 when it is not ours.
static int button_of_slider(HWND page, HWND slider)
{
	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		if (row_item(page, IDC_T_SLIDER_BASE, button) == slider)
			return button;
	}

	return -1;
}

static INT_PTR CALLBACK thresholds_proc(HWND page, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_INITDIALOG:
	{
		// The range is a property of the control, not of the data: set once.
		for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
		{
			HWND slider = row_item(page, IDC_T_SLIDER_BASE, button);

			if (!slider)
				continue;

			SendMessageW(slider, TBM_SETRANGE, TRUE,
						 MAKELPARAM(THRESHOLD_MIN_VALUE, THRESHOLD_MAX_VALUE));
			SendMessageW(slider, TBM_SETLINESIZE, 0, 1);
			SendMessageW(slider, TBM_SETPAGESIZE, 0, 5);
		}

		populate_combos(page);
		return TRUE;
	}

	case WM_ERASEBKGND:
		// Without this the page body keeps the tab control's pixels - see
		// settings_page_erase_background.
		return settings_page_erase_background(page, (HDC)wParam) ? TRUE : FALSE;

	case WM_HSCROLL:
	{
		// Dragging, clicking the track, or an arrow key with the slider focused.
		// Only the label and the status bar change: the program hears nothing
		// until 确定, which is the whole point of the draft model.
		const int button = button_of_slider(page, (HWND)lParam);

		if (button < 0)
			return FALSE;

		show_slider_value(page, button);
		draft_changed(page);
		return TRUE;
	}

	case WM_COMMAND:
	{
		const int control = LOWORD(wParam);
		const int notification = HIWORD(wParam);

		// One row: the checkbox and the two buttons.
		for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
		{
			if (control == IDC_T_MON_BASE + button && notification == BN_CLICKED)
			{
				update_row_enabled(page, button);
				draft_changed(page);
				return TRUE;
			}

			if ((control == IDC_T_MINUS_BASE + button || control == IDC_T_PLUS_BASE + button) &&
				notification == BN_CLICKED)
			{
				// One millisecond per press.
				//
				// This was five: the presets are 10 apart, so five made a preset-to-
				// preset move two clicks and one millisecond would have made it ten.
				// The keyboard argument lost to a simpler one - the slider and the
				// number field already cover coarse moves, and the person nudging a
				// threshold is usually trying to fix a click that landed 2-3 ms on the
				// wrong side, where five is too blunt to reach the value at all.
				// Keep the drag and the text field: without them coarse moves become
				// a 195-click job, and that is the trade this step size makes.
				const int step = control == IDC_T_PLUS_BASE + button ? 1 : -1;

				set_slider_value(page, button, slider_value(page, button) + step);
				show_slider_value(page, button);
				draft_changed(page);
				return TRUE;
			}
		}

		// The three presets the tray offers. They write the sliders, not the
		// registry: in a window that commits on 确定, a preset is an edit - applying
		// it at once would leave the rows showing one value and the program using
		// another until the user pressed OK, which is the split this whole draft
		// model exists to avoid.
		switch (control)
		{
		case IDC_T_PRESET_DEFAULT:
		case IDC_T_PRESET_OFFICE:
		case IDC_T_PRESET_STRICT:
			if (notification == BN_CLICKED)
			{
				const PresetConfig *preset = control == IDC_T_PRESET_OFFICE	 ? &CONFIG_PRESET_OFFICE
											 : control == IDC_T_PRESET_STRICT ? &CONFIG_PRESET_STRICT
																			  : &CONFIG_PRESET_DEFAULT;

				for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
				{
					set_slider_value(page, button, preset->thresholds[button]);
					show_slider_value(page, button);
				}

				draft_changed(page);
				return TRUE;
			}

			return FALSE;

		default:
			break;
		}

		if (control == IDC_T_RELEASE && notification == CBN_SELCHANGE)
		{
			update_tuning_enabled(page);
			draft_changed(page);
			return TRUE;
		}

		if (control == IDC_T_DRAG && notification == CBN_SELCHANGE)
		{
			draft_changed(page);
			return TRUE;
		}

		if (control == IDC_T_HYBRID && notification == BN_CLICKED)
		{
			draft_changed(page);
			return TRUE;
		}

		return FALSE;
	}

	default:
		return FALSE;
	}
}

HWND page_thresholds_create(HINSTANCE instance, HWND parent, HWND target)
{
	HWND page = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_PAGE_THRESHOLDS), parent,
								   thresholds_proc, 0);

	if (page)
	{
		SetWindowLongPtrW(page, GWLP_USERDATA, (LONG_PTR)target);
		ShowWindow(page, SW_SHOW);
	}

	return page;
}

// What each control means. The seven rows are BASE + (int)MouseButton, so the two
// per-row hints use span instead of fourteen near-identical lines that one of them
// would eventually be missing from.
static const UiTooltipSpec THRESHOLD_TIPS[] = {
	{IDC_T_MON_BASE, STR_TIP_MONITOR, MOUSE_BUTTON_COUNT},
	{IDC_T_SLIDER_BASE, STR_TIP_THRESHOLD, MOUSE_BUTTON_COUNT},
	{IDC_T_PRESET_DEFAULT, STR_TIP_PRESET, 3},
	{IDC_T_RELEASE, STR_TIP_RELEASE},
	{IDC_T_DRAG, STR_TIP_DRAG},
	{IDC_T_HYBRID, STR_TIP_HYBRID},
};

void page_thresholds_load(HWND page, const SettingsMirror *mirror)
{
	if (!page || !mirror)
		return;

	set_text(page, IDC_T_HINT, lang_str(STR_SETTINGS_THRESHOLD_HINT));
	set_text(page, IDC_T_PRESET_LABEL, lang_str(STR_SETTINGS_PRESET_LABEL));
	set_text(page, IDC_T_PRESET_DEFAULT, lang_str(STR_SETTINGS_PRESET_DEFAULT));
	set_text(page, IDC_T_PRESET_OFFICE, lang_str(STR_SETTINGS_PRESET_OFFICE));
	set_text(page, IDC_T_PRESET_STRICT, lang_str(STR_SETTINGS_PRESET_STRICT));
	set_text(page, IDC_T_RELEASE_LABEL, lang_str(STR_RELEASE_DELAY));
	set_text(page, IDC_T_DRAG_LABEL, lang_str(STR_DRAG_DISTANCE));
	set_text(page, IDC_T_HYBRID, lang_str(STR_SMART_DRAG));

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		set_text(page, IDC_T_MON_BASE + button, lang_button_name((MouseButton)button));
		set_check(page, IDC_T_MON_BASE + button, mirror->snapshot.monitored[button]);
		set_slider_value(page, button, (int)mirror->snapshot.thresholds[button]);
		show_slider_value(page, button);
		update_row_enabled(page, button);
	}

	select_combo(page, IDC_T_RELEASE,
				 preset_index(config_release_delay_presets(), RELEASE_DELAY_PRESET_COUNT,
							  mirror->snapshot.release_delay_ms));

	select_combo(page, IDC_T_DRAG,
				 preset_index(config_drag_distance_presets(), DRAG_DISTANCE_PRESET_COUNT,
							  mirror->snapshot.drag_distance_px));

	set_check(page, IDC_T_HYBRID, mirror->snapshot.hybrid);
	update_tuning_enabled(page);

	ui_tooltip_attach(page, THRESHOLD_TIPS, ARRAYSIZE(THRESHOLD_TIPS));
}

uint32_t page_thresholds_dirty_count(HWND page, const SettingsMirror *baseline)
{
	if (!page || !baseline)
		return 0;

	uint32_t count = 0;

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		if (is_checked(page, IDC_T_MON_BASE + button) != baseline->snapshot.monitored[button])
			count++;

		if ((uint32_t)slider_value(page, button) != baseline->snapshot.thresholds[button])
			count++;
	}

	// Compared through the same nearest-entry rule load() used, so a stored value
	// that is not one of the presets does not show up as an edit of its own.
	if (combo_index(page, IDC_T_RELEASE) !=
		preset_index(config_release_delay_presets(), RELEASE_DELAY_PRESET_COUNT,
					 baseline->snapshot.release_delay_ms))
		count++;

	if (combo_index(page, IDC_T_DRAG) !=
		preset_index(config_drag_distance_presets(), DRAG_DISTANCE_PRESET_COUNT,
					 baseline->snapshot.drag_distance_px))
		count++;

	if (is_checked(page, IDC_T_HYBRID) != baseline->snapshot.hybrid)
		count++;

	return count;
}

void page_thresholds_commit(HWND page, const SettingsMirror *baseline, HWND target)
{
	if (!page || !baseline || !target)
		return;

	// Only the rows that differ. A value the user never touched is not written,
	// which is what lets a change made from the tray to that other row survive.
	//
	// SendMessage, not Post: the shell checks the result as soon as this returns,
	// and an asynchronous command would be reported as a setting that failed.
	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		const int value = slider_value(page, button);
		const bool want = is_checked(page, IDC_T_MON_BASE + button);

		// An absolute value, not a flip: the general page's master switch is
		// committed before this one and writes the same array.
		if (want != baseline->snapshot.monitored[button])
			SendMessageW(target, WM_APP_SET_MONITORED, (WPARAM)button, want ? 1 : 0);

		if ((uint32_t)value != baseline->snapshot.thresholds[button])
			SendMessageW(target, WM_APP_SET_THRESHOLD, (WPARAM)button, (LPARAM)value);
	}

	const int release_index = combo_index(page, IDC_T_RELEASE);

	if (release_index >= 0 && release_index < RELEASE_DELAY_PRESET_COUNT &&
		release_index != preset_index(config_release_delay_presets(), RELEASE_DELAY_PRESET_COUNT,
									  baseline->snapshot.release_delay_ms))
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_RELEASE_DELAY_BASE + release_index, 0), 0);

	const int drag_index = combo_index(page, IDC_T_DRAG);

	if (drag_index >= 0 && drag_index < DRAG_DISTANCE_PRESET_COUNT &&
		drag_index != preset_index(config_drag_distance_presets(), DRAG_DISTANCE_PRESET_COUNT,
								   baseline->snapshot.drag_distance_px))
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_DRAG_DISTANCE_BASE + drag_index, 0), 0);

	// The command is a toggle, so it may only be sent when the box really differs
	// from what is in force.
	if (is_checked(page, IDC_T_HYBRID) != baseline->snapshot.hybrid)
		SendMessageW(target, WM_COMMAND, MAKEWPARAM(IDM_TOGGLE_HYBRID, 0), 0);
}
