#include "debouncer.h"
#include "config.h"
#include "../utils/trace_log.h"
#include <string.h>

// Forward declarations (the release helpers are defined below)
static bool release_deferred_button(DebounceManager *manager, int button, bool force);
static void release_deferred_buttons(DebounceManager *manager, bool force);

// Injections refused because they were attempted from inside the hook callback.
// It has to stay at zero: every unit here is a release the user lost because
// something started injecting from the wrong stack again.
static volatile LONG g_injection_refused = 0;

// Injections that were attempted and did not arrive. UIPI is the usual reason:
// a medium integrity process cannot send input to an elevated window. The user
// experiences a drag that ends late; nothing used to record it.
static volatile LONG g_injection_failures = 0;
static volatile LONG g_injection_failure_unread = 0;

// Test seam. NULL means the real SendInput; see debounce_set_injection_sink.
static DebounceInjectionFn g_injection_sink = NULL;

// Every injection in this module goes through here.
//
// The callback runs on the thread that owns the hook. SendInput made from that
// stack has to travel the hook chain again and finds its head busy waiting for
// itself, so the thread never returns and the process can only be removed by
// signing out. Refusing costs one lost release; that is the cheaper failure by
// a wide margin.
static bool inject_inputs(const INPUT *inputs, UINT count)
{
	if (!inputs || count == 0)
		return false;

	if (mouse_hook_in_callback())
	{
		InterlockedIncrement(&g_injection_refused);
		return false;
	}

	bool ok = g_injection_sink ? g_injection_sink(inputs, count)
							   : (SendInput(count, (LPINPUT)inputs, sizeof(INPUT)) == count);

	trace_injection(inputs, count, ok);

	if (!ok)
	{
		InterlockedIncrement(&g_injection_failures);
		InterlockedExchange(&g_injection_failure_unread, 1);
	}

	return ok;
}

static bool inject_mouse(DWORD flags, DWORD data)
{
	INPUT input;
	memset(&input, 0, sizeof(input));
	input.type = INPUT_MOUSE;
	input.mi.dwFlags = flags;
	input.mi.mouseData = data;

	return inject_inputs(&input, 1);
}

// MOUSEEVENTF flags for one button, or false when that button has none
static bool button_up_flags(int button, DWORD *out_flags, DWORD *out_data)
{
	DWORD flags = 0;
	DWORD data = 0;

	switch (button)
	{
	case MOUSE_BUTTON_LEFT:
		flags = MOUSEEVENTF_LEFTUP;
		break;
	case MOUSE_BUTTON_RIGHT:
		flags = MOUSEEVENTF_RIGHTUP;
		break;
	case MOUSE_BUTTON_MIDDLE:
		flags = MOUSEEVENTF_MIDDLEUP;
		break;
	case MOUSE_BUTTON_X1:
		flags = MOUSEEVENTF_XUP;
		data = XBUTTON1;
		break;
	case MOUSE_BUTTON_X2:
		flags = MOUSEEVENTF_XUP;
		data = XBUTTON2;
		break;
	default:
		// Wheel axes are never deferred
		return false;
	}

	*out_flags = flags;
	*out_data = data;
	return true;
}

static bool button_down_flags(int button, DWORD *out_flags, DWORD *out_data)
{
	DWORD flags = 0;
	DWORD data = 0;

	switch (button)
	{
	case MOUSE_BUTTON_LEFT:
		flags = MOUSEEVENTF_LEFTDOWN;
		break;
	case MOUSE_BUTTON_RIGHT:
		flags = MOUSEEVENTF_RIGHTDOWN;
		break;
	case MOUSE_BUTTON_MIDDLE:
		flags = MOUSEEVENTF_MIDDLEDOWN;
		break;
	case MOUSE_BUTTON_X1:
		flags = MOUSEEVENTF_XDOWN;
		data = XBUTTON1;
		break;
	case MOUSE_BUTTON_X2:
		flags = MOUSEEVENTF_XDOWN;
		data = XBUTTON2;
		break;
	default:
		return false;
	}

	*out_flags = flags;
	*out_data = data;
	return true;
}

// Elapsed time between two timestamps, guarded against underflow
// A caller that supplies timestamps from another clock source would otherwise
// turn the subtraction into a huge value and silently disable the debouncing.
static uint64_t elapsed_since(uint64_t now, uint64_t then)
{
	return (now >= then) ? (now - then) : 0;
}

