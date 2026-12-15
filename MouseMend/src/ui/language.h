#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <wchar.h>
#include "../core/config.h"
#include "../core/mouse_hook.h"

// Localized string identifiers
typedef enum
{
	STR_APP_NAME = 0,
	STR_STATS_FMT,
	STR_BLOCKED_BUTTON_FMT,
	STR_STATUS_FMT,
	STR_ENABLE,
	STR_ENABLE_ALL,
	STR_DISABLE_ALL,
	STR_SMART_DRAG,
	STR_AUTOSTART,
	STR_OPEN_ON_START,
	STR_RESET_STATS,
	STR_PRESETS,
	STR_PRESET_DEFAULT_FMT,
	STR_PRESET_OFFICE_FMT,
	STR_PRESET_STRICT_FMT,
	STR_BUTTON_TITLE_FMT,
	STR_ADVANCED,
	STR_RELEASE_DELAY,
	STR_TUNING_OFF,
	STR_DRAG_DISTANCE,
	STR_NOTIFY_BLOCKS,
	STR_NOTIFY_ON_TITLE_FMT,
	STR_NOTIFY_ON_TEXT_FMT,
	STR_NOTIFY_BLOCKED_FMT,
	STR_LOG_BLOCKS,
	STR_OPEN_LOG_FOLDER,
	STR_OPEN_SETTINGS,
	STR_SETTINGS_TITLE,
	STR_GROUP_STATS,
	STR_GROUP_TEST,
	STR_STATUS_OK,
	STR_STATUS_BAD,
	STR_STATUS_RECOVERED_FMT,
	STR_TEST_HINT,
	STR_STATS_EMPTY,
	STR_CLOSE,
	STR_HOOK_RECOVERED,
	STR_LOG_DIR_UNAVAILABLE,
	STR_RESTORE_DEFAULTS,
	STR_CONFIRM_RESTORE,
	STR_MS_FMT,
	STR_PX_FMT,
	STR_LANGUAGE,
	STR_MENU_CUSTOM,
	STR_ABOUT,
	STR_MENU_ABOUT_FMT,
	STR_EXIT,
	STR_TOOLTIP_ON,
	STR_TOOLTIP_PARTIAL,
	STR_TOOLTIP_OFF,
	STR_TOOLTIP_SUMMARY_FMT,
	STR_TOOLTIP_BLOCKED_FMT,
	STR_TOOLTIP_NO_BLOCKS,
	STR_STATUS_UNAVAILABLE,
	STR_SAVE_FAILED,
	STR_SET_THRESHOLD_TITLE,
	STR_THRESHOLD_PROMPT_FMT,
	STR_INVALID_INPUT_FMT,
	STR_OK,
	STR_CANCEL,
	STR_ERR_LOGGER,
	STR_ERR_MUTEX_FMT,
	STR_ERR_ALREADY_RUNNING,
	STR_ERR_WINDOW_CLASS_FMT,
	STR_ERR_CREATE_WINDOW_FMT,
	STR_ERR_UNEXPECTED_FMT,
	STR_ERR_AUTOSTART_FMT,

	// Check-up window
	STR_GROUP_LOG,
	STR_GROUP_LIVE,
	STR_LIVE_SECTION_FMT,
	STR_LIVE_UNKNOWN,
	// The label of the "no per button filter" switch. It used to read "Auto",
	// which stopped being true once it sat next to five buttons: what it does is
	// show every button, and that is what it now says.
	STR_FILTER_ALL,

	// The always-on-top entry. It has no visible switch any more: the title row
	// carries an unmarked hot zone that opens a one item menu on right click, and
	// this is that item's label.
	STR_ALWAYS_ON_TOP,

	// Hint drawn inside that hot zone while the pointer is on it
	STR_EGG_HINT,

	// The settings button. Name only - the text it used to show while the window
	// did not exist ("not built yet") is gone with the placeholder.
	STR_SETTINGS_BUTTON,
	STR_LOG_COL_TIME,
	STR_LOG_COL_BUTTON,
	STR_LOG_COL_GAP,
	STR_LOG_COL_HOLD,
	STR_LOG_COL_VERDICT,
	STR_LOG_TIME_FMT,
	STR_EVIDENCE_TIME_FMT,
	STR_LOG_GAP_NONE,
	STR_VERDICT_PASS,
	STR_VERDICT_BLOCK_FAST,
	STR_VERDICT_BLOCK_DEFER,
	STR_VERDICT_BLOCK_RELEASE,
	STR_VERDICT_BLOCK_REVERSE,
	STR_VERDICT_DEFER_RELEASE,
	STR_VERDICT_IGNORE_INJECTED,
	STR_VERDICT_IGNORE_UNMONITORED,
	STR_VERDICT_IGNORE_WHEEL_ZERO,
	// "Clear view", not "Clear log": the button empties the window, and the
	// files in the log folder are untouched. The old label promised more than it
	// did, and the tip below says what the boundary is.
	STR_CLEAR,
	STR_LOG_DIR_BUTTON,
	STR_TIP_CLEAR,
	STR_TIP_LOG_DIR,
	STR_STATS_SUMMARY_FMT,
	STR_STATS_CLICKS_FMT,
	STR_GROUP_STATS_NEAR_FMT,
	STR_BLOCKED_NONE,
	STR_EVIDENCE_HEADER,
	STR_EVIDENCE_NONE,
	STR_EVIDENCE_FMT,
	STR_EVIDENCE_ENGINE_FMT,

	// About window
	STR_ABOUT_VERSION_FMT,
	STR_ABOUT_DESC,
	STR_ABOUT_FEATURES,
	STR_ABOUT_LIMITS,

	STR_ABOUT_CLOSE_BUTTON,

	// Filter help (check-up window)
	STR_FILTER_HINT,
	STR_TIP_FILTER_ALL,
	STR_TIP_FILTER_LEFT,
	STR_TIP_FILTER_MIDDLE,
	STR_TIP_FILTER_RIGHT,
	STR_TIP_FILTER_X1,
	STR_TIP_FILTER_X2,

	// Tray balloon shown when the window opens at startup
	STR_TRAY_BALLOON_TITLE,
	STR_TRAY_BALLOON_TEXT,
	STR_SETTINGS_UNAVAILABLE,

	// Support bundle: menu entry, the two outcomes and the notice shown on the
	// first start after a crash
	STR_EXPORT_SUPPORT,
	STR_EXPORT_SUPPORT_DONE_FMT,
	STR_EXPORT_SUPPORT_FAILED,
	STR_CRASH_REPORT_FOUND_FMT,
	STR_HANG_REPORT_FOUND_FMT,
	STR_INJECTION_FAILED,

	// Help windows: what a verdict means, and what each release fixed
	STR_VERDICT_HELP_NAME,
	STR_VERDICT_HELP_TITLE,
	STR_VERDICT_HELP_TEXT,
	STR_VERSION_NOTES,
	STR_VERSION_NOTES_TITLE,
	STR_VERSION_NOTES_TEXT,
	STR_HELP_CLOSE,

	// Self-learning (opt-in, suggestion only)
	STR_LEARNING,
	STR_ADOPT_LEARNING,
	STR_PAUSE_CONTEXT,
	STR_RESUME_CONTEXT,
	STR_PAUSE_5,
	STR_PAUSE_10,
	STR_PAUSE_30,
	STR_PAUSE_CUSTOM,
	STR_PAUSE_PROMPT_FMT,

	// Context modes: whitelist / blacklist
	STR_WHITELIST_MODE,
	STR_BLACKLIST_MODE,
	STR_CONTEXT_MODE_ALL_WHITE,
	STR_CONTEXT_MODE_ALL_BLACK,
	STR_CONTEXT_MODE_WHITELIST,
	STR_CONTEXT_MODE_BLACKLIST,
	STR_CONTEXT_ADD,
	STR_CONTEXT_EXCLUDE_FMT,
	STR_CONTEXT_ONLY_FMT,
	STR_CONTEXT_EMPTY,
	STR_CONTEXT_WHITE_EMPTY_WARN,
	STR_CONTEXT_LEGACY_FMT,
	STR_CONTEXT_MIGRATED_FMT,
	STR_CONTEXT_DELAY,
	STR_CONTEXT_ADD_TITLE,
	STR_CONTEXT_ADDED_FMT,
	STR_CONTEXT_ERR_SELF,
	STR_CONTEXT_ERR_DUP,
	STR_CONTEXT_ERR_OTHER,
	STR_CONTEXT_ERR_FULL,
	STR_CONTEXT_ERR_INVALID,
	STR_CONTEXT_ERR_RESERVED,
	STR_CONTEXT_WARN_SHELL,
	STR_CONFIRM_EMPTY_WHITELIST,
	STR_CONTEXT_REMOVE_FMT,
	STR_CONTEXT_DISABLED_SUFFIX,
	STR_WHITELIST_NAME,
	STR_BLACKLIST_NAME,
	STR_LEARNING_ENABLE,
	STR_LEARNING_OFF_HINT,
	STR_LEARNING_ROW_PENDING_FMT,
	STR_CAP_HOOK,
	STR_CAP_LEARNING,
	STR_CAP_CONTEXT,
	STR_CAP_LOG,
	STR_CAP_STATE_OK,
	STR_CAP_STATE_UNKNOWN,
	STR_CAP_STATE_STALLED,
	STR_CAP_STATE_DISABLED,
	STR_CAP_LABEL_FMT,
	STR_STATUS_STRIP_OK,
	STR_STATUS_STRIP_BAD,
	STR_STATUS_STRIP_PAUSED_FMT,
	STR_STRIP_TIP_EXPAND,	// "click to expand" - a collapsed block
	STR_STRIP_TIP_COLLAPSE, // "click to collapse" - the block that is open
	STR_STATUS_SHORT_STRIP,
	STR_CAP_SHORT_HOOK,
	STR_CAP_SHORT_LEARNING,
	STR_CAP_SHORT_CONTEXT,
	STR_CAP_SHORT_LOG,
	STR_SB_CONTEXT_NONE,
	STR_SB_CONTEXT_OURS,
	STR_SB_CONTEXT_EXEMPT_FMT,
	STR_SB_CONTEXT_BLOCKED_FMT,
	STR_SB_HOOK_RECOVERED,
	STR_SB_SAVE_FAILED,
	STR_SB_ADVICE_FMT,
	STR_LEARNING_KEY_FMT,
	STR_LEARNING_APPLIED_FMT,

	// Settings window (2.6.0). Appended, never inserted: an id is a number in the
	// tables below, and renumbering one silently repoints a control at the wrong
	// sentence.
	STR_SETTINGS_WINDOW_TITLE,
	STR_SETTINGS_TAB_GENERAL,
	STR_SETTINGS_ABOUT,
	STR_SETTINGS_ENABLE,
	STR_SETTINGS_PAUSE,
	STR_SETTINGS_PAUSE_PAUSED,
	STR_SETTINGS_PAUSE_OFF,
	STR_SETTINGS_PAUSE_5,
	STR_SETTINGS_PAUSE_10,
	STR_SETTINGS_PAUSE_30,
	STR_SETTINGS_LANGUAGE,
	STR_SETTINGS_AUTOSTART,
	STR_SETTINGS_OPEN_ON_START,
	STR_SETTINGS_NOTIFY,
	STR_SETTINGS_LOG,
	STR_SETTINGS_AUTO_REBUILD,
	STR_SETTINGS_CONFIRM_EXIT,
	STR_SETTINGS_OPEN_LOG,

	// Settings window: the draft model (2.6.0). The status bar and the two
	// confirmation texts are where that model is explained to the user; without
	// them a deferred change looks like a broken control.
	STR_SETTINGS_OK,
	STR_SETTINGS_CANCEL,
	STR_SETTINGS_IMMEDIATE,
	STR_SETTINGS_STATUS_CLEAN,
	STR_SETTINGS_STATUS_DIRTY_FMT,
	STR_SETTINGS_STATUS_HINT,
	STR_SETTINGS_STATUS_FAILED,
	STR_SETTINGS_DISCARD_FMT,
	STR_SETTINGS_APPLY_FAILED,
	STR_SETTINGS_TRAY_WON,
	STR_DPI_RESTART_HINT,
	// Settings window: the thresholds page (2.6.0, batch B). The per-row labels
	// reuse lang_button_name() and the "50 ms" text reuses lang_format_ms(), so
	// only the tab caption and the one explanatory line are new strings.
	STR_SETTINGS_TAB_THRESHOLDS,
	STR_SETTINGS_THRESHOLD_HINT,

	// Settings window: the diagnostics page (2.6.0, batch C). The two buttons and
	// the log header reuse the tray's and the check-up window's strings; these two
	// counters are the only new sentences, and both are shown only when non-zero
	// (a "0 times" line reads like an error that did not happen).
	STR_SETTINGS_TAB_DIAGNOSTICS,
	STR_DIAGNOSTICS_HOOK_FMT,
	STR_DIAGNOSTICS_UNHANDLED_FMT,

	// Settings window: the two program lists (2.6.1). The two filtered modes reuse
	// the tray's wording; the "every program" option needs its own, because the tray
	// offers one "off" entry per submenu while the page has a single group of three.
	// Settings window: the self-learning page (2.6.2). The switch reuses the tray's
	// wording and the adopt command reuses the tray's sentence ("adopt all"), which
	// is also what stops the button from looking like it acts on one button only.
	STR_SETTINGS_TAB_LEARNING,

	// General page: the pause row can now do what the tray can do - a free length
	// in minutes - and says how much is left, which the tray entry cannot.
	STR_SETTINGS_PAUSE_CUSTOM,
	STR_SETTINGS_PAUSE_LEFT_FMT,

	// Thresholds page: the three presets the tray offers, as buttons that fill the
	// draft rather than commands that apply at once (see page_thresholds.c).
	STR_SETTINGS_PRESET_LABEL,
	STR_SETTINGS_PRESET_DEFAULT,
	STR_SETTINGS_PRESET_OFFICE,
	STR_SETTINGS_PRESET_STRICT,

	STR_LEARNING_SAMPLES_FMT,
	STR_LEARNING_VALUES_FMT,
	STR_LEARNING_NO_ADVICE,
	STR_LEARNING_CLEAR,
	STR_CONFIRM_CLEAR_LEARNING,

	STR_SETTINGS_TAB_WHITELIST,
	STR_SETTINGS_TAB_BLACKLIST,
	STR_CONTEXT_MODE_ALL,
	STR_WHITELIST_HINT,
	STR_BLACKLIST_HINT,
	// The one-click add carries the program name, exactly like the tray's entry:
	// "current program" is the last window that was in front that was not ours, and
	// a bare label leaves the user guessing which program that is. The bare string
	// survives as the label of the button while that answer is unknown (and the
	// button is greyed then).
	STR_CONTEXT_ADD_CURRENT,
	STR_CONTEXT_ADD_CURRENT_FMT,
	STR_CONTEXT_REMOVE,
	STR_CONTEXT_IN_LIST,
	STR_CONTEXT_NOT_IN_LIST,
	STR_CONTEXT_FOREGROUND_FMT,
	STR_CONTEXT_FOREGROUND_UNKNOWN,

	// Hover hints (ui_tooltip.c). One per control that a caption alone cannot
	// explain: what a setting does *when*, what it costs, and what it does not
	// touch. They are strings like any other so the two tables and the placeholder
	// check cover them - a hint that exists in one language only would be found by
	// the same test that catches a missing caption.
	STR_TIP_ENABLE,
	STR_TIP_PAUSE,
	STR_TIP_LANGUAGE,
	STR_TIP_AUTOSTART,
	STR_TIP_OPEN_ON_START,
	STR_TIP_NOTIFY,
	STR_TIP_LOG,
	STR_TIP_AUTO_REBUILD,
	STR_TIP_CONFIRM_EXIT,

	// The question the tray's exit asks, when the option above is on. The body
	// names the page where it can be turned off: a prompt with no way out is the
	// annoyance this program exists to remove.
	STR_CONFIRM_EXIT_TITLE,
	STR_CONFIRM_EXIT_TEXT,
	STR_TIP_OPEN_LOG,
	STR_TIP_MONITOR,
	STR_TIP_THRESHOLD,
	STR_TIP_PRESET,
	STR_TIP_RELEASE,
	STR_TIP_DRAG,
	STR_TIP_HYBRID,
	STR_TIP_MODE,
	STR_TIP_ADD_CURRENT,
	STR_TIP_ADD_FILE,
	STR_TIP_REMOVE,
	STR_TIP_LIST,
	STR_TIP_LEARN,
	STR_TIP_CHART,
	STR_TIP_ADOPT,
	STR_TIP_LEARN_CLEAR,
	STR_TIP_EXPORT,
	STR_TIP_LOG_PANE,

	// The learning chart's own labels. They live here because they are read, not
	// because they are settings: an axis without numbers and a dashed line without a
	// name are the two things that made the picture unreadable no matter how well it
	// was drawn.
	STR_LEARNING_SCALE_FMT,
	STR_LEARNING_CURRENT_FMT,
	STR_LEARNING_SUGGESTED_FMT,
	STR_LEARNING_EMPTY_CHART,
	STR_LEARNING_AXIS_FMT,
	STR_LEARNING_THRESHOLD_FMT,
	STR_LEARNING_IDLE_FMT,
	// The detail table that replaced the histogram: four column titles and the
	// sentence each band gets. The sentence is the whole point - a bar height says
	// nothing about whether the program did the right thing.
	STR_LEARNING_TABLE_RANGE,
	STR_LEARNING_TABLE_CHATTER,
	STR_LEARNING_TABLE_CLICKS,
	STR_LEARNING_TABLE_MEANING,
	STR_LEARNING_MEANING_BLOCKED,
	STR_LEARNING_MEANING_OPEN,
	STR_LEARNING_MEANING_HIT,
	STR_LEARNING_MEANING_OK,
	STR_LEARNING_MEANING_MIXED,
	// "No advice" has two causes and they read very differently: not enough
	// samples yet, or enough samples that overlap so much no threshold suits both.
	// The page used to print the first sentence for both.
	STR_LEARNING_NO_SAFE_VALUE,
	STR_LEARNING_PAGE_FMT,
	STR_LEARNING_SHOW_ALL,
	STR_LEARNING_SHOW_ONE,
	STR_LEARNING_JUMP,
	STR_LEARNING_PAGE_INVALID,
	STR_LEARNING_PAGE_BAD_TITLE,
	STR_LEARNING_ALL_SHOWN,
	STR_LEARNING_ADVICE_FMT,
	STR_LEARNING_ADVICE_NONE,
	STR_LEARNING_HOVER_IDLE,
	STR_LEARNING_HOVER_FMT,
	STR_LEARNING_HOVER_WHATIF_FMT,
	// The two panels: what each one counts, how wide a column is, and what a
	// column's readout says. The range form exists because a column is no longer
	// always one millisecond - at the full axis it is sixteen.
	STR_LEARNING_PANEL_COUNT_FMT,
	STR_LEARNING_PANEL_EMPTY,
	STR_LEARNING_BIN_FMT,
	STR_LEARNING_BIN_DETAIL_FMT,

	STR_COUNT
} LangStringId;

