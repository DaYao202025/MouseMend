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
	// into SetTimer. The decision reads timestamp_us instead; this one is the coarse
	// witness that notices when the two clocks disagree.
	uint64_t timestamp;

	// Microseconds since boot, from QueryPerformanceCounter. 0 when the clock could
	// not be read, or when this is our own injected event.
	//
	// This is the absolute stamp, and the engine keeps its own per-button copy of it
	// rather than a difference computed here: a difference knows nothing about the
	// buttons the engine deliberately ignores, so an unmonitored button would
	// advance this stamp while the engine's baseline stood still - and enabling that
	// button mid-session would then measure the first press against a moment the
	// engine never judged.
	uint64_t timestamp_us;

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

// Signed wheel delta for a wheel message, 0 for anything else.
//
// Vertical and horizontal wheels carry the delta the same way, so one function
// serves both; the sign is what the reversal rule keys on. The parameters keep
// the hook's own types (WPARAM / DWORD) so the call site needs no narrowing cast.
int32_t mouse_hook_wheel_delta(WPARAM msg, DWORD mouse_data);

// Translate one raw hook notification into a MouseEvent.
//
// Returns false when the notification must not reach the engine at all: mouse
// movement, or a message that does not map to one of the tracked buttons.
//
// now_us is the QueryPerformanceCounter reading for this event, or 0 for an
// injected event (whose interval is not measured at all).
bool mouse_hook_build_event(WPARAM msg, PMSLLHOOKSTRUCT data,
							uint64_t now_tick, uint64_t now_us, MouseEvent *out);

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