// Initialize debounce manager
// Parameters:
//   manager - Pointer to DebounceManager structure to initialize
// Returns:
//   true on success, false on failure
bool debounce_init(DebounceManager *manager)
{
	if (!manager)
		return false;

	memset(manager, 0, sizeof(DebounceManager));
	manager->use_hybrid_heuristic = true; // Default to enabled
	manager->defer_available = true;	  // Unless the application says otherwise

	// Smart Drag Protection tuning defaults
	manager->releaseDelayMs = RELEASE_DELAY_DEFAULT_MS;
	manager->dragHoldTimeMs = DRAG_HOLD_TIME_DEFAULT_MS;
	manager->dragDistancePx = DRAG_DISTANCE_DEFAULT_PX;

	// Initialize critical section for thread safety
	InitializeCriticalSection(&manager->cs);

	return true;
}

// Cleanup and release debounce manager resources
// Parameters:
//   manager - Pointer to DebounceManager structure to cleanup
void debounce_cleanup(DebounceManager *manager)
{
	if (!manager)
		return;

	// Defensive: never destroy the lock while a swallowed UP is still pending,
	// otherwise the button would stay pressed inside the system. Idempotent for
	// callers (ShutdownApp) that already flushed.
	release_deferred_buttons(manager, true);

	DeleteCriticalSection(&manager->cs);
}

// Inject a pending button-up for a single button
// Parameters:
//   manager - Pointer to DebounceManager structure
//   button - Button whose deferred release should be injected
//   force - true to release immediately, false to respect the deferral delay
// Returns:
//   true when a deferred release was actually injected
static bool release_deferred_button(DebounceManager *manager, int button, bool force)
{
	if (!manager || button < 0 || button >= MOUSE_BUTTON_COUNT)
		return false;

	DWORD flags = 0;
	DWORD mouse_data = 0;

	EnterCriticalSection(&manager->cs);

	ButtonDebounceData *data = &manager->buttons[button];
	if (!data->isDeferringRelease)
	{
		LeaveCriticalSection(&manager->cs);
		return false;
	}

	// The delay is a millisecond quantity: the user picks it from a millisecond
	// list, and no decision depends on it being finer. audit-clock: allow
	if (!force && GetTickCount64() - data->deferStartTime <= (uint64_t)manager->releaseDelayMs)
	{
		LeaveCriticalSection(&manager->cs);
		return false;
	}

	if (!button_up_flags(button, &flags, &mouse_data))
	{
		// Wheel axes are never deferred
		LeaveCriticalSection(&manager->cs);
		return false;
	}

	// Clear first, deliver second. A failed delivery is given up on rather than
	// retried: the alternative is a timer that spins forever on a release the
	// system keeps refusing, which is exactly the "wait without an end" that
	// produced the hang this code was fixed for.
	data->isDeferringRelease = false;

	// previousTime is deliberately left alone. The press that forced this
	// release writes its own timestamp a few lines later, and the wall clock
	// written here used to be overwritten by it anyway - two writers, one value
	// surviving, and a baseline that could drift by whatever ran in between.
	LeaveCriticalSection(&manager->cs);

	bool delivered = inject_mouse(flags, mouse_data);

	// The system no longer holds the button, so a later release must not be
	// treated as "the one belonging to a blocked press": it would be dropped
	// with nothing left to lift the button.
	if (delivered)
	{
		EnterCriticalSection(&manager->cs);
		manager->buttons[button].system_down = false;
		LeaveCriticalSection(&manager->cs);
	}

	return delivered;
}

// Stable, language independent name of a verdict
const char *debounce_reason_slug(DebounceReason reason)
{
	switch (reason)
	{
	case DEBOUNCE_REASON_BLOCK_THRESHOLD:
		return "blocked-threshold";
	case DEBOUNCE_REASON_BLOCK_DEFERRING:
		return "blocked-deferring";
	case DEBOUNCE_REASON_BLOCK_RELEASE:
		return "blocked-release";
	case DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL:
		return "blocked-wheel-reversal";
	case DEBOUNCE_REASON_DEFER_RELEASE:
		return "deferred-release";
	case DEBOUNCE_REASON_IGNORE_INJECTED:
		return "ignored-injected";
	case DEBOUNCE_REASON_IGNORE_UNMONITORED:
		return "ignored-unmonitored";
	case DEBOUNCE_REASON_IGNORE_WHEEL_ZERO:
		return "ignored-wheel-zero";
	case DEBOUNCE_REASON_PASS:
	default:
		return "passed";
	}
}

// Whether a decision describes a false click a user would care about
bool debounce_decision_is_false_click(const DebounceDecision *decision)
{
	if (!decision || !decision->blocked)
		return false;

	// A swallowed release belongs to the click that was already counted, and a
	// held release is normal Smart Drag behaviour. Counting either one would
	// report a single false click twice.
	return decision->reason == DEBOUNCE_REASON_BLOCK_THRESHOLD ||
		   decision->reason == DEBOUNCE_REASON_BLOCK_DEFERRING ||
		   decision->reason == DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL;
}