// Detect the language matching the current Windows display language
Language language_detect_system(void);

// Get / set the active language
Language language_get(void);
void language_set(Language language);

// Get a localized string; never returns NULL, falls back to English
const wchar_t *lang_str(LangStringId id);

// Get the localized name of a mouse button; never returns NULL
const wchar_t *lang_button_name(MouseButton button);

// Get the short label of a mouse button for the filter row (never NULL).
// Shorter than lang_button_name on purpose: six of them share one line.
const wchar_t *lang_filter_label(MouseButton button);

// Get the single glyph drawn inside the test area ring
const wchar_t *lang_button_mark(MouseButton button);

// Which way a wheel notch went, for the ring mark; empty when delta is zero.
// Positive delta is away from the user, exactly as the hook reports it.
const wchar_t *lang_scroll_mark(int32_t delta);

// Name used by the log panes: the same word without the space, because the
// column has room for eight cells and "Side 1" would push the rest of the row.
const wchar_t *lang_button_short_name(MouseButton button);

// Get the endonym of a language (always shown in its own language)
const wchar_t *lang_language_name(Language language);

// NOTIFYICONDATA::szTip holds 128 wchar_t including the terminator and the shell
// truncates anything longer. Both the formatter and the tray API use this value.
#define TRAY_TOOLTIP_MAX_CHARS 128

