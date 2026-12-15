#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>
#include "mouse_hook.h"

// How long a blocked press may wait for its release before the pairing is
// abandoned.
//
// A blocked press is expected to be followed by its release within a few
// milliseconds. When that release never arrives - a dropped event, or the
// button was switched off and on again while it was held - the flag would
// swallow the next genuine release instead, which is a stuck button for the
// user. Expiring it is always safe: a blocked press that is still held simply
// gets its release delivered, and a release the system never saw a press for is
// ignored by Windows anyway.
#define DEBOUNCE_BLOCK_TIMEOUT_MS 2000u

// How long a demonstrated bounce keeps the release deferral armed, in ms.
//
// One rejected press is enough to know the switch can chatter, and a chattering
// switch stays chattering: a worn contact does not heal between clicks. A minute
// is long enough to cover a burst of dragging on the same failing button and
// short enough that a mouse replaced mid-session is not penalised for the rest
// of the day.
#define DEBOUNCE_CHATTER_ARM_MS 60000u

// Which clock the threshold decision compares against.
//
// Microseconds, from MouseEvent.timestamp_us (QueryPerformanceCounter). The tick
// clock (GetTickCount64) advances in steps of about 15.6 ms, and that produced a
// verdict that depended on where the interval fell on its grid: a real 40 ms gap
// read as 31 or 46, so setting a threshold to 40 and to 35 blocked exactly the same
// presses, and a 25 ms bounce against a 30 ms threshold was held back half the time
// and let through the other half.
//
// Milliseconds have not gone away - they are what a timeout, a deferral delay, a log
// line and a display row are written in. The rule that keeps them apart: a `_us`
// field is only ever compared with another `_us` value, a `_ms` field with another
// `_ms` value, and neither is derived from the other by accident. Where a clock
// stamp is needed for both, the event carries both (timestamp and timestamp_us).
#define DEBOUNCE_BOUNCE_DWELL_MS 12u

// Debounce configuration for a single button
// Aligned to a cache line so that per-button updates never share a cache line.
typedef struct
{
	uint64_t previousTime;	 // Timestamp of the last processed event (tick clock)
	uint64_t previousUs;	 // The same event, on the microsecond clock
	uint64_t downTime;		 // Timestamp when the button was pressed (tick clock)
	uint64_t downUs;		 // The same press, on the microsecond clock
	uint64_t lastDownTime;	 // Timestamp of the previous press (diagnostics only)
	uint64_t pressGapMs;	 // Gap between the last two presses (diagnostics only)

	// How long the last *delivered* press was held, in microseconds.
	//
	// The gap alone cannot tell a bounce from a fast double click: both arrive
	// milliseconds after the previous event, and the threshold cannot separate
	// them without eating one of the two. How long the previous press lasted can:
	// contact chatter is over in a few milliseconds, and no hand presses and
	// releases in under ten.
	//
	// Microseconds rather than milliseconds: on the tick clock a 10 ms press read
	// as either 0 or 15.6 depending on where it fell, so the same physical press
	// was chatter half the time and a click the other half.
	//
	// Deliberately not derived from downUs: that field is also written for a
	// press the engine rejects, so `now - downUs` after a blocked press gives
	// zero and makes the *next* press easier to block - a bug that would look
	// like "the mouse got worse after it was blocked".
	uint64_t lastDwellUs;
	bool hasDwell; // False until a press has been delivered and released
	uint64_t blockedTime;	 // Timestamp of the press that is waiting for its release
	uint64_t deferStartTime; // Timestamp when release deferral started

	// Until when a release of this button may be held back.
	//
	// Holding a release means the system still believes the button is down, so
	// whatever the pointer does in the meantime is a drag. That is the right
	// trade while a switch is chattering and the wrong one for every other
	// mouse: a healthy switch gains nothing from it and pays a release that
	// arrives late, every single drag.
	//
	// So it is armed by evidence, not by configuration: only a press the
	// threshold had to reject - a real bounce - arms it. A clean mouse never
	// arms it and therefore never has a release delayed at all.
	uint64_t deferArmedUntil;
	POINT downPoint;		 // Coordinates when the button was pressed
	POINT deferUpPoint;		 // Coordinates where the release happened
	uint32_t thresholdMs;	 // Debounce threshold in milliseconds
	uint32_t blocks;		 // Total number of events blocked for this button
	int32_t wheelDirection;	 // Current wheel scroll direction (1=up, -1=down, 0=none)
	bool isMonitored;		 // Whether this button is being monitored for debounce
	bool isBlocked;			 // Whether the next event should be blocked
	bool isDeferringRelease; // Whether we are waiting to confirm a release
	bool hasPressGap;		 // Whether pressGapMs is valid (diagnostics only)

	// What the system currently believes about this button.
	//
	// The heuristics are allowed to be wrong about a single event; this one is
	// not. A release dropped while the system thinks the button is down leaves
	// the pointer dragging a window (or growing a selection) until the user
	// clicks again - the exact "it sticks to the pointer" complaint. So the
	// release decisions consult it, and anything that delivers a press or a
	// release keeps it true to what Windows has actually received.
	bool system_down;

} __declspec(align(64)) ButtonDebounceData;

