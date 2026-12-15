#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>
#include "mouse_hook.h"
#include "debouncer.h"

// Opt-in history of blocked clicks, written to <app>\Log\YYYYMMDD.log.
//
// The hook callback must never touch the file system: a low-level hook that
// overruns its time budget is silently removed by Windows. Therefore the callback
// only pushes a fixed size record into a ring buffer, and the UI thread drains it
// and appends to the log.
//
// The log has to survive the user deleting it: the option stays on, the directory
// is recreated on the next blocked click.
//
// What a line holds, and why
// --------------------------
// "left pressed, threshold 50" answers how often and nothing else. The questions a
// later pass asks are different: was this a 2 ms contact bounce or a 40 ms one, was
// the previous press classified as chatter, was this the first press of the session.
// Those decide whether a threshold is wrong or the classification is. So the line
// carries the decision's own inputs, not a summary of them.
//
// Columns are appended, never reordered: an older file stays readable next to a
// newer one, and every line keeps the same number of tab-separated fields so the
// file still opens as a table.

#define BLOCK_LOG_RING_SIZE 64
#define BLOCK_LOG_DIR_NAME L"Log"
#define BLOCK_LOG_BUTTON_SLUG_SIZE 12

// How long a day file is kept.
//
// Thirty days: long enough to compare a bad week with a good one, and short enough
// that the folder stays a few megabytes. The files are pruned by name, so copying
// the folder does not keep them alive by resetting their timestamps.
#define BLOCK_LOG_KEEP_DAYS 30u

// The file that describes the columns, written once next to the data. Kept out of
// the data files themselves: a header row would be a line without tabs, and the
// whole point of the fixed column count is that every line opens as a table row.
#define BLOCK_LOG_SCHEMA_NAME L"README.txt"

// Room for the program name, the same width the live log uses
// (EVENT_TRACE_PROCESS_CHARS): the two views describe the same clicks, and a
// name that fits one and is cut in the other would look like a bug.
//
// Only the file name is stored, never a path. A path would carry the Windows
// user name into a file people are expected to send to someone else, and it
// would not fit the fixed column width either.
#define BLOCK_LOG_PROCESS_CHARS 32

// One blocked event, stored in a form that needs no time API in the hook callback
typedef struct
{
	uint64_t elapsed_ms;  // Milliseconds since the log base was captured
	MouseButton button;	  // Which button was blocked
	bool is_down;		  // true = a press was swallowed, false = a release
	uint32_t threshold_ms; // Threshold that was active at that moment

	// What the verdict was made of, copied from the decision the engine had
	// already produced. Storing the inputs rather than a summary is the difference
	// between a log that counts and a log that explains.
	uint64_t elapsed_us;		 // The interval the comparison used
	DebounceReason reason;		 // Threshold, release, wheel reversal, deferring
	bool previous_was_chatter;	 // The press before this one was a bounce
	bool first_event;			 // No baseline: the first event of the session
	bool deferred;				 // This release was held back on purpose

	// How long the press behind this row lasted.
	//
	// This is the number the chatter rule reads, and it is the only way to check
	// that rule later: "chatter=yes" says the rule fired, not how close it was to
	// its 12 ms line. On a press row it is the dwell of the press before this one;
	// on a release row it is the dwell of the press this release closes.
	uint64_t dwell_us;
	bool has_dwell; // False when there is no press to measure (the first event)

	// Which program the click was in, copied from the published context slot at
	// the moment of the block. Empty when nothing has been published yet (a click
	// during the first second after start-up); the writer prints "-" then, so the
	// file keeps the same number of tab separated columns on every line.
	wchar_t process[BLOCK_LOG_PROCESS_CHARS];
} BlockLogEntry;

// Ring buffer shared between the hook callback and the UI thread
typedef struct
{
	BlockLogEntry entries[BLOCK_LOG_RING_SIZE];
	int head;			  // Index of the oldest entry
	int count;			  // Number of queued entries
	uint32_t dropped;	  // Entries lost because the consumer fell behind
	CRITICAL_SECTION cs;  // Guards the whole structure
	bool ready;
} BlockLogQueue;

// Initialize / release the queue (safe to call on a zero-initialised struct once)
bool block_log_init(BlockLogQueue *queue);
void block_log_cleanup(BlockLogQueue *queue);

// Queue one blocked event (called from the hook callback, memory only)
//
// elapsed_ms is milliseconds since the log base was captured: it is the wall clock
// offset the file's timestamp is built from, not the interval the verdict compared
// (that one travels inside decision). process is the program name the engine judged
// the click in; it may be NULL or empty, and is copied - the caller's buffer is a
// stack local that is gone by the time the UI thread drains the queue. A NULL
// decision is refused rather than logged as zeroes.
bool block_log_push(BlockLogQueue *queue, MouseButton button, bool is_down,
					uint64_t elapsed_ms, const DebounceDecision *decision,
					uint64_t dwell_us, bool has_dwell, const wchar_t *process);

// Dequeue the oldest event (called from the UI thread)
bool block_log_pop(BlockLogQueue *queue, BlockLogEntry *entry);

// Number of events dropped because the queue was full
uint32_t block_log_dropped(BlockLogQueue *queue);

// Number of queued events
int block_log_count(BlockLogQueue *queue);

// Stable, language independent name used in the log file
const char *block_log_button_slug(MouseButton button);

// Stable, language independent name for the verdict's reason
const char *block_log_reason_slug(DebounceReason reason);

// Delete day files older than keep_days
//
// Only files named exactly YYYYMMDD.log are considered, and nothing recurses: this
// is the user's folder, and a retention policy that could touch anything else would
// be a worse bug than a folder that grows. A missing folder is not an error.
bool block_log_prune(const wchar_t *directory, uint32_t keep_days);

// Write the column description next to the data, once
//
// Returns true when the file exists afterwards, whether it was created now or
// before. Failure to write it must never stop logging.
bool block_log_write_schema_note(const wchar_t *directory);

// Format the local date of an entry as YYYYMMDD (used as the file name)
bool block_log_format_day(uint64_t elapsed_ms, const SYSTEMTIME *base,
						  wchar_t *buffer, size_t buffer_count);

// Format a complete log line, including the trailing CRLF
bool block_log_format_line(const BlockLogEntry *entry, const SYSTEMTIME *base,
						   wchar_t *buffer, size_t buffer_count);

// Resolve the log directory: <exe directory>\Log, or %LOCALAPPDATA%\MouseMend\Log
// when the executable directory is not writable. Creates the directory.
bool block_log_resolve_directory(wchar_t *buffer, size_t buffer_count);

// Describe the intended directory without creating it (used by diagnostics)
bool block_log_describe_directory(wchar_t *buffer, size_t buffer_count);

// Append one entry to today's file, creating the directory and file as needed
bool block_log_write(const wchar_t *directory, const SYSTEMTIME *base, const BlockLogEntry *entry);

// Append several entries, opening the file once for the whole batch
//
// The drain runs on the thread that also serves the mouse hook, so the per-entry
// cost of open/close used to be the most expensive thing on that thread: sixteen
// entries meant sixteen opens, sixteen directory checks and sixteen attribute
// queries inside one 200 ms tick.
// Returns:
//   number of entries actually written; fewer than count means the disk or the
//   directory refused the rest
size_t block_log_write_many(const wchar_t *directory, const SYSTEMTIME *base,
							const BlockLogEntry *entries, size_t count);