// Compose one "left button: 9" line for the blocked-statistics submenu
// Returns:
//   buffer, so the call can be used directly inside a printf argument
const wchar_t *lang_format_blocked_button(wchar_t *buffer, size_t buffer_count,
										  MouseButton button, uint32_t blocks);

// The two texts of the program-list pages that depend on "the current program".
//
// "Current" means the last window that was in front that was not ours - the poller
// deliberately skips our own pid so that this answer survives the settings window
// taking focus (see context_service.c). When nothing has been recorded - right after
// startup, or an elevated program that could not be read - `known` is false, and
// both functions then say "unknown" instead of naming a program that was not there.
//
// Pure, so the three states (unknown, known and not listed, known and listed) are
// assertions rather than something only a screenshot can check.
const wchar_t *lang_format_add_current(wchar_t *buffer, size_t buffer_count,
									   const wchar_t *name, bool known);
const wchar_t *lang_format_current_program(wchar_t *buffer, size_t buffer_count,
										   const wchar_t *name, bool known, bool listed);

// Compose the tray hover text:
//   MouseMend <version>
//   Protection enabled - 7/7 buttons
//   12 false clicks blocked
// Parameters:
//   buffer / buffer_count - Destination, truncated to what the shell accepts
//   monitored / total - Button counts
//   blocked - Total blocked events
//   hook_active - Whether the mouse hook is installed
void lang_format_tooltip(wchar_t *buffer, size_t buffer_count,
						 int monitored, int total, uint32_t blocked, bool hook_active);

