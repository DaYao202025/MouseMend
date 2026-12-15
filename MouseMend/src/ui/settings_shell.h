#pragma once

#include <stdbool.h>
#include <windows.h>

// SettingsMirror and the "are these the same settings?" rule live in core: the
// rule decides whether a draft is thrown away, so it is unit tested, and the
// test project must be able to compile it without a dialog box.
#include "../core/settings_mirror.h"

// TraceEntry, for the event stream the diagnostics page reads
#include "../core/event_trace.h"

// The settings window: the second view of the same state the tray menu edits.
//
// =========================================================================
// The three states, and why there are exactly three
//
//   S0   the state captured when the window opened ("baseline")
//   D    what the controls currently show ("draft")
//   T    what the program is actually running with - the tray can change it
//
//   dirty = D != S0
//
// Inside this window a change is a *draft*: nothing is applied until 确定. That
// is the only reason 取消 can be honest - it has nothing to undo, because
// nothing was done.
//
// =========================================================================
// Two writers, one rule
//
// The tray applies changes immediately. The window holds them until 确定. Those
// two statements conflict the moment both are used at once, and the resolution
// is deliberately blunt rather than clever:
//
//   * tray changes a setting while the window has unsaved edits
//         -> the window is CLOSED and the edits are discarded, with one plain
//            message saying so. The tray wins; there is no merge dialog, no
//            per-field choice, and therefore no way for the two to overwrite
//            each other.
//   * tray changes something while the window is clean
//         -> nothing to lose: the controls simply follow.
//
// Two details make that safe instead of annoying, and both are load-bearing:
//
//   1. Only commands that *change a setting* count. Opening the log folder,
//      exporting a bundle, pausing, or opening About from the tray must not
//      close this window - they are not edits competing with the draft.
//   2. Changes this window itself caused are excluded. Several controls here
//      apply immediately (pause, language), and without this exclusion the
//      window would close itself the first time the user touched one.
//
// =========================================================================
// One setting, one implementation
//
// Pages never call the engine. Every value is committed by posting the same
// IDM_* command the tray posts, to the same window procedure, so there is one
// code path per setting and the two views cannot drift apart.
//
// =========================================================================
// Why the pages are never destroyed
//
// A draft lives in the controls themselves (a checkbox is its own state). If a
// page were destroyed on tab switch - which is what this code did at first -
// switching tabs would silently discard the edits on the page you left. Pages
// are created once and shown/hidden.
//
// -------------------------------------------------------------------------

// Filled by the application, which is the only place that owns all of the above.
typedef void (*SettingsMirrorFn)(SettingsMirror *out, void *user);

// The event stream, for the diagnostics page.
//
// Its own callback rather than a field in the mirror: the mirror is compared field
// by field to decide whether the tray edited a setting, and a hundred event records
// in there would be copied (and could be compared) on every state change for the
// benefit of one page.
//
// `snapshot` travels with the events because the rows are rendered against a wall
// clock sampled at the same moment: a time base from an earlier collect would print
// the wrong second for everything logged since.
typedef struct
{
	AppSnapshot snapshot;
	const TraceEntry *entries; // borrowed, valid until the next call
	uint32_t count;
	uint64_t revision;
} SettingsEvents;

// Returns false when the ring is being written right now; the caller keeps what it
// has instead of treating that as "no events".
typedef bool (*SettingsEventsFn)(SettingsEvents *out, void *user);

// One button's histograms, plus what one candidate threshold would have done to
// them - the whole of what the learning page draws.
//
// Copied rather than borrowed: the hook thread writes into the ring, and a chart
// that walked the live arrays while a click landed would draw a half-updated shape.
// Two rows of 256 counts is 2 KB, and the copy happens only when the page repaints.
typedef struct
{
	// chatter[i] / clicks[i] hold the samples whose gap was i+1 ms: bucket 1 is 1 ms
	// (see signal_ring.h), so the array index is one less than the number of ms.
	uint32_t chatter[SIGNAL_RING_BUCKET_COUNT];
	uint32_t clicks[SIGNAL_RING_BUCKET_COUNT];
	uint32_t chatter_total;
	uint32_t clicks_total;

	// What candidate_ms would have done to those same samples
	// (learning_shadow_evaluate). Both stay 0 when there is no candidate.
	uint32_t would_block;
	uint32_t would_unblock;
} LearningView;

// candidate_ms = the value whose consequences the page is about to show; 0 when
// there is no suggestion to show.
typedef bool (*SettingsLearningFn)(int button, uint32_t candidate_ms, LearningView *out,
								   void *user);

