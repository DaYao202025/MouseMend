#include "hang_watchdog.h"
#include "crash_dump.h"
#include <stdint.h>

static HANDLE g_thread = NULL;
static HANDLE g_stop_event = NULL;

// Last heartbeat from the UI thread. Interlocked because the two sides are
// different threads; a torn read on x86 would look like a huge stall.
static volatile LONG64 g_beat = 0;

// Latched once a report has been written: one hang, one file. Repeating it
// every two seconds would fill the folder with copies of the same thing.
static volatile LONG g_reported = 0;

static HangReportCollectFn g_collector = NULL;

// The window whose responsiveness decides "stall" from "the clock moved".
static HWND g_window = NULL;

// Whether the UI thread still answers, asked with a timeout so this thread can
// never be the one that waits forever.
//
// WM_NULL is the cheapest message there is: it is not delivered to any handler
// beyond the default, so this cannot disturb whatever the user is doing.
static bool window_answers(void)
{
	HWND window = g_window;

	if (!window)
		return false;

	DWORD_PTR ignored = 0;
	LRESULT answered = SendMessageTimeoutW(window, WM_NULL, 0, 0,
										   SMTO_ABORTIFHUNG | SMTO_BLOCK, 2000, &ignored);

	return answered != 0;
}

HangVerdict hang_watchdog_judge(uint64_t now_ms, uint64_t beat_ms, bool window_answered)
{
	if (beat_ms == 0)
		return HANG_JUDGE_WAIT; // Startup: nothing has been promised yet

	if (now_ms < beat_ms)
		return HANG_JUDGE_JUMP; // The clock went backwards; nothing to judge

	uint64_t delta = now_ms - beat_ms;

	if (delta < HANG_WATCHDOG_TIMEOUT_MS)
		return HANG_JUDGE_WAIT;

	// A window that answers is not a hung process. This is what catches a short
	// sleep (under the jump factor below) and a clock corrected by hand.
	if (window_answered)
		return HANG_JUDGE_JUMP;

	// Silence this long is sleep, not a stall: no diagnostic is worth a report
	// produced by closing the lid.
	if (delta > (uint64_t)HANG_WATCHDOG_TIMEOUT_MS * HANG_WATCHDOG_JUMP_FACTOR)
		return HANG_JUDGE_JUMP;

	return HANG_JUDGE_STALL;
}

// Write the dump and the report for a hang that is happening right now.
static void capture_hang(void)
{
	static SupportReport report;

	static wchar_t dump[SUPPORT_PATH_CHARS];
	bool have_dump = crash_dump_write_current(dump, ARRAYSIZE(dump));

	if (g_collector)
		g_collector(&report);
	else
		support_bundle_prepare(&report, false);

	report.hung = true;

	static wchar_t bundle[SUPPORT_PATH_CHARS];
	if (support_bundle_write(&report, have_dump ? dump : NULL, bundle, ARRAYSIZE(bundle)))
	{
		if (have_dump)
			DeleteFileW(dump);

		return;
	}

	// The bundle could not be written: no writable folder, or the crash handler
	// was already inside the writer. Keep the dump where it is - it is the part
	// that says where the program stopped, and %TEMP% is still findable.
}

static DWORD WINAPI watchdog_thread(LPVOID param)
{
	(void)param;

	for (;;)
	{
		if (WaitForSingleObject(g_stop_event, HANG_WATCHDOG_POLL_MS) == WAIT_OBJECT_0)
			break;

		if (InterlockedCompareExchange(&g_reported, 0, 0) != 0)
			continue;

		uint64_t beat = (uint64_t)InterlockedCompareExchange64(&g_beat, 0, 0);
		if (beat == 0)
			continue; // No heartbeat yet: startup, nothing to judge

		uint64_t now = GetTickCount64();

		// Ask the window only when the arithmetic says something is wrong: a
		// SendMessageTimeout on every poll would be a message per two seconds
		// for nothing.
		bool answered = (now >= beat && now - beat >= HANG_WATCHDOG_TIMEOUT_MS)
							? window_answers()
							: false;

		switch (hang_watchdog_judge(now, beat, answered))
		{
		case HANG_JUDGE_WAIT:
			break;

		case HANG_JUDGE_JUMP:
			// Resume from sleep, a clock correction, or a window that is fine.
			// Re-baseline instead of reporting: the next real stall will still
			// be caught, and this one was our own arithmetic.
			hang_watchdog_beat();
			break;

		case HANG_JUDGE_STALL:
			InterlockedExchange(&g_reported, 1);
			capture_hang();
			break;
		}
	}

	return 0;
}

bool hang_watchdog_start(HWND watch_window, HangReportCollectFn collector)
{
	if (g_thread)
		return true;

	g_window = watch_window;
	g_collector = collector;
	InterlockedExchange64(&g_beat, 0);
	InterlockedExchange(&g_reported, 0);

	g_stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
	if (!g_stop_event)
		return false;

	g_thread = CreateThread(NULL, 0, watchdog_thread, NULL, 0, NULL);
	if (!g_thread)
	{
		CloseHandle(g_stop_event);
		g_stop_event = NULL;
		return false;
	}

	// Watching is not urgent work: it must never compete with the threads that
	// answer the user.
	SetThreadPriority(g_thread, THREAD_PRIORITY_BELOW_NORMAL);
	return true;
}

void hang_watchdog_stop(void)
{
	if (g_stop_event)
		SetEvent(g_stop_event);

	if (g_thread)
	{
		// Bounded on purpose. If the watcher happens to be inside the dump
		// writer, waiting for it without a limit would turn a clean exit into a
		// hang caused by the thing that watches for hangs.
		//
		// On timeout the handle and the pointer are deliberately kept, exactly
		// like learning_service_stop: the thread is still running and may be
		// reading the structures the caller is about to destroy, so closing the
		// handle here would only hide a live thread from us. Leaving it alone
		// means the process is about to exit with one thread inside it, which is
		// what the operating system is for.
		if (WaitForSingleObject(g_thread, 3000) == WAIT_OBJECT_0)
		{
			CloseHandle(g_thread);
			g_thread = NULL;
		}
		else
		{
			// The pointer stays as it is: the thread is still inside its loop and
			// reads g_stop_event at the top of every iteration. Clearing it here
			// would hand the thread a NULL handle, make its wait fail instantly,
			// and turn a clean shutdown into a busy loop - the exact opposite of
			// what this bound is for.
			return;
		}
	}

	if (g_stop_event)
	{
		CloseHandle(g_stop_event);
		g_stop_event = NULL;
	}
}

void hang_watchdog_beat(void)
{
	InterlockedExchange64(&g_beat, (LONG64)GetTickCount64());
}

bool hang_watchdog_triggered(void)
{
	return InterlockedCompareExchange(&g_reported, 0, 0) != 0;
}
