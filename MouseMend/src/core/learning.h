#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "mouse_hook.h"
#include "signal_ring.h"

// Turns two histograms - chatter and deliberate presses - into a *suggestion*.
// It never changes a threshold by itself: the user has to adopt it from the tray
// menu, unless auto-apply is turned on (see the deferred notes at the bottom).
//
// The rule it implements is the product's first principle: a gap no human could
// produce must be blocked, a gap a human can produce must not be. So the
// suggestion sits inside [chatter tail + margin, 40% of the fastest real click],
// moves upwards only, and says nothing when that interval is empty.
//
// Pure logic, no Win32, no allocation, no locks - the learning thread calls it
// after the hook has published a completed gesture.

// How much evidence a suggestion needs, per population.
//
// Thirty-two is not a statistically comfortable number - the standard error of a
// percentile at this size is several milliseconds - but the answer does not need
// statistical comfort: it is a value inside a gap that is usually 40 ms wide, and
// the two hard boundaries (chatter tail, click floor) are what keep it honest.
// Waiting for 200 samples of each would mean weeks of carrying a mouse that
// misbehaves, which is the state the feature exists to shorten.
#define LEARNING_MIN_SAMPLES 32

// The click population needs its own minimum: without it there is no ceiling, and
// a suggestion with no ceiling is the old advice with new arithmetic.
#define LEARNING_MIN_CLICK_SAMPLES 32

// Where the two edges of the safe interval are read from.
//
// 99 rather than 80: the threshold has to cover the chatter, and "cover 80% of
// what the switch does" is a fifth of the bounces let through on purpose.
#define LEARNING_CHATTER_PERCENTILE 99

// 2 rather than 50: this is the *floor* of what the user's hand produces, so the
// question is "what is the fastest click they make", not "what is typical".
#define LEARNING_CLICK_PERCENTILE 2

// Safety for the chatter tail: at least 4 ms, otherwise 15% of the tail.
#define LEARNING_MARGIN_MIN_MS 4u
#define LEARNING_MARGIN_PERCENT 15u

// The suggestion may never exceed this fraction of the user's fastest deliberate
// gap. Well below 1.0 on purpose: the estimate is noisy, and the cost of being
// wrong here is a swallowed double click.
#define LEARNING_CEILING_PERCENT 40u

typedef struct
{
	uint32_t suggested_ms[MOUSE_BUTTON_COUNT]; // 0 = not enough evidence
	uint32_t samples[MOUSE_BUTTON_COUNT];
	uint64_t seq;
} LearningAdvice;

uint32_t learning_suggest_threshold(const SignalRing *ring, int button,
									uint32_t current_threshold, uint32_t *out_samples);

void learning_advice_from_ring(LearningAdvice *advice, const SignalRing *ring,
							   const uint32_t current_thresholds[MOUSE_BUTTON_COUNT]);

// How many buttons hold advice the menu will actually show.
//
// X1/X2 are sampled like every other button and can hold a suggestion that the
// menu never renders; adoption deliberately ignores them for the same reason.
// Announcing "3 suggestions" when only 2 can be acted on would send the user
// looking for a third that does not exist.
uint32_t learning_advice_visible_count(const LearningAdvice *advice);

// Shadow evaluation: what a candidate threshold would have done to the samples
// we already have, without changing anything.
//
// This is the answer to "adopt" being a leap of faith. The current advice gives a
// number and leaves the user to imagine its consequences; these two counts are
// the consequences, measured on their own clicks:
//
//   would_block   - presses that passed today and would be swallowed by the
//                   candidate. These come from the CLICK class (delivered, and
//                   preceded by a human press), so every one of them is a real
//                   press the user made.
//   would_unblock - presses that were swallowed today and would go through.
//                   These come from the CHATTER class, so they are bounces that
//                   would come back as stray clicks.
//
// Both are counted from the histograms, so they answer for any candidate without
// replaying anything. Deliberately two plain numbers: no estimate, no model, no
// percentage that hides how few samples it came from - the caller shows them
// together with the sample counts.
void learning_shadow_evaluate(const SignalRing *ring, int button, uint32_t candidate_ms,
							  uint32_t *out_would_block, uint32_t *out_would_unblock);