// Process a mouse event and determine if it should be blocked
// Parameters:
//   manager - Pointer to DebounceManager structure
//   event - Pointer to MouseEvent structure containing event data
// Returns:
//   true if event should be blocked, false if it should pass through
bool debounce_process_event(DebounceManager *manager, const MouseEvent *event)
{
	return debounce_process_event_ex(manager, event, NULL);
}

// The interval since the previous event of this button, in microseconds.
//
// Two witnesses, one number. The microsecond stamp is what the decision uses, and
// what makes a threshold mean what it says; the tick difference is kept only to
// notice when the two clocks are not measuring the same span of time, which happens
// after a suspend on a machine whose QPC does not advance while asleep. Falling
// back to the coarse difference there is the safe direction: it is the larger of
// the two readings, so the press passes instead of being swallowed.
//
// The tolerance is a full second, not one clock step. A suspend separates the two
// clocks by minutes, so a second is already far beyond anything a real interval can
// produce - while a test that reproduces the old rounding trap deliberately makes
// them disagree by tens of milliseconds, and a one-step tolerance would classify
// exactly those cases as a broken clock.
static uint64_t interval_us_or_tick(uint64_t now_us, uint64_t now_tick,
									uint64_t previous_us, uint64_t previous_tick)
{
	if (now_us != 0 && previous_us != 0 && now_us >= previous_us)
	{
		const uint64_t interval = now_us - previous_us;
		const uint64_t tick_us = (now_tick >= previous_tick) ? (now_tick - previous_tick) * 1000u : 0;

		if (tick_us <= interval + 1000000u)
			return interval;
	}

	// No microsecond reading, or the two clocks are not describing the same span.
	return (now_tick >= previous_tick) ? (now_tick - previous_tick) * 1000u : 0;
}

// Whether this event came soon enough after the previous one to be chatter
static bool interval_within_threshold(const ButtonDebounceData *data, uint64_t elapsed_us)
{
	return elapsed_us <= (uint64_t)data->thresholdMs * 1000u;
}

// Process a mouse event and explain the decision.
// suppress_block means "the current foreground program is excluded, or the
// user paused filtering": every rejection is turned into a full PASS, while
// all the bookkeeping that must follow a real pass still runs. Keeping the
// decision inside the engine is what keeps system_down and isBlocked honest -
// a caller-side override used to leave a stale "blocked" press behind and
// swallow the user's release later.
bool debounce_process_event_ex(DebounceManager *manager, const MouseEvent *event, DebounceDecision *decision)
{
	return debounce_process_event_ex_suppressed(manager, event, decision, false);
}