// Debounce manager with cache line alignment for performance
typedef struct
{
	ButtonDebounceData buttons[MOUSE_BUTTON_COUNT]; // Array of button debounce data
	bool use_hybrid_heuristic;						// Whether to use the Hybrid Heuristic Scheme

	// Whether a release may be held back at all. Cleared when the application
	// could not arm the timer that gives the release back: holding one without
	// a way to deliver it would leave the button pressed inside the system.
	bool defer_available;
	uint32_t releaseDelayMs;						// Deferred release delay (Smart Drag)
	uint32_t dragHoldTimeMs;						// Hold time that counts as a drag
	uint32_t dragDistancePx;						// Movement that counts as a drag

	// Button presses the engine has seen since start. This is the denominator the
	// check-up window shows ("N clicks, M blocked"): every press counts, blocked
	// or delivered, injected or physical; releases and wheels do not. It is not
	// bounded by any diagnostic ring, so a long session cannot cap it.
	uint32_t presses;

	CRITICAL_SECTION cs;							// Critical section for thread safety
} __declspec(align(64)) DebounceManager;

// Initialize debounce manager
bool debounce_init(DebounceManager *manager);

// Cleanup debounce manager
void debounce_cleanup(DebounceManager *manager);

// Why the engine reached its verdict.
// The check-up window renders this value instead of comparing thresholds of its
// own: there is exactly one copy of the debouncing rules, and it lives here.
typedef enum
{
	DEBOUNCE_REASON_PASS = 0,		   // Delivered to the system
	DEBOUNCE_REASON_BLOCK_THRESHOLD,   // Press too close to the previous event
	DEBOUNCE_REASON_BLOCK_DEFERRING,   // Press while a drag release is still held
	DEBOUNCE_REASON_BLOCK_RELEASE,	   // Release belonging to a blocked press
	DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL,
	DEBOUNCE_REASON_DEFER_RELEASE,	   // Release held back on purpose (Smart Drag)
	DEBOUNCE_REASON_IGNORE_INJECTED,
	DEBOUNCE_REASON_IGNORE_UNMONITORED,
	DEBOUNCE_REASON_IGNORE_WHEEL_ZERO,
	DEBOUNCE_REASON_COUNT
} DebounceReason;

// Full explanation of one decision, for diagnostics only.
typedef struct
{
	DebounceReason reason;
	bool blocked;		  // Same value debounce_process_event returns
	bool deferred;		  // This release was held back
	bool first_event;	  // No earlier event for this button in this session
	// The interval the decision compared, in milliseconds, for display and logs.
	//
	// Derived from elapsed_us by rounding, never from a second clock: the number a
	// log shows has to be the number the verdict used.
	uint64_t elapsed_ms;

	// The same interval in microseconds: what the threshold was compared against.
	//
	// Falls back to the tick difference (times 1000) when the event carries no
	// microsecond stamp - a synthetic event from a test, a clock that could not be
	// read, or a machine whose QPC and tick clock disagree across a suspend. The
	// fallback is the previous behaviour, and therefore the conservative one.
	uint64_t elapsed_us;

	// Whether the press before this one was too short to be a hand's work.
	//
	// This is the classification the learning histogram records (see
	// signal_ring.h): it separates chatter from deliberate presses without
	// consulting the threshold, which is what makes the two distributions overlap
	// in the region the answer lives in.
	bool previous_was_chatter;

	// Time since the previous *press* of this button, which is what a user means
	// by "the gap between two clicks". It differs from elapsed_ms whenever the
	// previous event was a release: the engine compares against the previous
	// event of any kind (that is what catches a bounce right after a long hold),
	// while this value is only ever a press-to-press rhythm.
	bool has_press_gap;
	uint64_t press_gap_ms;

	uint32_t threshold_ms; // Threshold in force when the decision was made

	// A press that was delivered but only just cleared the threshold.
	//
	// This changes no decision - the press went through - it exists because of
	// what a user concludes without it. A switch that bounces every 47 ms against
	// a 40 ms threshold produces a log full of "passed" and a count of zero
	// blocked, and the user walks away believing the program does nothing. The
	// near miss count is the evidence that the hardware is already failing, and
	// it gives the user something to act on: raise the threshold.
	bool near_miss;

	// How far below the doubled threshold the press was, for the display
	uint64_t near_miss_ms;
} DebounceDecision;

// Whether a decision describes a false click a user would care about
//
// This is the single definition of "counts as a false click": the block log, the
// self check evidence and the notification all have to agree, otherwise the
// window could report one blocked click while the evidence block stays empty.
bool debounce_decision_is_false_click(const DebounceDecision *decision);