// ---------------------------------------------------------------- deferred ---
//
// Six things this module is *not* doing yet, written down because each one is a
// direction rather than an idea: the data they need, where it would go, and what
// would make it worth the work. None of them is rejected on principle. The order
// below is the order I would take them in.
//
// 1. [done] Sample both populations, not one.
//    Every physical press is sampled now, classified by the dwell of the press
//    before it (signal_ring.h). Splitting by "was it blocked" would have split
//    the data at the threshold itself; splitting by dwell is independent of it,
//    which is what lets the two distributions overlap where the answer lives.
//
// 2. [done] A suggestion may never lower a threshold on its own.
//    The advice only ever raises, and stops at 40% of the user's fastest click.
//    Lowering stays available through an explicit recalibration, not through
//    passive data - the samples behind a downward suggestion are, by nature, the
//    gaps the filter already rejects.
//
// 3. Auto-apply, behind the switch that already exists.
//    The tray menu has "self-learning" as a switch, and the point of a switch is
//    that it may be left on: a user who turns it on is asking for the threshold to
//    move by itself. That is legitimate *with* the guardrails - at most 20% per
//    step, at most a few steps a day, never while the shadow estimate says the
//    change would block a delivered click, and a one-click revert that keeps the
//    previous value. Without them it is a user's mouse changing under their hand
//    for reasons they cannot see, which is why it is off by default.
//
// 4. Shrinkage instead of counting (statistical face of the same problem).
//    With 32 samples the estimate is mostly noise; with a prior it is not. The
//    prior is "what a healthy switch of this type does" (a constant in the binary
//    is enough), and the update is one line: mu = (n0*mu0 + n*mean) / (n0 + n)
//    with n0 around 100. Below ~50 samples the prior dominates, above ~200 the
//    user's own mouse does. This buys stability without a single new byte of
//    state, but it only becomes worth doing once (1) separates the two
//    populations - otherwise it shrinks towards a number computed from the wrong
//    sample.
//
// 5. Time decay, so an old mouse fades out instead of being cleared.
//    A worn contact only gets worse, and a replaced mouse is a different
//    distribution. Weighting each sample by exp(-age_days / 7) makes the model
//    follow both without a "clear learning data" button (which is a button that
//    throws away the only evidence the user has). Needs timestamps per bucket,
//    i.e. the persisted state in (6); doing it in RAM alone would still reset on
//    every launch.
//
// 6. [done] Persist the evidence, not a trace.
//    The sketch here was hourly rows (clicks / bounces / retries / near misses /
//    threshold, 1 KB per button). What was stored instead is the histograms
//    themselves - see profile_store.h. Reason: the advice and the shadow
//    evaluation read the *distribution*, and an hourly count cannot rebuild one,
//    so the rows would have been a second representation to keep consistent for a
//    trend feature that is not designed yet. The file is about 28 KB, written on
//    exit and every ten minutes, renamed into place so a crash keeps the previous
//    copy. Hourly rows can still arrive later as a new file version: the header
//    carries a version and a payload length precisely so that stays possible.
//
// Not on this list, on purpose:
//   * per-program thresholds - the product is one global threshold today, and
//     per-program models multiply the sample requirement by the number of
//     programs (see doc/design-learning-and-context-filter.md). The context
//     snapshot already carries the program name and pid, so the hook side is
//     ready if that decision ever changes; nothing else needs to be built first.
//   * trend detection (CUSUM) - it needs (6) to have something to accumulate,
//     and its output is a sentence ("the microswitch is going, replacing it is
//     the fix"), which is a product decision before it is a numeric one.
//   * a 30-second calibration wizard - the cheapest way to get *labelled* data
//     (10 normal clicks, 10 double clicks, 10 hard presses), and the only thing
//     that answers "will this break my double click" before the user has lived
//     with the setting for a week. It is a new screen, so it is the one item
//     here that is a feature rather than a fix.