bool debounce_process_event_ex_suppressed(DebounceManager *manager, const MouseEvent *event,
										  DebounceDecision *decision, bool suppress_block)
{
	if (decision)
		memset(decision, 0, sizeof(*decision));

	// Early return for invalid inputs
	if (!manager || !event)
		return false;

	if (event->button < 0 || event->button >= MOUSE_BUTTON_COUNT)
		return false;

	// A press that lands while a release is still held back is switch chatter,
	// not a click: it arrives within the release delay, which no hand can do.
	//
	// It used to be swallowed and replayed behind the held release (UP, then
	// DOWN), so that nothing was lost if it had been genuine. On a chattering
	// switch that DOWN was the chatter itself, so the replay pressed the button
	// again on the user's behalf - and when no release followed, the pointer
	// kept dragging a window until the next click. The press is blocked now and
	// the deferral is left alone, so the timer delivers one UP and nothing else.
	EnterCriticalSection(&manager->cs);

	// Counted here, before any branch can return: a press the engine refuses is
	// still a press the user made, and the check-up window's denominator must
	// include it. Releases and wheels carry is_down == false and are not clicks.
	if (event->is_down)
		manager->presses++;

	ButtonDebounceData *data = &manager->buttons[event->button];

	// No microsecond stamp means the millisecond one is the finest reading there is
	// (a synthetic event from a test, or a clock that could not be read). Using it
	// as the microsecond value keeps one code path instead of two: the comparison
	// below is always in microseconds, and this is where the resolution drops.
	const uint64_t us_stamp = event->timestamp_us ? event->timestamp_us
												  : event->timestamp * 1000u;

	// The interval is measured before any timestamp is updated, so the value
	// describes this event rather than the one that follows it.
	//
	// One number for both the verdict and the explanation: a second measurement
	// would eventually disagree with the first, and a log that disagrees with the
	// decision explains the wrong thing.
	//
	// With no baseline (the first event of a session) the helper returns the
	// distance from zero, which is far outside any threshold - the same value the
	// comparison saw before there was a second clock. Reporting zero there instead
	// would make the first press of every session look like a bounce.
	const bool first_event = (data->previousTime == 0);
	const uint64_t elapsed_us = interval_us_or_tick(us_stamp, event->timestamp,
													data->previousUs, data->previousTime);

	if (decision)
	{
		decision->threshold_ms = data->thresholdMs;
		decision->first_event = first_event;
		decision->elapsed_us = first_event ? 0 : elapsed_us;
		decision->elapsed_ms = first_event ? 0 : (elapsed_us + 500u) / 1000u;

		// A release belongs to the press before it, so it reports that press's
		// rhythm. A press overwrites this below once its own gap is known.
		decision->press_gap_ms = data->pressGapMs;
		decision->has_press_gap = data->hasPressGap;

		// Which population this event belongs to, decided by the press before it
		// and never by the threshold: a press that lasted less than one clock
		// step was not a hand, so what follows it is chatter - even when the
		// threshold was too loose to reject it. Without a dwell yet (the first
		// press of a session) it is counted as a click, the conservative side:
		// chatter evidence should have to be earned.
		decision->previous_was_chatter = data->hasDwell &&
										 data->lastDwellUs < DEBOUNCE_BOUNCE_DWELL_MS * 1000u;
	}

	// Ignore our own injected events and buttons that are not monitored
	if (event->is_injected || !data->isMonitored)
	{
		if (decision)
		{
			decision->reason = event->is_injected ? DEBOUNCE_REASON_IGNORE_INJECTED
												  : DEBOUNCE_REASON_IGNORE_UNMONITORED;
		}

		LeaveCriticalSection(&manager->cs);
		return false;
	}

	bool should_block = false;
	DebounceReason reason = DEBOUNCE_REASON_PASS;

	// Handle wheel events specially
	if (event->button == MOUSE_BUTTON_WHEEL || event->button == MOUSE_BUTTON_HWHEEL)
	{
		// For wheel events, the delta is stored in the data field
		int32_t wheel_delta = event->data;
		int32_t direction_sign = (wheel_delta > 0) ? 1 : (wheel_delta < 0) ? -1
																			   : 0;

		if (direction_sign == 0)
		{
			if (decision)
				decision->reason = DEBOUNCE_REASON_IGNORE_WHEEL_ZERO;

			LeaveCriticalSection(&manager->cs);
			return false; // Ignore zero delta
		}

		// Block a direction reversal that happens within the debounce threshold
		if (!suppress_block && data->wheelDirection != 0 && data->wheelDirection != direction_sign)
		{
			if (interval_within_threshold(data, elapsed_us))
			{
				data->blocks++;
				should_block = true;
				reason = DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL;
			}
		}

		// Update direction and timestamp for the next comparison
		data->wheelDirection = direction_sign;
		data->previousTime = event->timestamp;
		data->previousUs = us_stamp;
	}
	else if (event->is_down)
	{
		// A press while a release is held back is the switch chattering. Block it
		// and leave the deferral in place: the timer still has to deliver that
		// release, and clearing the flag here is what used to strand it.
		if (!suppress_block && manager->use_hybrid_heuristic && data->isDeferringRelease)
		{
			data->blocks++;
			should_block = true;
			reason = DEBOUNCE_REASON_BLOCK_DEFERRING;
			data->previousTime = event->timestamp;
			data->previousUs = us_stamp;

			// A blocked press is still a press: the release that follows belongs to
			// it, so the drag baseline has to move with it. Leaving the old values
			// would measure the next release against the previous press and could
			// turn an ordinary click into a Smart Drag release.
			data->downTime = event->timestamp;
			data->downUs = us_stamp;
			data->downPoint.x = event->x;
			data->downPoint.y = event->y;
		}
		else
		{
			// Check if this press is a bounce right after the previous one.
			//
			// Two conditions, and the second one is what makes the rule usable:
			// the gap alone cannot separate a bounce from a fast double click,
			// because both follow the previous event by a few milliseconds.
			//
			//   * the system is still holding this button - this DOWN has no
			//     release between it and the previous one, so it is a second
			//     contact of the same physical press, and it must be swallowed
			//     whatever the previous dwell was. Without this branch a worn
			//     switch's down-down would be delivered and leave the button
			//     stuck down.
			//   * otherwise the press before this one has to have been a bounce
			//     itself: a hand cannot press and release inside 12 ms, so a
			//     previous dwell that short is the signature of chatter. A
			//     previous dwell of 60 ms means a human clicked, and the press
			//     that follows quickly is a deliberate double click.
			// Every press is judged, including one that arrives while a blocked
			// press is still waiting for its release.
			//
			// It used to be gated on `!data->isBlocked`, and that gate was a hole
			// exactly where the filter matters most: a worn switch emits
			// down, down, up, up, so the second down lands while the first is still
			// marked blocked - and it was delivered with no test at all. The
			// filter then did nothing during the very burst it exists for.
			//
			// isBlocked now only pairs a press with the release that follows it.
			if (!suppress_block)
			{
				bool second_contact = data->system_down;
				bool previous_was_a_click = data->hasDwell &&
											data->lastDwellUs >= DEBOUNCE_BOUNCE_DWELL_MS * 1000u;

				if (interval_within_threshold(data, elapsed_us) &&
					(second_contact || !previous_was_a_click))
				{
					data->isBlocked = true;
					data->blockedTime = event->timestamp;
					data->blocks++;
					should_block = true;
					reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;

					// This press arrived too soon after the previous event: the
					// switch is chattering. That is the only evidence that holding
					// releases back is worth anything here, so it is also the only
					// thing that turns the deferral on.
					data->deferArmedUntil = event->timestamp + DEBOUNCE_CHATTER_ARM_MS;
				}
			}

			data->previousTime = event->timestamp;
			data->previousUs = us_stamp;
			data->downTime = event->timestamp;
			data->downUs = us_stamp;
			data->downPoint.x = event->x;
			data->downPoint.y = event->y;
		}

		// Press rhythm for the diagnostics window. Tracked for every press, even
		// the ones that are blocked: physically the user pressed, and the next
		// press has to be measured from it.
		if (data->lastDownTime != 0)
		{
			data->pressGapMs = elapsed_since(event->timestamp, data->lastDownTime);
			data->hasPressGap = true;
		}
		else
		{
			data->pressGapMs = 0;
			data->hasPressGap = false;
		}

		data->lastDownTime = event->timestamp;

		if (decision)
		{
			decision->press_gap_ms = data->pressGapMs;
			decision->has_press_gap = data->hasPressGap;
		}
	}
	else
	{
		// Button up event
		//
		// How long the press being released was held. Recorded only for a press
		// that was delivered: a rejected press never reached the system, so its
		// duration says nothing about how long a hand held the button, and the
		// next decision must not be made on it.
		//
		// A release with no press behind it (a driver replaying an UP, a session
		// that started mid-click) is skipped rather than measured against zero.
		if (!data->isBlocked && data->downTime != 0)
		{
			// Microseconds when both stamps are available; the tick difference
			// otherwise, which is the coarse reading this used to be.
			if (data->downUs != 0 && us_stamp >= data->downUs)
				data->lastDwellUs = us_stamp - data->downUs;
			else
				data->lastDwellUs = elapsed_since(event->timestamp, data->downTime) * 1000u;

			data->hasDwell = true;
		}

		// A blocked press expects its release right behind it. If that release
		// never arrived, the flag is stale: trusting the pairing here would
		// swallow a genuine release and leave the button stuck inside the
		// system. Expire it and deliver this release normally.
		if (data->isBlocked &&
			elapsed_since(event->timestamp, data->blockedTime) > (uint64_t)DEBOUNCE_BLOCK_TIMEOUT_MS)
			data->isBlocked = false;

		// Swallow the release belonging to a blocked press - but only while the
		// system is not holding this button down.
		//
		// A worn switch double-contacts on the press itself: down, then another
		// down a few milliseconds later. The second one is correctly rejected as
		// a bounce, but the press before it was delivered, so the system is
		// holding the button. Swallowing "its" release then throws away the only
		// release there is, and the pointer drags the window until the user
		// clicks again. The pairing is only valid when nothing is held.
		if (data->isBlocked)
		{
			data->isBlocked = false;

			if (!suppress_block && !data->system_down)
			{
				should_block = true;
				reason = DEBOUNCE_REASON_BLOCK_RELEASE;
			}
		}

		data->previousTime = event->timestamp;
		data->previousUs = us_stamp;

		// Hybrid Heuristic: hold the release back briefly so that a bouncing
		// switch cannot interrupt an ongoing drag, then re-inject it.
		//
		// Holding the release means the system still believes the button is down,
		// so anything the pointer does in the meantime is a drag: a window follows
		// the mouse, a text selection grows, a scrollbar keeps moving. That is a
		// fair price to keep a drag alive on a switch that is chattering, and a
		// pure cost for every other mouse - the release arrives late on every
		// drag, to protect against a fault that mouse does not have.
		//
		// Three conditions, all required:
		//   - the switch has shown it chatters. deferArmedUntil is set by the
		//     threshold rejecting a press, and it expires after a minute of
		//     quiet, so a clean mouse is never late;
		//   - the press was long AND the pointer moved, i.e. a real drag rather
		//     than a click that drifted a few pixels;
		//   - a timer exists that can deliver the release afterwards.
		//
		// Drop any one of them and the scheme is wrong: no evidence and every
		// drag pays; no drag test and every click becomes a selection; no timer
		// and the release is lost while the button stays down.
		if (!suppress_block && !should_block && manager->use_hybrid_heuristic && manager->defer_available &&
			manager->releaseDelayMs > 0 && event->timestamp < data->deferArmedUntil)
		{
			uint64_t hold_time = elapsed_since(event->timestamp, data->downTime);
			int64_t dx = (int64_t)event->x - (int64_t)data->downPoint.x;
			int64_t dy = (int64_t)event->y - (int64_t)data->downPoint.y;
			int64_t dist_sq = dx * dx + dy * dy;
			int64_t drag_distance = (int64_t)manager->dragDistancePx;

			if (hold_time > (uint64_t)manager->dragHoldTimeMs && dist_sq > drag_distance * drag_distance)
			{
				data->isDeferringRelease = true;
				data->deferStartTime = event->timestamp;
				data->deferUpPoint.x = event->x;
				data->deferUpPoint.y = event->y;
				should_block = true;
				reason = DEBOUNCE_REASON_DEFER_RELEASE;
			}
		}
	}

	// Record what the system will now hold. A press that is passed through puts
	// the button down; a blocked one never reached the system and changes
	// nothing. A release that is passed lifts it; a held back one does not - the
	// timer that delivers it is what clears this, so a release can never be
	// dropped twice.
	if (!event->is_injected)
	{
		if (event->is_down)
		{
			if (!should_block)
				data->system_down = true;
		}
		else if (!should_block)
		{
			data->system_down = false;
		}
	}

	LeaveCriticalSection(&manager->cs);

	if (decision)
	{
		decision->reason = reason;
		decision->blocked = should_block;
		decision->deferred = (reason == DEBOUNCE_REASON_DEFER_RELEASE);

		// A press that was delivered but only just cleared the threshold.
		//
		// Compared on the same microsecond value the verdict used, and reported in
		// the same rounded millisecond as everything else: one number behind both,
		// so the evidence line and the verdict cannot disagree.
		if (event->is_down && !event->is_injected && !should_block &&
			!decision->first_event &&
			decision->threshold_ms > 0 &&
			decision->elapsed_us <= (uint64_t)decision->threshold_ms * 2000u)
		{
			decision->near_miss = true;
			decision->near_miss_ms = decision->elapsed_ms;
		}
	}

	return should_block;
}