// Longest possible caption plus room for a version string
#define LANG_TITLE_MAX_CHARS 96

// Compose the check-up window caption, e.g. "MouseMend v<version> —— 鼠标体检修复工具"
//
// The version is taken from version.h at run time, so bumping APP_VERSION_STRING
// updates the caption in every language without touching the translations and
// without a chance of the number drifting away from the executable's resources.
void lang_format_settings_title(wchar_t *buffer, size_t buffer_count);

// Build a localized "value + unit" label, e.g. "50 ms" / "50 毫秒"
const wchar_t *lang_format_ms(int value);
const wchar_t *lang_format_px(int value);

// Width of a string in cells of a fixed pitch font (a CJK glyph is two cells).
// The log panes are drawn with a monospaced font, so padding by this width makes
// the columns line up in every language without relying on tab stops.
size_t lang_display_width(const wchar_t *text);

// Build the column header of the log panes
const wchar_t *lang_format_log_header(wchar_t *buffer, size_t buffer_count);

// Section label that introduces the rows of one program in the live pane.
//
// A label rather than a "switched to" transition: the pane lists newest first,
// so the label sits above the rows it describes and is read as a heading.
const wchar_t *lang_format_live_section(wchar_t *buffer, size_t buffer_count, const wchar_t *name);

// Build one log row; every argument is a finished cell text (or NULL)
//
// One row is one physical click, not one event: the press creates it and the
// release fills in the hold time, so a click is never split over two rows.
// Returns:
//   buffer, so the call can be used directly inside a printf argument
const wchar_t *lang_format_log_row(wchar_t *buffer, size_t buffer_count,
								   const wchar_t *time_text, const wchar_t *button,
								   const wchar_t *gap, const wchar_t *hold,
								   const wchar_t *verdict);
