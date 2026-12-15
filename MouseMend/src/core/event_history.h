#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>
#include "event_trace.h"

// Always on record of the most recent button and wheel events.
//
// EventTrace is deliberately restricted to what the check-up window shows: it
// only records inside the capture rectangle, and only while the window is open.
// That is the right behaviour for a log the user reads, but it is exactly wrong
// for a crash report - the user whose program dies while working in another
// application would hand us an empty history.
//
// So the hook writes every decision into this second ring as well. It costs one
// fixed allocation and a few memory writes per event, never touches the disk,
// and is the only record of what the engine was doing right before a crash.

// 256, not 96: this ring is what the check-up window's blocked group is rebuilt
// from, so it holds the evidence for a whole session rather than for the last few
// seconds. A burst of chatter used to push the block that mattered out of the ring
// before the window repainted. 256 entries is about 38 KB, and the window copies the
// ring at most once per frame.
#define EVENT_HISTORY_CAPACITY 256

typedef struct
{
	TraceEntry entries[EVENT_HISTORY_CAPACITY];
	uint32_t head;	// Index of the oldest entry
	uint32_t count; // Number of valid entries

	// Bumped by every push and every clear. A reader that redraws a pane at a
	// fixed rate can skip the copy, the format and the control update entirely
	// when this did not change - which is the difference between a pane that sits
	// still and one that is rewritten ten times a second for nothing.
	volatile LONG revision;

	// Pushes lost because the hook thread could not take the lock. The hook must
	// never wait here: LowLevelHooksTimeout (300 ms by default) turns a slow
	// diagnostic into a silently removed hook. Counted so the loss is visible.
	volatile LONG busy_dropped;

	CRITICAL_SECTION cs;
	bool ready;
} EventHistory;

// Initialize / release. Safe on a zero-initialised structure.
bool event_history_init(EventHistory *history);
void event_history_cleanup(EventHistory *history);

// Append one entry. Oldest is overwritten when the ring is full.
// Called from the hook callback, so this is memory only.
void event_history_push(EventHistory *history, const TraceEntry *entry);

// Copy the entries, newest first, and return how many were written.
//
// Takes the lock with TryEnter on purpose: this is called from the crash handler,
// where the missing lock may belong to a thread that is already dead. A report
// with no history is a bad report; a report that hangs the dying process is no
// report at all.
uint32_t event_history_copy(EventHistory *history, TraceEntry *out, uint32_t capacity);

// Same copy, but it also reports whether the lock was taken.
//
// The two zero results are not the same thing for a pane that redraws itself: an
// empty history means "draw nothing", a busy lock means "the hook is writing
// right now, look again on the next tick". Blurring them would blank the pane
// every time a click arrived at the wrong moment.
bool event_history_try_copy(EventHistory *history, TraceEntry *out, uint32_t capacity,
							uint32_t *count);

// Value that changes on every push and every clear
uint32_t event_history_revision(EventHistory *history);

// Drop everything, so a manual export starts from a known state
void event_history_clear(EventHistory *history);