// Set debounce threshold for a specific button
// Parameters:
//   manager - Pointer to DebounceManager structure
//   button - Mouse button to set threshold for
//   threshold_ms - Threshold value in milliseconds
//   min_threshold_ms - Minimum allowed threshold value
//   max_threshold_ms - Maximum allowed threshold value
void debounce_set_threshold(DebounceManager *manager, MouseButton button, uint32_t threshold_ms, uint32_t min_threshold_ms, uint32_t max_threshold_ms)
{
	if (!manager || button < 0 || button >= MOUSE_BUTTON_COUNT)
		return;

	if (threshold_ms < min_threshold_ms || threshold_ms > max_threshold_ms)
		return;

	EnterCriticalSection(&manager->cs);

	manager->buttons[button].thresholdMs = threshold_ms;

	LeaveCriticalSection(&manager->cs);
}

// Set whether to use Hybrid Heuristic Scheme
// Parameters:
//   manager - Pointer to DebounceManager structure
//   use_hybrid - true to enable, false to disable
void debounce_set_hybrid_heuristic(DebounceManager *manager, bool use_hybrid)
{
	if (!manager)
		return;

	// Disabling the heuristic must not drop a release that was already swallowed
	if (!use_hybrid)
		release_deferred_buttons(manager, true);

	EnterCriticalSection(&manager->cs);
	manager->use_hybrid_heuristic = use_hybrid;

	// Defensive: the flush above clears the flag, this keeps the invariant even
	// if a future reordering sneaks in.
	if (!use_hybrid)
	{
		for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
			manager->buttons[i].isDeferringRelease = false;
	}

	LeaveCriticalSection(&manager->cs);
}

