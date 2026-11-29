#pragma once

#include <stdbool.h>
#include <windows.h>

#include "../core/app_snapshot.h"
#include "../core/context_filter.h"
#include "../core/learning.h"
#include "../core/settings.h"

// The settings window: the second view of the same state the tray menu edits.
//
// -------------------------------------------------------------------------
// One setting, one implementation
//
// Pages do not call the engine. Every control posts the same IDM_* command the
// tray menu posts, to the same window procedure, so there is exactly one code
// path per setting and the two views cannot drift apart. A page only knows how
// to display state and how to announce an intent.
//
// That is also why this header carries no setter functions at all: if it did,
// there would be a second way to change a setting, and the first rule of this
// window would be broken by the next person who finds the direct call easier.
//
// -------------------------------------------------------------------------
// What a page is
//
// A child dialog (DS_CONTROL | WS_CHILD) parented to the shell, positioned over
// the tab's display area. Each page is its own .c file with a create function and
// a load function. Adding a page is one entry in PAGES[] plus one dialog
// resource - no changes to the shell.

typedef struct
{
	// Engine state the check-up window already knows how to collect
	AppSnapshot snapshot;

	// What the settings are - copied, not borrowed: the shell may outlive a
	// settings change, and a pointer into the live Preferences would show the
	// value the user is in the middle of changing.
	Preferences prefs;

	LearningAdvice advice;
	ContextPolicy policy;

	// Read from the registry rather than from Preferences: the Run key is the
	// truth, and it can also be edited by the user outside this program.
	bool autostart;

	bool paused;
} SettingsMirror;

// Filled by the application, which is the only place that owns all of the above.
typedef void (*SettingsMirrorFn)(SettingsMirror *out, void *user);

typedef struct
{
	HWND hwnd;
	HWND owner;
	HWND page;
	HINSTANCE instance;
	int page_index;

	SettingsMirrorFn collect;
	void *collect_user;

	// The window this one disabled to become modal, so it can be re-enabled on
	// close. Stored rather than derived from `owner` because the two can differ if
	// the owner changes while the window is up (the check-up window is hidden, not
	// destroyed, so today they are the same - this keeps that an implementation
	// detail instead of a rule).
	HWND disabled_owner;

	bool ready;
} SettingsShell;

// Create (or bring to the front) the window.
bool settings_shell_open(SettingsShell *shell, HINSTANCE instance, HWND owner,
						 SettingsMirrorFn collect, void *collect_user);

// Destroy it. Safe on a shell that was never opened.
void settings_shell_close(SettingsShell *shell);

bool settings_shell_is_open(const SettingsShell *shell);

// Re-read the mirror and refill the visible page. Called when any setting
// changed, from either view.
void settings_shell_refresh(SettingsShell *shell);

// ------------------------------------------------------------------ pages ---

typedef HWND (*PageCreateFn)(HINSTANCE instance, HWND parent, HWND command_target);
typedef void (*PageLoadFn)(HWND page, const SettingsMirror *mirror);

typedef struct
{
	int dialog_id;
	int tab_string; // LangStringId for the tab caption
	PageCreateFn create;
	PageLoadFn load;
} SettingsPage;

#define SETTINGS_PAGE_COUNT 1
extern const SettingsPage SETTINGS_PAGES[SETTINGS_PAGE_COUNT];

// Page 0: everything the tray's 常规 items do, with room to explain itself.
HWND page_general_create(HINSTANCE instance, HWND parent, HWND command_target);
void page_general_load(HWND page, const SettingsMirror *mirror);
