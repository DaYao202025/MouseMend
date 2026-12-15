#pragma once

#include <stdbool.h>
#include <windows.h>
#include "debouncer.h"
#include "config.h"

// Persistence of the user settings.
// The live debounce state lives in DebounceManager, the remaining preferences
// live in Preferences. These helpers only translate them to and from the registry.
//
// Registry layout, first half (HKCU\Software\MouseMend). Together with the table
// at the top of context_store.h this is the complete set of value names - a new
// setting belongs in one of the two tables, and adding a row is part of adding
// the setting, not an afterthought.
//
//   AutoRebuildWindows DWORD   0/1   rebuild the windows after a display scale change
//   ConfirmOnExit     DWORD    0/1   ask before the tray's 退出 closes the program
//   DragDistance      DWORD    px    movement above which a press counts as a drag
//   HybridHeuristic   DWORD    0/1   hybrid drag detection
//   IntroShown        DWORD    0/1   first-run balloon already displayed
//   Language          DWORD    0/1   zh-CN / en
//   LearningEnabled   DWORD    0/1   opt-in self-learning
//   LogBlocked        DWORD    0/1   append blocked clicks to a daily file
//   NotifyBlocked     DWORD    0/1   balloon on every blocked click
//   ReleaseDelay      DWORD    ms    deferred release used by smart dragging

// Preferences that are not part of the debounce state
typedef struct
{
	Language language;	 // UI language
	bool intro_shown;	 // Whether the first-run balloon was already displayed
	bool notify_blocks;	 // Show a balloon when a false click is blocked
	bool log_blocks;	 // Append blocked clicks to Log\YYYYMMDD.log
	bool learning_enabled; // Opt-in: collect chatter samples and offer suggestions

	// Whether the check-up window appears when the program is started *by
	// Windows at logon*. Default true: a program that starts silently on first
	// install looks like it did not start.
	//
	// Only ever consulted for an autostart launch (the Run entry passes
	// --autostart, see autostart.c). Launching the exe by hand always shows the
	// window, whatever this says: a user who double-clicks a program and gets
	// nothing would reasonably call that a bug.
	bool open_window_on_start;

	// Whether a display-scale change rebuilds the windows without asking. When
	// off, the change asks first and offers a restart, which is what the program
	// did before the rebuild existed. Default true: when the rebuild works it is
	// invisible, and a prompt on every scale change is noise.
	bool auto_rebuild_windows;

	// Whether the tray's 退出 asks before it does anything.
	//
	// A tray program that disappears on one click takes the protection with it, and
	// that click is easy to make by accident. The question makes it deliberate. Its
	// text names the page where the question can be turned off: a prompt with no
	// way out is the annoyance this program exists to remove.
	//
	// Default true. A user who chose to stop protecting should be told that is what
	// the click does, once, and then be allowed to silence it.
	bool confirm_on_exit;
} Preferences;

// Whether quitting has to ask first
//
// The rule lives here rather than in the message loop so it can be exercised
// without a window: the only input is the preference.
static __inline bool preferences_confirm_exit(const Preferences *prefs)
{
	return prefs != NULL && prefs->confirm_on_exit;
}

// Whether the check-up window should appear for this launch
//
// The rule is the whole point of the preference, so it lives in one place and is
// unit tested instead of being an expression inside WinMain: a logon launch may be
// told to stay in the tray, a manual launch never may.
static __inline bool preferences_open_window(const Preferences *prefs, bool launched_by_autostart)
{
	if (!prefs)
		return true;

	return !(launched_by_autostart && !prefs->open_window_on_start);
}

// Load the persisted settings
// Parameters:
//   debounce - Receives the stored configuration
//   prefs - Receives the stored preferences
// Returns:
//   true when a stored profile was found, false on first run
bool settings_load(DebounceManager *debounce, Preferences *prefs);

// Persist the current state
// Returns:
//   false when the registry is not writable, so the caller can warn the user
//   that the change will not survive a restart
bool settings_save(const DebounceManager *debounce, const Preferences *prefs);