// Set the delay applied to a deferred release
// Parameters:
//   manager - Pointer to DebounceManager structure
//   delay_ms - Delay in milliseconds
//   min_ms - Minimum allowed value
//   max_ms - Maximum allowed value
void debounce_set_release_delay(DebounceManager *manager, uint32_t delay_ms, uint32_t min_ms, uint32_t max_ms)
{
	if (!manager || delay_ms < min_ms || delay_ms > max_ms)
		return;

	EnterCriticalSection(&manager->cs);
	manager->releaseDelayMs = delay_ms;
	LeaveCriticalSection(&manager->cs);
}

// Set the movement that counts as a drag
// Parameters:
//   manager - Pointer to DebounceManager structure
//   distance_px - Distance in pixels
//   min_px - Minimum allowed value
//   max_px - Maximum allowed value
void debounce_set_drag_distance(DebounceManager *manager, uint32_t distance_px, uint32_t min_px, uint32_t max_px)
{
	if (!manager || distance_px < min_px || distance_px > max_px)
		return;

	EnterCriticalSection(&manager->cs);
	manager->dragDistancePx = distance_px;
	LeaveCriticalSection(&manager->cs);
}

// Enable or disable monitoring for a specific button
// Parameters:
//   manager - Pointer to DebounceManager structure
//   button - Mouse button to enable/disable monitoring for
//   monitored - true to enable monitoring, false to disable
void debounce_set_monitored(DebounceManager *manager, MouseButton button, bool monitored)
{
	if (!manager || button < 0 || button >= MOUSE_BUTTON_COUNT)
		return;

	// Turning monitoring off must not strand a release that was already swallowed
	if (!monitored)
		release_deferred_button(manager, button, true);

	EnterCriticalSection(&manager->cs);

	manager->buttons[button].isMonitored = monitored;

	if (!monitored)
	{
		// Drop transient state so that re-enabling starts from a clean slate;
		// otherwise the first real press would be mistaken for a bounce.
		//
		// Both clocks go: a microsecond baseline kept across an unwatched period
		// would measure the first press against an event the engine never judged,
		// and a dwell kept across it would classify that press with a press from
		// before the button was switched back on.
		manager->buttons[button].isBlocked = false;
		manager->buttons[button].previousUs = 0;
		manager->buttons[button].downUs = 0;
		manager->buttons[button].hasDwell = false;
		manager->buttons[button].lastDwellUs = 0;
	}

	LeaveCriticalSection(&manager->cs);
}

