#pragma once

#include <windows.h>
#include <stdbool.h>
#include <stdint.h>

// Mouse button types
// The order is part of the persisted settings layout (Btn<N>_* registry values)
// and of the tray menu ID encoding, so do not reorder existing entries.
typedef enum
{
	MOUSE_BUTTON_UNKNOWN = -1,
	MOUSE_BUTTON_LEFT = 0,
	MOUSE_BUTTON_RIGHT,
	MOUSE_BUTTON_MIDDLE,
	MOUSE_BUTTON_X1,
	MOUSE_BUTTON_X2,
	MOUSE_BUTTON_WHEEL,
	MOUSE_BUTTON_HWHEEL,
	MOUSE_BUTTON_COUNT
} MouseButton;

// Mouse event structure
typedef struct
{
	MouseButton button;

	// Milliseconds since boot, from GetTickCount64.
	//
	// Kept in milliseconds on purpose: every timer, log line and display in the
	// program is built on it, and the deferral machinery feeds these values back
	// into SetTimer. Nothing that has to be *precise* should read this one - see
	// gap_us below.
	uint64_t timestamp;

	// Microseconds since the previous event of this same button, from
	// QueryPerformanceCounter. 0 when there is no previous event (the first press
	// after start-up, or the first after the hook was reinstalled).
	//
	// This exists because GetTickCount64 advances in steps of about 15.6 ms, so
	// every duration measured with it is 0 / 15.6 / 31.2 ... A 50 ms threshold
	// and a 60 ms threshold therefore block exactly the same set of gaps: the
	// three presets behave as two. The decision needs the real interval, and this
	// is the only place that measures one.
	//
	// Deliberately not a second timestamp: keeping the two clocks apart (one for
	// intervals, one for timers) is what keeps a unit mix-up from becoming a
	// stuck button.
	uint32_t gap_us;

	bool is_down;
	long x;
	long y;
	bool is_injected;
	int32_t data;
} MouseEvent;

// Mouse hook callback function type
typedef LRESULT(CALLBACK *MouseHookCallback)(const MouseEvent *event, void *user_data);

// Mouse hook manager
typedef struct
{
	HHOOK hook;
	MouseHookCallback callback;
	void *user_data;
	bool installed;

	// Every event the hook delivered, including mouse movement.
	// The health watchdog compares this with cursor movement: if the cursor
	// moves but this counter does not, the hook is no longer on the chain.
	volatile LONG event_count;
} MouseHookManager;

// Initialize mouse hook manager
bool mouse_hook_init(MouseHookManager *manager, MouseHookCallback callback, void *user_data);

// Install mouse hook
bool mouse_hook_install(MouseHookManager *manager);

// Uninstall mouse hook
void mouse_hook_uninstall(MouseHookManager *manager);

// Get button from WPARAM and MSLLHOOKSTRUCT
MouseButton mouse_hook_get_button(WPARAM wParam, PMSLLHOOKSTRUCT pdata);

// Check if button is pressed
bool mouse_hook_is_button_down(WPARAM wParam);

// Number of events the hook has delivered, movement included
LONG mouse_hook_event_count(const MouseHookManager *manager);

// Check whether a low-level mouse hook can be installed at all
// Uses its own local hook and never touches the manager, so it is safe to call
// from a process that is already filtering input.
bool mouse_hook_probe(void);

// Whether the calling thread is currently inside the hook callback.
//
// Injecting input from inside a low-level hook deadlocks: the injected event has
// to travel the hook chain again, and the chain head is the very thread that is
// already waiting inside SendInput. Windows only removes the hook after the
// timeout, so the rest of the system recovers while the blocked thread never
// does - the process can then only be removed by signing out.
//
// Every injection therefore asks this first. It is deliberately not an assert:
// refusing costs one lost release, deadlocking costs a reboot.
bool mouse_hook_in_callback(void);
