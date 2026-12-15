#pragma once

#include <stdbool.h>
#include <windows.h>

#include "language.h"

// Hover hints for the settings pages.
//
// Why this exists: a page caption carries the *name* of a setting, and the name is
// the one thing the user already understands. What "Auto rebuild windows" does not
// say is *when* it happens and *what it costs* - and that is the question support
// answers by hand today. A hint is cheaper than a paragraph in the page, cannot be
// mistaken for a setting of its own, and lives beside the control instead of in a
// manual nobody opens.
//
// One tooltip per window, filled from a table so the text stays in language.c with
// every other string: no second place to translate, and the placeholder check in
// the unit tests covers it for free.

typedef struct
{
	int control_id;
	LangStringId text;

	// How many consecutive control ids share this hint, starting at control_id.
	// 0 (the value a two-field entry leaves behind) means exactly one. The threshold
	// page needs it: its seven rows are IDC_T_*_BASE + (int)MouseButton, and writing
	// the same hint out fourteen times invites one of them to be forgotten.
	int span;
} UiTooltipSpec;

// Create (or refresh) the tooltip for `owner` and attach every listed control.
//
// Refreshing is the point: a page rebuilds its texts on a language change without
// being recreated, so this is called from load() and returns immediately when the
// language has not moved since the tooltip was built.
//
// A control the template does not contain is skipped, not an error: the same table
// is shared by pages whose templates differ slightly.
bool ui_tooltip_attach(HWND owner, const UiTooltipSpec *specs, int count);

// Destroy the tooltip of `owner`, if any. Call from WM_DESTROY.
void ui_tooltip_destroy(HWND owner);
