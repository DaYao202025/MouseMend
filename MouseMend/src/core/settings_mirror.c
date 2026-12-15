#include "settings_mirror.h"

// Do two mirrors describe the same *settings*?
//
// Deliberately field by field. The mirror also holds counters, advice and the
// pause flag; a memcmp would read "the blocked counter went up" or "the user
// paused from the tray" as an edit, and either would throw away a draft.
// Two path lists with the same entries in the same order.
//
// Order matters: the settings window removes an entry by its position (the same
// index the tray's submenu uses), so a reordering is an edit even when the set is
// equal.
static bool same_path_list(const ContextPathList *a, const ContextPathList *b)
{
	if (a->count != b->count || a->count > (uint32_t)CONTEXT_LIST_MAX)
		return false;

	for (uint32_t i = 0; i < a->count; i++)
	{
		if (wcscmp(a->paths[i], b->paths[i]) != 0)
			return false;
	}

	return true;
}

// Compare what the user can edit in the policy: the mode and the two lists.
//
// recent_path / recent_name are deliberately left out. The context poller rewrites
// them from the foreground program every 300 ms without telling anyone, so a
// comparison that included them would report "a setting changed" every time the
// user switched windows - and close a window holding a draft for no reason.
static bool same_context_policy(const ContextPolicy *a, const ContextPolicy *b)
{
	if (a->mode != b->mode)
		return false;

	return same_path_list(&a->whitelist, &b->whitelist) &&
		   same_path_list(&a->blacklist, &b->blacklist);
}

bool settings_mirror_same_settings(const SettingsMirror *a, const SettingsMirror *b)
{
	if (!a || !b)
		return false;

	const Preferences *pa = &a->prefs;
	const Preferences *pb = &b->prefs;

	if (pa->language != pb->language ||
		pa->notify_blocks != pb->notify_blocks ||
		pa->log_blocks != pb->log_blocks ||
		pa->learning_enabled != pb->learning_enabled ||
		pa->open_window_on_start != pb->open_window_on_start ||
		pa->auto_rebuild_windows != pb->auto_rebuild_windows ||
		pa->confirm_on_exit != pb->confirm_on_exit ||
		pa->intro_shown != pb->intro_shown ||
		a->autostart != b->autostart ||
		a->snapshot.hybrid != b->snapshot.hybrid ||
		a->snapshot.release_delay_ms != b->snapshot.release_delay_ms ||
		a->snapshot.drag_distance_px != b->snapshot.drag_distance_px ||
		!same_context_policy(&a->policy, &b->policy))
		return false;

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		if (a->snapshot.thresholds[button] != b->snapshot.thresholds[button] ||
			a->snapshot.monitored[button] != b->snapshot.monitored[button])
			return false;
	}

	return true;
}

bool settings_protection_enabled(const AppSnapshot *snapshot)
{
	if (!snapshot)
		return false;

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		if (snapshot->monitored[button])
			return true;
	}

	return false;
}
