#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>

#include "mouse_hook.h"

// Lock-free histogram of the interval the threshold decision compares.
//
// The engine compares the gap from the previous event of any kind against the
// button threshold. press_gap_ms is a different quantity - a press-to-press
// rhythm - and must never be learned into this histogram.
// See doc/design-learning-and-context-filter.md, finding P0-2.
//
// ---------------------------------------------------------------------------
// Two classes, because one histogram cannot answer the question
//
// The product rule, in the user's words: a gap that no human could produce is
// chatter and must be blocked; a gap a human can produce must never be. That is
// a statement about two populations, so the samples have to be kept apart.
//
// They are split by the *dwell of the previous press*, not by whether the engine
// blocked this one. Splitting by "blocked" looks natural and is useless: the
// engine blocks exactly when gap <= threshold, so the two histograms would be
// separated by the threshold itself and the overlap that the answer lives in
// could never appear. That mistake is what made the old advice self-locking -
// only rejected presses were sampled, so the sample set was "everything below
// the threshold", which can only ever argue for lowering it.
//
// Dwell is independent of the threshold: a press that lasts 3 ms is chatter no
// matter what the threshold is, and the press after it belongs to the chatter
// class even when it was let through.
//
//   SIGNAL_CLASS_CHATTER - the press before this one lasted < 12 ms
//   SIGNAL_CLASS_CLICK   - the press before this one was held by a hand
//
// What the advice does with them (learning.c):
//   * the chatter tail says how high the threshold has to be (raise only);
//   * the click floor says how high it may be before it starts eating real
//     double clicks (the ceiling).
// If those two cross, there is no safe value and the advice says so by silence.
//
// Hook side: one Interlocked increment, no allocation, no lock, no API call.
// Reader side: plain snapshots, eventually consistent by design.

// 1..256 ms. Wide on purpose: the click floor is a human's shortest double click,
// which is commonly 120-180 ms, and a 64 ms window would never see one - the
// advice would then have no ceiling and no way to say "inseparable".
#define SIGNAL_RING_BUCKET_COUNT 256

// A gap above this is a considered click, not a fast one. Also the sampling
// window, so it has to equal the bucket count (a test asserts it).
#define SIGNAL_RING_SAMPLE_MAX_MS 256

typedef enum
{
	SIGNAL_CLASS_CHATTER = 0, // the previous press was too short to be a hand
	SIGNAL_CLASS_CLICK = 1,	  // the previous press was held by a hand
	SIGNAL_CLASS_COUNT
} SignalClass;

typedef struct
{
	// [class][outcome][bucket]: the class says whether the press looks like
	// chatter, the outcome says what the engine did with it. Both are needed and
	// neither can stand in for the other: the advice reads classes (what the
	// switch is doing), the shadow evaluation reads outcomes (what would change),
	// and collapsing them is what made the old histogram self-locking.
	volatile LONG buckets[MOUSE_BUTTON_COUNT][SIGNAL_CLASS_COUNT][2][SIGNAL_RING_BUCKET_COUNT];
	volatile LONG samples[MOUSE_BUTTON_COUNT][SIGNAL_CLASS_COUNT];
} SignalRing;

void signal_ring_init(SignalRing *ring);

// Hook side: one call per physical press whose gap from the previous event was
// within 1..SIGNAL_RING_SAMPLE_MAX_MS. blocked is what the engine decided.
void signal_ring_note_interval(SignalRing *ring, int button, uint64_t elapsed_ms,
							   SignalClass classification, bool blocked);

// Reader side (learning thread and tests).
uint32_t signal_ring_bucket(uint64_t gap_ms);
uint32_t signal_ring_samples(const SignalRing *ring, int button); // both classes
uint32_t signal_ring_class_samples(const SignalRing *ring, int button, SignalClass classification);
uint32_t signal_ring_bucket_value(const SignalRing *ring, int button,
								  SignalClass classification, bool blocked, uint32_t bucket);

// Same, summed over the outcomes: what this class did at this gap, regardless of
// what the engine decided at the time.
uint32_t signal_ring_class_bucket_value(const SignalRing *ring, int button,
										SignalClass classification, uint32_t bucket);

// Discard everything collected for one button (settings change or explicit reset).
void signal_ring_reset(SignalRing *ring, int button);
