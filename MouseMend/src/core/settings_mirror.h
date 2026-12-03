#pragma once

#include <stdbool.h>
#include <windows.h>

#include "app_snapshot.h"
#include "context_filter.h"
#include "learning.h"
#include "settings.h"

// The state the settings window displays, and the rules that decide when two
// copies of it describe different *settings*.
//
// It lives in core, not in the window, for one reason: the rule below decides
// whether the window throws away the user's unsaved edits, and a rule that
// destructive has to be unit tested. Keeping it here means the test project can
// compile it without dragging in a single dialog box.
//
// The window still owns the three states:
//
//   S0   the state captured when the window opened ("baseline")
//   D    what the controls currently show ("draft")
//   T    what the program is actually running with - the tray can change it
//
//   dirty = D != S0

typedef struct
{
	// Engine state the check-up window already knows how to collect
	AppSnapshot snapshot;

	// What the settings are - copied, not borrowed: the shell outlives any single
	// settings change, and a pointer into the live Preferences would show the value
	// the user is in the middle of changing.
	Preferences prefs;

	LearningAdvice advice;
	ContextPolicy policy;

	// Read from the registry rather than from Preferences: the Run key is the
	// truth, and it can also be edited by the user outside this program.
	bool autostart;

	// Not a setting: a temporary mode. Excluded from every comparison below, so
	// pausing from the tray does not count as "the tray changed your settings".
	bool paused;
} SettingsMirror;

// Do two mirrors describe the same *settings*?
//
// Compared field by field rather than with memcmp on purpose: the mirror also
// carries counters, the learning advice and the pause state, and any of those
// changing must not read as "the tray edited a setting".
//
// Hook health is deliberately NOT part of the comparison. `snapshot.hook_active`
// is a runtime reading - the watchdog reinstalling the hook flips it for a
// fraction of a second - and treating that as an edit would close a window with
// unsaved edits for no reason the user could understand. What the user *can*
// edit is which buttons are monitored, and that is compared below.
//
// From the context policy only the mode and the two lists are compared: the
// foreground program (recent_path/recent_name) is rewritten by the poller every
// 300 ms, and it is not a setting.
bool settings_mirror_same_settings(const SettingsMirror *a, const SettingsMirror *b);

// Is the product doing anything at all - that is, is at least one button
// monitored?
//
// This is what the settings window's "protection" switch means, and the reason
// it is a function: the switch used to read `hook_active`, which says whether
// the hook is installed right now. With every button disabled the hook is still
// installed, so the window claimed "protection on" while nothing was filtered,
// and committing the switch flipped the *opposite* of what the user asked for.
bool settings_protection_enabled(const AppSnapshot *snapshot);