// Enable or disable monitoring for all buttons
// Parameters:
//   manager - Pointer to DebounceManager structure
//   monitored - true to enable monitoring, false to disable
void debounce_set_all_monitored(DebounceManager *manager, bool monitored)
{
	if (!manager)
		return;

	// Turning monitoring off must not strand a release that was already swallowed
	if (!monitored)
		release_deferred_buttons(manager, true);

	EnterCriticalSection(&manager->cs);

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		manager->buttons[i].isMonitored = monitored;

		if (!monitored)
			manager->buttons[i].isBlocked = false;
	}

	LeaveCriticalSection(&manager->cs);
}

// Get total number of blocked events across all buttons
// Parameters:
//   manager - Pointer to DebounceManager structure
// Returns:
//   Total number of blocked events
uint32_t debounce_get_total_blocks(DebounceManager *manager)
{
	if (!manager)
		return 0;

	EnterCriticalSection(&manager->cs);

	uint32_t total = 0;

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
		total += manager->buttons[i].blocks;

	LeaveCriticalSection(&manager->cs);

	return total;
}

// Total button presses the engine has seen since start
uint32_t debounce_get_total_presses(DebounceManager *manager)
{
	if (!manager)
		return 0;

	EnterCriticalSection(&manager->cs);

	const uint32_t presses = manager->presses;

	LeaveCriticalSection(&manager->cs);

	return presses;
}

// Get the blocked event count of a single button
uint32_t debounce_get_button_blocks(DebounceManager *manager, MouseButton button)
{
	if (!manager || button < 0 || button >= MOUSE_BUTTON_COUNT)
		return 0;

	EnterCriticalSection(&manager->cs);
	uint32_t blocks = manager->buttons[button].blocks;
	LeaveCriticalSection(&manager->cs);

	return blocks;
}

// Collect the buttons that have blocked at least one event
int debounce_collect_blocked_buttons(DebounceManager *manager, MouseButton *out_buttons, int max_count)
{
	if (!manager || !out_buttons || max_count <= 0)
		return 0;

	EnterCriticalSection(&manager->cs);

	int count = 0;

	for (int i = 0; i < MOUSE_BUTTON_COUNT && count < max_count; i++)
	{
		if (manager->buttons[i].blocks > 0)
			out_buttons[count++] = (MouseButton)i;
	}

	LeaveCriticalSection(&manager->cs);
	return count;
}