// The three readers the window needs, in one value.
//
// Grouped because the list has grown to three pairs and a five-argument tail is read
// by position: swapping two of them compiles and does something else.
typedef struct
{
	SettingsMirrorFn mirror;
	void *mirror_user;

	SettingsEventsFn events;
	void *events_user;

	SettingsLearningFn learning;
	void *learning_user;
} SettingsSources;

#define SETTINGS_PAGE_COUNT 6

typedef struct
{
	HWND hwnd;

	// Two different windows, and confusing them is what made 确定 fail silently:
	//
	//   owner           the window this dialog is owned by - the check-up window.
	//                   It decides z-order and modality, nothing else.
	//   command_target  the window whose procedure handles the IDM_* commands -
	//                   the tray icon's message window.
	//
	// The check-up window does not handle WM_COMMAND commands; it only displays.
	// Sending a command to the owner therefore did nothing at all, the commit
	// looked like a write that never landed, and every 确定 ended in the
	// "could not be saved" box.
	HWND owner;
	HWND command_target;
	HWND status;

	// Created once, never destroyed until the window closes - see above.
	HWND pages[SETTINGS_PAGE_COUNT];
	HINSTANCE instance;
	int page_index;

	// Copied at open: the caller's struct may be a local.
	SettingsSources sources;

	// S0: what the controls were told when the window opened.
	SettingsMirror baseline;

	// The last live values seen, for detecting changes made elsewhere.
	//
	// Updated after every immediate-apply command too, synchronously, right where
	// the command is forwarded. That is what keeps "I paused from this window" from
	// looking like "the tray edited a setting" - and unlike a counter of pending
	// self-changes, it cannot leak: a command that changes nothing ("open the log
	// folder") simply leaves the snapshot equal, instead of leaving a credit behind
	// that swallows the next real tray edit.
	SettingsMirror last_live;

	// The window this one disabled to become modal, restored on close.
	HWND disabled_owner;

	bool ready;
} SettingsShell;

// Create (or bring to the front) the window.
bool settings_shell_open(SettingsShell *shell, HINSTANCE instance, HWND owner,
						 HWND command_target, const SettingsSources *sources);

void settings_shell_close(SettingsShell *shell);
bool settings_shell_is_open(const SettingsShell *shell);

// True when the window holds no unsaved edits, or the user agrees to lose them.
//
// The window has to be destroyed and re-created when the display scale changes;
// a draft lives in the controls, so it cannot survive that. Same question the
// close button asks, exposed so the DPI rebuild can ask it before it starts.
bool settings_shell_confirm_discard(SettingsShell *shell);

// Re-read the mirror and refill the visible page. Called when any setting
// changed, from either view. This is also where a change made elsewhere is
// detected - there is no second notification path that could be forgotten at a
// call site.
void settings_shell_refresh(SettingsShell *shell);

// Page -> shell messages
//
// A page's controls send WM_COMMAND to the page, not to the shell (the page is
// their parent), so a page has to forward what happened:
//
//   WM_SETTINGS_DIRTY              a value control changed the draft
//   WM_SETTINGS_APPLY_COMMAND      the user asked for something that applies now
//
// The second one carries a menu command id in wParam and is forwarded by the
// *shell*, which counts it as self-inflicted before passing it on. That ordering is
// what keeps "pause applied from inside this window" from looking like "the tray
// changed the settings".
//
// Why a message of its own instead of a WM_COMMAND with the id: control ids and
// command ids are both UINTs in the same field, and they already collide -
// IDM_RESTORE_DEFAULTS is WM_USER + 80 = 1104, which is IDC_SETTINGS_CANCEL. Sent
// as WM_COMMAND, "restore defaults" from this window closed it silently: the
// shell matched its own Cancel button first and never forwarded the command.
#define WM_SETTINGS_DIRTY (WM_APP + 1)

// wParam = an IDM_* command id, lParam = 0
#define WM_SETTINGS_APPLY_COMMAND (WM_APP + 2)

// Shell -> owner: the tray took over while this window held a draft.
//
// The message box is shown by the owner because by then this window is gone, and
// a modal box parented to a destroyed window has nowhere to appear.
#define WM_APP_SETTINGS_TRAY_WON (WM_APP + 21)

// ------------------------------------------------------------------ rules ---

// Note on "which changes count"
//
// The first design classified commands (a `command_changes_settings()` switching
// on every id). It was dropped in favour of comparing two settings snapshots,
// because the classification answers the wrong question: what matters is whether
// the *values* moved, not which call site moved them. A snapshot comparison also
// catches edits that do not come through the menu at all (a preset, a restore to
// defaults, a future hotkey) without anyone remembering to extend a switch.