// Stable, language independent name of a verdict, used by the support report
// The check-up window shows localized text; a report that lands in a bug tracker
// has to stay greppable, so the two never share a string.
const char *debounce_reason_slug(DebounceReason reason);

// Process a mouse event and determine if it should be blocked
bool debounce_process_event(DebounceManager *manager, const MouseEvent *event);

// Same as above, but also reports why. decision may be NULL.
bool debounce_process_event_ex(DebounceManager *manager, const MouseEvent *event, DebounceDecision *decision);

// Same as above, but suppress_block turns every rejection into a full PASS.
// Used by the hook when the current foreground program is excluded or filtering
// is temporarily paused. All shared bookkeeping still runs, so system_down and
// isBlocked describe what the system actually received.
bool debounce_process_event_ex_suppressed(DebounceManager *manager, const MouseEvent *event,
										  DebounceDecision *decision, bool suppress_block);

// Set threshold for a specific button
void debounce_set_threshold(DebounceManager *manager, MouseButton button, uint32_t threshold_ms, uint32_t min_threshold_ms, uint32_t max_threshold_ms);

// Enable/disable monitoring for a specific button
// Disabling delivers any pending deferred release first, so a swallowed UP can
// never be stranded when a button is switched off.
void debounce_set_monitored(DebounceManager *manager, MouseButton button, bool monitored);

// Enable/disable monitoring for all buttons (same guarantee as above)
void debounce_set_all_monitored(DebounceManager *manager, bool monitored);

// Get total blocked events count
uint32_t debounce_get_total_blocks(DebounceManager *manager);

// Get total button presses seen since start (releases and wheels excluded)
uint32_t debounce_get_total_presses(DebounceManager *manager);

// Get the blocked event count of a single button
uint32_t debounce_get_button_blocks(DebounceManager *manager, MouseButton button);

// Collect the buttons that have blocked at least one event
// The order follows the MouseButton enum so the menu keeps a stable layout.
// Parameters:
//   manager - Pointer to DebounceManager structure
//   out_buttons - Receives the button indices
//   max_count - Capacity of out_buttons
// Returns:
//   Number of entries written (0 when nothing has been blocked yet)
int debounce_collect_blocked_buttons(DebounceManager *manager, MouseButton *out_buttons, int max_count);

// Check if any button is being monitored
bool debounce_is_any_monitored(DebounceManager *manager);

// Check if every button is being monitored
bool debounce_is_all_monitored(DebounceManager *manager);

// Count the buttons that are currently monitored
int debounce_count_monitored(DebounceManager *manager);

// Reset statistics
void debounce_reset_statistics(DebounceManager *manager);

// Set whether to use Hybrid Heuristic Scheme
void debounce_set_hybrid_heuristic(DebounceManager *manager, bool use_hybrid);

// Set the Smart Drag Protection tuning.
// Values outside the allowed range are ignored; the caller supplies the bounds.
void debounce_set_release_delay(DebounceManager *manager, uint32_t delay_ms, uint32_t min_ms, uint32_t max_ms);
void debounce_set_drag_distance(DebounceManager *manager, uint32_t distance_px, uint32_t min_px, uint32_t max_px);

// Check whether at least one release is currently deferred
bool debounce_has_pending_deferrals(DebounceManager *manager);

// Check for deferred releases and inject events if necessary
void debounce_check_deferred_releases(DebounceManager *manager);

// Release every deferred button immediately (safety net when the timer is unavailable)
void debounce_flush_deferred_releases(DebounceManager *manager);

// How many injections never reached the system
//
// SendInput returns zero when the focused window belongs to a higher integrity
// process (UIPI), and also when the session has no input desktop - a locked
// workstation, for instance. Either way the release is gone and, until this
// counter existed, nothing anywhere said so: the user saw a drag that ended
// late and the report looked perfectly healthy.
uint32_t debounce_injection_failures(void);

// Injections the structural guard refused because they came from inside the
// hook callback. Must stay at zero: a non-zero value means a new call site was
// added on the wrong stack, and every one of those is a lost release.
uint32_t debounce_injection_refusals(void);

// Same counter, but reported once: true on the first call after a failure, so
// the application can tell the user one time instead of on every tick.
bool debounce_take_injection_failure(void);

// Replace the injection sink. NULL restores the real SendInput.
//
// Exists so tests can observe deferred releases without clicking the desktop
// they happen to run on. The structural guard (never inject from inside the
// hook) still applies to whatever sink is set.
typedef bool (*DebounceInjectionFn)(const INPUT *inputs, UINT count);
void debounce_set_injection_sink(DebounceInjectionFn sink);

// Tell the engine whether a held release could be given back at all
// Call with false when the deferred-release timer cannot be armed: holding a
// release without a way to deliver it is how a button ends up pressed forever.
void debounce_set_defer_available(DebounceManager *manager, bool available);

// Whether a held release still needs the deferred-release timer.
bool debounce_has_pending_work(DebounceManager *manager);
