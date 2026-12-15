#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>
#include "../core/app_capabilities.h"
#include "../core/event_history.h"
#include "../core/mouse_hook.h"

// One file a user can attach to a bug report.
//
// A crash message that only says "it closed itself" cannot be acted on, and the
// folders the program writes dumps into are exactly the folders a non-technical
// user never opens. So a crash, or an explicit "export diagnostics", produces a
// single zip next to the executable that contains the minidump and a text
// report: the dump says where it died, the report says what it was doing.
//
// Everything here is allocation free and CRT free, because the crash path runs
// inside a process whose heap may already be destroyed.

// Budget for the whole text report. It was sized when the event table held 96
// rows; the table now holds 256, and a full ring of blocked rows alone runs to
// about 26 KB. At 24576 the table silently pushed settings, health and resources
// out of the buffer, so the report most worth reading - many false clicks means
// a full ring - was the one that said nothing about how the program was set up.
//
// The escape hatch is not this number: the table is written last and says how
// many rows it had to drop, so raising the cap again degrades visibly instead of
// silently.
#define SUPPORT_TEXT_MAX 40960
#define SUPPORT_README_MAX 8192
#define SUPPORT_EVENT_MAX EVENT_HISTORY_CAPACITY
#define SUPPORT_KEEP_BUNDLES 3

// A Chinese account name in a deep profile directory can push a destination
// past MAX_PATH. Every path built by the writer uses this instead, so the
// candidate folders are not silently skipped just before the one that would
// have worked.
#define SUPPORT_PATH_CHARS 1024

// File name prefixes. They are also the retention groups: pruning never deletes
// a file it did not create.
#define SUPPORT_PREFIX_CRASH L"MouseMend-crash"

// Written by the hang watchdog: the window stopped responding but the process
// is still alive. A different prefix on purpose - "crash" would send the reader
// looking for an exception record that does not exist.
#define SUPPORT_PREFIX_HANG L"MouseMend-hang"

// Used to be "MouseMend-support". Renamed because there is no support desk to
// speak of: one person writes this, and a file called "support" reads like a
// ticket number. Bundles written by older versions keep the old name - pruning
// only ever touches the current prefix, so they are left where they are instead
// of being matched and deleted by a name the user never saw us use.
#define SUPPORT_PREFIX_MANUAL L"MouseMend-diagnostics"

// Everything the report is made of. Filled by the application (which is the only
// place that knows g_app) and by support_bundle_prepare, then rendered once.
typedef struct
{
	// When
	wchar_t stamp[20];	   // 20261123-081500, reused in the file name
	wchar_t generated[32]; // 2026-11-23 08:15:00
	uint64_t now_tick;
	uint64_t app_start_tick; // 0 when the application never got that far

	// Where
	wchar_t exe_path[MAX_PATH];
	wchar_t os_version[64];
	wchar_t arch[8];
	wchar_t language[8];

	// What happened
	bool crashed;
	bool hung;	   // The window stopped responding, written by the hang watchdog
	bool complete; // false when a value could not be read without waiting
	uint32_t exception_code;
	uint64_t exception_address;
	wchar_t faulting_module[MAX_PATH];
	uint64_t faulting_offset;

	// Configuration in force at the time
	bool hybrid;
	uint32_t release_delay_ms;
	uint32_t drag_distance_px;
	bool notify_blocks;
	bool log_blocks;
	wchar_t log_directory[MAX_PATH];
	uint32_t thresholds[MOUSE_BUTTON_COUNT];
	bool monitored[MOUSE_BUTTON_COUNT];
	uint32_t blocks[MOUSE_BUTTON_COUNT];
	uint32_t total_blocks;

	// Hook health
	bool hook_active;
	uint32_t hook_events;
	uint32_t hook_recoveries;

	// When the last successful recovery happened, as age in ms (0 = never), and
	// how many diagnostic entries the hook dropped because a ring lock was held.
	// The recovery count alone says "it happened"; these say "when, and whether
	// the hook was under pressure at the time".
	uint32_t hook_last_recovery_age_ms;
	uint32_t hook_busy_drops;

	// Times the check-up window's REFRESH heartbeat had to restart the animation
	// timer. Non-zero means the timer died at least once (SetTimer failure or an
	// unpaired kill) and the heartbeat brought the log back.
	uint32_t anim_restarts;

	// Injections that were attempted and never arrived, and ones the structural
	// guard refused. The first is usually UIPI - the focused window runs as
	// administrator - and reaches the user as a drag that ended late, never as
	// an error message. The second must stay at zero.
	uint32_t injection_failures;
	uint32_t injection_refused;

	// Candidate folders that could not even be assembled. A bundle that was
	// never written used to look identical to one the user simply did not find.
	uint32_t path_failures;

	// Process resources: a leak shows up here long before it kills the process
	uint32_t handle_count;
	uint32_t gdi_objects;
	uint32_t user_objects;

	// Runtime state that only exists while the engine is running.
	//
	// `--diagnose` cannot report any of this: it runs as a startup switch, before
	// the engine starts, so it only ever sees configuration. A bundle exported
	// from the menu - or written by the crash handler - is the only place these
	// values exist.
	bool context_paused;
	uint32_t context_pause_left_ms;
	uint32_t advice_count; // suggestions currently adoptable
	uint8_t capabilities[CAP_COUNT];
	wchar_t foreground[64]; // foreground program when the bundle was written

	// Recent decisions, newest first
	TraceEntry events[SUPPORT_EVENT_MAX];
	uint32_t event_count;
} SupportReport;

// Fill the parts that do not come from the application: clock, paths, OS,
// architecture and the current resource counts. Safe to call on a zeroed struct.
void support_bundle_prepare(SupportReport *report, bool crashed);

// Describe an address as "module + offset", which stays meaningful across builds
// unlike the raw address a crash dialog shows. Buffer may stay empty when the
// address does not belong to any image.
void support_bundle_describe_address(uint64_t address,
									 wchar_t *module, size_t module_count,
									 uint64_t *offset);

// Render the machine readable report. ASCII only, one value per line: it has to
// survive a round trip through a forum post, an email and a text editor.
bool support_bundle_build_text(const SupportReport *report, char *buffer, size_t buffer_count);

// Write the bundle, trying <exe folder>, then the desktop, then
// %LOCALAPPDATA%\MouseMend, then %TEMP%. Returns the path actually used.
//
// dump_source may be NULL, in which case the bundle carries the text report only.
bool support_bundle_write(SupportReport *report, const wchar_t *dump_source,
						  wchar_t *path, size_t path_count);

// Newest bundle with this prefix in any of the folders support_bundle_write
// would use. Used on the next start to tell the user where the file went.
bool support_bundle_find_newest(const wchar_t *prefix, wchar_t *path, size_t path_count);

// The newest bare .dmp kept next to the log.
//
// It exists because of the one case where the report matters most: when the
// bundle itself cannot be written, the dump is moved into the log folder under
// its own name ("crash_<time>.dmp", see move_dump_next_to_log). The bundle search
// above only matches "<prefix>-*.zip", so that dump was invisible - the user was
// never told the report existed, which is the opposite of what the fallback is
// for.
bool support_bundle_find_newest_dump(wchar_t *path, size_t path_count);