// ------------------------------------------------------------------ pages ---

typedef HWND (*PageCreateFn)(HINSTANCE instance, HWND parent, HWND command_target);
typedef void (*PageLoadFn)(HWND page, const SettingsMirror *mirror);

// Erase a page's background with the dialog face colour.
//
// A child dialog created with DS_CONTROL does not erase its own background: the
// body of the page keeps whatever the tab control painted underneath it, which is
// visible as a pale page with darker bands where each control erased itself. Every
// page therefore answers WM_ERASEBKGND by calling this and returning true.
//
// Returns false when there is nothing to paint, so the page can fall through to
// the default handling.
bool settings_page_erase_background(HWND page, HDC dc);

// How many settings on this page differ from the baseline.
//
// The controls are the draft, so this is a read of the controls - there is no
// parallel draft structure to keep in sync (and therefore no way for the two to
// disagree).
typedef uint32_t (*PageDirtyFn)(HWND page, const SettingsMirror *baseline);

// Post the commands for the settings that differ from the baseline.
//
// Only the differences: a field the user never touched is not written, which is
// what lets a tray change to an untouched field survive this commit.
typedef void (*PageCommitFn)(HWND page, const SettingsMirror *baseline, HWND target);

typedef struct
{
	int dialog_id;
	int tab_string; // LangStringId for the tab caption
	PageCreateFn create;
	PageLoadFn load;
	PageDirtyFn dirty_count;
	PageCommitFn commit;
} SettingsPage;

// Post this to the shell for anything that must take effect immediately.
//
// A helper rather than two lines in every page because the page must not guess how
// the shell wants it: one message, one shape.
void settings_shell_apply_now(HWND page, UINT command_id);

extern const SettingsPage SETTINGS_PAGES[SETTINGS_PAGE_COUNT];

// Page 0: everything the tray's 常规 items do, with room to explain itself.
HWND page_general_create(HINSTANCE instance, HWND parent, HWND command_target);
void page_general_load(HWND page, const SettingsMirror *mirror);
uint32_t page_general_dirty_count(HWND page, const SettingsMirror *baseline);
void page_general_commit(HWND page, const SettingsMirror *baseline, HWND target);

// Page 1: per-button thresholds, and the three Smart Drag settings.
HWND page_thresholds_create(HINSTANCE instance, HWND parent, HWND command_target);
void page_thresholds_load(HWND page, const SettingsMirror *mirror);
uint32_t page_thresholds_dirty_count(HWND page, const SettingsMirror *baseline);
void page_thresholds_commit(HWND page, const SettingsMirror *baseline, HWND target);

// Pages 2 and 3: the white list and the black list. One implementation, one dialog
// template; the page carries which ContextMode it shows in its own window data.
HWND page_whitelist_create(HINSTANCE instance, HWND parent, HWND command_target);
HWND page_blacklist_create(HINSTANCE instance, HWND parent, HWND command_target);
void page_context_list_load(HWND page, const SettingsMirror *mirror);
uint32_t page_context_list_dirty_count(HWND page, const SettingsMirror *baseline);
void page_context_list_commit(HWND page, const SettingsMirror *baseline, HWND target);

// Page 4: self-learning - the switch, the two histograms behind the suggestion and
// the two actions that belong next to them (adopt, clear).
HWND page_learning_create(HINSTANCE instance, HWND parent, HWND command_target);
void page_learning_load(HWND page, const SettingsMirror *mirror);
uint32_t page_learning_dirty_count(HWND page, const SettingsMirror *baseline);
void page_learning_commit(HWND page, const SettingsMirror *baseline, HWND target);

// The histogram for one button, for the learning page's chart.
//
// candidate_ms is the value whose consequences the page is showing; 0 when there is
// no suggestion. Returns false when the application cannot answer right now.
bool settings_shell_learning_view(HWND shell, int button, uint32_t candidate_ms,
								  LearningView *out);

// Page 5: read-only statistics and the live event stream, plus the two actions
// that only make sense next to it (export a bundle, restore defaults).
HWND page_diagnostics_create(HINSTANCE instance, HWND parent, HWND command_target);
void page_diagnostics_load(HWND page, const SettingsMirror *mirror);
uint32_t page_diagnostics_dirty_count(HWND page, const SettingsMirror *baseline);
void page_diagnostics_commit(HWND page, const SettingsMirror *baseline, HWND target);

// Called by the diagnostics page: the shell owns the callback, the page only asks.
// Returns false when the history is being written (the caller keeps its pane).
bool settings_shell_copy_events(HWND shell, SettingsEvents *out);