// Check if any button is currently being monitored
// Parameters:
//   manager - Pointer to DebounceManager structure
// Returns:
//   true if at least one button is monitored, false otherwise
bool debounce_is_any_monitored(DebounceManager *manager)
{
	if (!manager)
		return false;

	EnterCriticalSection(&manager->cs);

	bool any_monitored = false;
	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		if (manager->buttons[i].isMonitored)
		{
			any_monitored = true;
			break;
		}
	}

	LeaveCriticalSection(&manager->cs);
	return any_monitored;
}

// Check if every button is currently being monitored
// Parameters:
//   manager - Pointer to DebounceManager structure
// Returns:
//   true if all buttons are monitored, false otherwise
bool debounce_is_all_monitored(DebounceManager *manager)
{
	if (!manager)
		return false;

	EnterCriticalSection(&manager->cs);

	bool all_monitored = true;
	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		if (!manager->buttons[i].isMonitored)
		{
			all_monitored = false;
			break;
		}
	}

	LeaveCriticalSection(&manager->cs);
	return all_monitored;
}

// Count the buttons that are currently monitored
// Parameters:
//   manager - Pointer to DebounceManager structure
// Returns:
//   Number of monitored buttons (0 when the manager is invalid)
int debounce_count_monitored(DebounceManager *manager)
{
	if (!manager)
		return 0;

	EnterCriticalSection(&manager->cs);

	int count = 0;
	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		if (manager->buttons[i].isMonitored)
			count++;
	}

	LeaveCriticalSection(&manager->cs);
	return count;
}

// Reset all statistics (blocked counts, blocked states, wheel directions)
// Parameters:
//   manager - Pointer to DebounceManager structure
void debounce_reset_statistics(DebounceManager *manager)
{
	if (!manager)
		return;

	// A deferred release must be delivered before its bookkeeping is dropped,
	// otherwise the button would stay pressed inside the system.
	release_deferred_buttons(manager, true);

	EnterCriticalSection(&manager->cs);

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		manager->buttons[i].blocks = 0;
		manager->buttons[i].isBlocked = false;
		manager->buttons[i].isDeferringRelease = false;
		manager->buttons[i].wheelDirection = 0;
	}

	LeaveCriticalSection(&manager->cs);
}

// Check whether at least one release is currently deferred
// Parameters:
//   manager - Pointer to DebounceManager structure
// Returns:
//   true if a deferred release is pending
bool debounce_has_pending_deferrals(DebounceManager *manager)
{
	if (!manager)
		return false;

	EnterCriticalSection(&manager->cs);

	bool pending = false;
	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		if (manager->buttons[i].isDeferringRelease)
		{
			pending = true;
			break;
		}
	}

	LeaveCriticalSection(&manager->cs);
	return pending;
}

// Release every deferred button
// Parameters:
//   manager - Pointer to DebounceManager structure
//   force - true to release immediately, false to respect the deferral delay
static void release_deferred_buttons(DebounceManager *manager, bool force)
{
	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
		release_deferred_button(manager, i, force);
}

// Check for deferred releases and inject events if necessary
void debounce_check_deferred_releases(DebounceManager *manager)
{
	if (!manager)
		return;

	release_deferred_buttons(manager, false);
}

// Release every deferred button immediately, ignoring the deferral delay
// Used as a safety net when the deferred-release timer cannot be started.
void debounce_flush_deferred_releases(DebounceManager *manager)
{
	if (!manager)
		return;

	release_deferred_buttons(manager, true);
}

void debounce_set_defer_available(DebounceManager *manager, bool available)
{
	if (!manager)
		return;

	EnterCriticalSection(&manager->cs);
	manager->defer_available = available;
	LeaveCriticalSection(&manager->cs);
}

bool debounce_has_pending_work(DebounceManager *manager)
{
	if (!manager)
		return false;

	bool pending = false;

	EnterCriticalSection(&manager->cs);

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		if (manager->buttons[i].isDeferringRelease)
		{
			pending = true;
			break;
		}
	}

	LeaveCriticalSection(&manager->cs);
	return pending;
}

uint32_t debounce_injection_failures(void)
{
	return (uint32_t)InterlockedCompareExchange(&g_injection_failures, 0, 0);
}

uint32_t debounce_injection_refusals(void)
{
	return (uint32_t)InterlockedCompareExchange(&g_injection_refused, 0, 0);
}

bool debounce_take_injection_failure(void)
{
	return InterlockedExchange(&g_injection_failure_unread, 0) != 0;
}

void debounce_set_injection_sink(DebounceInjectionFn sink)
{
	// Tests only, and single threaded: the pointer is never swapped while an
	// injection is in flight, so no interlocking is needed here.
	g_injection_sink = sink;
}
