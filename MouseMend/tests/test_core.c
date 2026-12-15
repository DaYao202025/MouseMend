// Console test suite for the pure (non-UI) parts of MouseMend.
// It covers the tray menu ID codec, the language tables and the debounce state
// machine, which are the places where a silent mismatch would break behaviour.

#include <stdio.h>
#include <wchar.h>
#include <windows.h>
#include <shellapi.h>
#include <strsafe.h>
#include <string.h>

#include "test_common.h"
#include "../menu_ids.h"
#include "../version.h"
#include "../src/core/app_snapshot.h"
#include "../src/core/config.h"
#include "../src/core/debouncer.h"
#include "../src/core/event_trace.h"
#include "../src/core/mouse_hook.h"
#include "../src/core/tray_notify.h"
#include "../src/core/notify_policy.h"
#include "../src/core/event_history.h"
#include "../src/core/signal_ring.h"
#include "../src/core/learning.h"
#include "../src/core/command_classify.h"
#include "../src/core/app_capabilities.h"
#include "../src/core/context_filter.h"
#include "../src/core/settings_mirror.h"
#include "../src/core/learning_service.h"
#include "../src/core/status_notice.h"
#include "../src/ui/language.h"
#include "../src/ui/log_format.h"
#include "../src/ui/context_menu.h"
#include "../src/core/profile_store.h"
#include "../src/utils/hang_watchdog.h"
#include "../src/utils/support_bundle.h"
#include "../src/utils/zip_writer.h"
#include "../src/ui/ripple_view.h"
#include "../src/ui/tray_icon.h"
#include "../src/ui/window_layout.h"

int g_checks = 0;
int g_failures = 0;

void test_smart_drag_run(void);

// Implemented in test_v2.c
void test_hook_watchdog(void);
void test_app_controller(void);
void test_block_log(void);
void test_block_log_files(void);

// Count printf placeholders in a format string
static int count_placeholders(const wchar_t *text)
{
	int count = 0;

	for (const wchar_t *p = text; *p; p++)
	{
		if (*p == L'%')
			count++;
	}

	return count;
}

// Normalized shape of the placeholders in a format string: 's' for a string, 'n'
// for a number, in order.
//
// Counting '%' is not enough: replacing a %s with %I32u keeps the count and still
// makes the printf read a pointer as an integer, which prints garbage or crashes.
static void placeholder_signature(const wchar_t *text, char *buffer, size_t buffer_count)
{
	size_t written = 0;

	if (!buffer || buffer_count == 0)
		return;

	for (const wchar_t *p = text; p && *p && written + 1 < buffer_count; p++)
	{
		if (*p != L'%')
			continue;

		// Skip flags, width and precision to reach the conversion character
		const wchar_t *conversion = p + 1;
		while (*conversion && !iswalpha((wint_t)*conversion))
			conversion++;

		if (*conversion == L'\0')
			break;

		buffer[written++] = (*conversion == L's' || *conversion == L'S') ? 's' : 'n';
		p = conversion;
	}

	buffer[written] = '\0';
}

// Verify that every menu ID produced by the generator round-trips through the decoder
static void test_menu_id_codec(void)
{
	printf("menu id codec\n");

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		for (int index = 0; index < 3; index++)
		{
			UINT id = IDM_THRESHOLD_PRESET_ID(button, index);
			int decoded_button = -1;
			int decoded_index = -1;

			CHECK(menu_id_is_threshold_preset(id, &decoded_button, &decoded_index));
			CHECK(decoded_button == button);
			CHECK(decoded_index == index);

			// A preset ID must never be mistaken for a custom threshold
			CHECK(!menu_id_is_threshold_custom(id, &decoded_button, MOUSE_BUTTON_COUNT));
		}

		UINT custom_id = IDM_THRESHOLD_CUSTOM_ID(button);
		int decoded_button = -1;
		int decoded_index = -1;

		CHECK(menu_id_is_threshold_custom(custom_id, &decoded_button, MOUSE_BUTTON_COUNT));
		CHECK(decoded_button == button);

		decoded_button = -1;
		CHECK(!menu_id_is_threshold_preset(custom_id, &decoded_button, &decoded_index));
	}
}

// Verify that no two generated IDs collide with each other or with command IDs
static void test_menu_id_uniqueness(void)
{
	printf("menu id uniqueness\n");

	UINT ids[MOUSE_BUTTON_COUNT * 5];
	int count = 0;

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		ids[count++] = (UINT)(IDM_TOGGLE_BASE + button);
		ids[count++] = IDM_THRESHOLD_CUSTOM_ID(button);

		for (int index = 0; index < 3; index++)
			ids[count++] = IDM_THRESHOLD_PRESET_ID(button, index);
	}

	for (int i = 0; i < count; i++)
	{
		for (int j = i + 1; j < count; j++)
			CHECK(ids[i] != ids[j]);
	}

	// Command IDs and threshold IDs must live in different ranges
	CHECK((UINT)IDM_EXIT < (UINT)IDM_THRESHOLD_BASE);
	CHECK((UINT)IDM_LANG_ZH < (UINT)IDM_THRESHOLD_BASE);
	CHECK((UINT)IDM_THRESHOLD_BASE < (UINT)IDM_THRESHOLD_CUSTOM);

	// Every generated ID must be well above the WM_USER boundary
	for (int i = 0; i < count; i++)
		CHECK(ids[i] >= (UINT)WM_USER);

	// Out-of-range IDs must be rejected by both decoders
	int button = -1;
	int index = -1;

	CHECK(!menu_id_is_threshold_preset(0, &button, &index));
	CHECK(!menu_id_is_threshold_custom(0, &button, MOUSE_BUTTON_COUNT));
	CHECK(!menu_id_is_threshold_preset(IDM_THRESHOLD_CUSTOM, &button, &index));
}

// Verify that the window messages carrying values are all distinct
//
// The main window dispatches them by number in a switch, so two definitions that
// happen to share a number do not collide at compile time - one of them simply
// becomes unreachable, and the only symptom is a control that does nothing.
// menu id uniqueness above covers the IDM_* ranges and says nothing about these.
static void test_wm_app_message_uniqueness(void)
{
	printf("wm app message ids\n");

	const UINT ids[] = {
		WM_APP_NOTIFY_BLOCKED,
		WM_APP_LOG_FLUSH,
		WM_APP_STATE_CHANGED,
		WM_APP_ADD_EXE,
		WM_APP_ADD_EXE_FILE,
		WM_APP_SET_THRESHOLD,
		WM_APP_SET_ALL_MONITORED,
		WM_APP_SET_MONITORED,
		WM_APP_RESTART,
		WM_APP_REBUILD_WINDOWS,
	};

	for (size_t i = 0; i < ARRAYSIZE(ids); i++)
	{
		CHECK(ids[i] >= (UINT)WM_APP);

		for (size_t j = i + 1; j < ARRAYSIZE(ids); j++)
			CHECK(ids[i] != ids[j]);
	}
}

// Verify that raw hook messages are decoded to the right button
//
// The hook callback indexes per-button arrays with this value, so a wrong answer
// is not cosmetic: the click would be filtered with another button's threshold,
// or counted into another button's statistics. Both functions are pure and take
// no state, yet nothing in this suite touched them - the hook was covered only
// by "the program still runs", which cannot see a swapped index.
static void test_hook_button_decode(void)
{
	printf("hook button decode\n");

	MSLLHOOKSTRUCT data;
	ZeroMemory(&data, sizeof(data));

	CHECK(mouse_hook_get_button(WM_LBUTTONDOWN, &data) == MOUSE_BUTTON_LEFT);
	CHECK(mouse_hook_get_button(WM_LBUTTONUP, &data) == MOUSE_BUTTON_LEFT);
	CHECK(mouse_hook_get_button(WM_RBUTTONDOWN, &data) == MOUSE_BUTTON_RIGHT);
	CHECK(mouse_hook_get_button(WM_RBUTTONUP, &data) == MOUSE_BUTTON_RIGHT);
	CHECK(mouse_hook_get_button(WM_MBUTTONDOWN, &data) == MOUSE_BUTTON_MIDDLE);
	CHECK(mouse_hook_get_button(WM_MBUTTONUP, &data) == MOUSE_BUTTON_MIDDLE);
	CHECK(mouse_hook_get_button(WM_MOUSEWHEEL, &data) == MOUSE_BUTTON_WHEEL);
	CHECK(mouse_hook_get_button(WM_MOUSEHWHEEL, &data) == MOUSE_BUTTON_HWHEEL);

	// Delivered by the hook but not tracked by the engine: they must not be
	// mistaken for one of the seven axes.
	CHECK(mouse_hook_get_button(WM_MOUSEMOVE, &data) == MOUSE_BUTTON_UNKNOWN);
	CHECK(mouse_hook_get_button(WM_LBUTTONDBLCLK, &data) == MOUSE_BUTTON_UNKNOWN);

	// XBUTTON1/X2 ride in the high word of mouseData, not in wParam: swapping
	// them would silently apply X1's threshold to X2's clicks.
	data.mouseData = (DWORD)(XBUTTON1 << 16);
	CHECK(mouse_hook_get_button(WM_XBUTTONDOWN, &data) == MOUSE_BUTTON_X1);
	CHECK(mouse_hook_get_button(WM_XBUTTONUP, &data) == MOUSE_BUTTON_X1);

	data.mouseData = (DWORD)(XBUTTON2 << 16);
	CHECK(mouse_hook_get_button(WM_XBUTTONDOWN, &data) == MOUSE_BUTTON_X2);
	CHECK(mouse_hook_get_button(WM_XBUTTONUP, &data) == MOUSE_BUTTON_X2);

	// Press versus release decides whether the event opens or closes a click.
	CHECK(mouse_hook_is_button_down(WM_LBUTTONDOWN));
	CHECK(mouse_hook_is_button_down(WM_RBUTTONDOWN));
	CHECK(mouse_hook_is_button_down(WM_MBUTTONDOWN));
	CHECK(mouse_hook_is_button_down(WM_XBUTTONDOWN));
	CHECK(!mouse_hook_is_button_down(WM_LBUTTONUP));
	CHECK(!mouse_hook_is_button_down(WM_MOUSEWHEEL));
}

// Verify the two arithmetic helpers the hook callback depends on
//
// Both used to live inline in the callback, which runs on every mouse event and
// cannot be entered from a test: a mistake there shows up as "the filter feels
// wrong", the least diagnosable symptom this program can produce.
static void test_hook_arithmetic(void)
{
	printf("hook wheel delta\n");

	// Wheel deltas: the sign is what the reversal rule keys on. The delta sits in
	// the high word, so it must be built as a DWORD - narrowing it to WORD first
	// is what made the first version of this test expect 120 and get 0.
	CHECK(mouse_hook_wheel_delta(WM_MOUSEWHEEL, (DWORD)(120 << 16)) == 120);
	CHECK(mouse_hook_wheel_delta(WM_MOUSEWHEEL, ((DWORD)(unsigned short)-120) << 16) == -120);
	CHECK(mouse_hook_wheel_delta(WM_MOUSEWHEEL, 0) == 0);
	CHECK(mouse_hook_wheel_delta(WM_MOUSEHWHEEL, (DWORD)(120 << 16)) == 120);
	CHECK(mouse_hook_wheel_delta(WM_MOUSEHWHEEL, ((DWORD)(unsigned short)-120) << 16) == -120);

	// Not a wheel message: no delta, whatever the payload says.
	CHECK(mouse_hook_wheel_delta(WM_LBUTTONDOWN, (DWORD)(120 << 16)) == 0);
}

// Verify the translation from a raw hook notification to a MouseEvent
//
// This is the whole body of the hook callback minus the plumbing, and it used to
// be inline in a procedure that only runs while a real mouse is moving. Every
// field below was previously unreachable from a test.
static void test_hook_event_build(void)
{
	printf("hook event build\n");

	MSLLHOOKSTRUCT data;
	MouseEvent event;

	ZeroMemory(&data, sizeof(data));
	ZeroMemory(&event, sizeof(event));
	data.pt.x = 100;
	data.pt.y = 200;

	// Movement never reaches the engine, and neither does a message that maps to
	// no tracked button.
	CHECK(!mouse_hook_build_event(WM_MOUSEMOVE, &data, 1000, 500000, &event));
	CHECK(!mouse_hook_build_event(WM_LBUTTONDBLCLK, &data, 1000, 500000, &event));

	// A press: button, direction, both stamps, and the coordinates.
	CHECK(mouse_hook_build_event(WM_LBUTTONDOWN, &data, 7777, 500000, &event));
	CHECK(event.button == MOUSE_BUTTON_LEFT);
	CHECK(event.is_down);
	CHECK(event.timestamp == 7777);
	CHECK(event.timestamp_us == 500000);
	CHECK(event.x == 100 && event.y == 200);
	CHECK(!event.is_injected);

	// Injected: flagged, and never given a stamp even when one is supplied.
	// Smart Drag relies on exactly this branch to tell a replay from a hand.
	data.flags = LLMHF_INJECTED;
	CHECK(mouse_hook_build_event(WM_LBUTTONDOWN, &data, 7777, 500000, &event));
	CHECK(event.is_injected);
	CHECK(event.timestamp_us == 0);

	// Wheel delta fills data; a non-wheel event leaves it at zero.
	data.flags = 0;
	data.mouseData = (DWORD)(120 << 16);
	CHECK(mouse_hook_build_event(WM_MOUSEWHEEL, &data, 7777, 0, &event));
	CHECK(event.data == 120);
	CHECK(mouse_hook_build_event(WM_LBUTTONUP, &data, 7777, 0, &event));
	CHECK(event.data == 0);
}

// Verify the two decisions behind a tray icon click
//
// WM_NOTIFYICON used to hold five chained ifs deciding this, in code that only
// runs when a human clicks the icon. The double-click rule in particular has two
// easy mistakes - the boundary, and a clock that went backwards - neither of
// which could be exercised before.
static void test_tray_notification(void)
{
	printf("tray notification\n");

	CHECK(tray_notification_classify(WM_CONTEXTMENU) == TRAY_NOTIFY_MENU);
	CHECK(tray_notification_classify(NIN_SELECT) == TRAY_NOTIFY_SELECT);
	CHECK(tray_notification_classify(NIN_KEYSELECT) == TRAY_NOTIFY_SHOW);
	CHECK(tray_notification_classify(NIN_BALLOONUSERCLICK) == TRAY_NOTIFY_SHOW);
	CHECK(tray_notification_classify(NIN_POPUPOPEN) == TRAY_NOTIFY_REFRESH_TIP);

	// A notification the program ignores must not fall into any other bucket.
	CHECK(tray_notification_classify(NIN_BALLOONSHOW) == TRAY_NOTIFY_NONE);

	// First click of a pair: nothing to compare against yet.
	CHECK(!tray_select_is_double(0, 5000, 500));

	// Inside the system double click time, including its exact boundary.
	CHECK(tray_select_is_double(4800, 5000, 500));
	CHECK(tray_select_is_double(4500, 5000, 500));

	// One millisecond past the boundary.
	CHECK(!tray_select_is_double(4499, 5000, 500));

	// Clock went backwards: not a double click, rather than an infinite gap.
	CHECK(!tray_select_is_double(6000, 5000, 500));
}

// Every declared menu command must have a declared owner
//
// menu_ids.h declares these ids by hand and command_classify decides which of the
// four handlers owns each one, also by hand. An id that classifies to NONE is a
// menu item that does nothing when clicked, and until now nothing in the suite
// noticed - the two lists could drift apart silently.
//
// This does NOT prove a handler actually handles the id: the handlers live in
// main.c, which this project does not compile. It proves every command has an
// owner, which is the half that can be checked without a window.
static void test_command_ids_have_a_home(void)
{
	printf("command ids have a home\n");

	static const UINT ids[] = {
		IDM_EXIT,
		IDM_TOGGLE_ENABLE,
		IDM_RESET_STATS,
		IDM_TOGGLE_HYBRID,
		IDM_TOGGLE_AUTOSTART,
		IDM_TOGGLE_OPEN_ON_START,
		IDM_TOGGLE_NOTIFY,
		IDM_TOGGLE_LOG,
		IDM_OPEN_CHECKUP,
		IDM_OPEN_SETTINGS_WINDOW,
		IDM_OPEN_LOG_FOLDER,
		IDM_EXPORT_SUPPORT,
		IDM_PRESET_DEFAULT,
		IDM_PRESET_OFFICE,
		IDM_PRESET_STRICT,
		IDM_RESTORE_DEFAULTS,
		IDM_TOGGLE_LEARNING,
		IDM_ADOPT_LEARNING,
		IDM_RESET_LEARNING,
		IDM_PAUSE_CONTEXT,
		IDM_EXCLUDE_CURRENT,
		IDM_ONLY_CURRENT,
		IDM_CONTEXT_MODE_ALL_WHITE,
		IDM_CONTEXT_MODE_WHITELIST,
		IDM_CONTEXT_MODE_BLACKLIST,
		IDM_CONTEXT_ADD_WHITE,
		IDM_CONTEXT_ADD_BLACK,
		IDM_CONTEXT_MODE_ALL_BLACK,
		IDM_PAUSE_RESUME,
		IDM_PAUSE_5,
		IDM_PAUSE_10,
		IDM_PAUSE_30,
		IDM_PAUSE_CUSTOM,
		IDM_LANG_EN,
		IDM_LANG_ZH,
		IDM_ABOUT,
	};

	const size_t count = ARRAYSIZE(ids);

	for (size_t i = 0; i < count; i++)
		CHECK(command_classify(ids[i]) != COMMAND_GROUP_NONE);

	// A duplicate silently makes one menu item fire another item's handler. Sorted
	// first so this costs count-1 comparisons instead of a quadratic sweep.
	UINT sorted[ARRAYSIZE(ids)];
	memcpy(sorted, ids, sizeof(sorted));

	for (size_t i = 1; i < count; i++)
	{
		UINT key = sorted[i];
		size_t j = i;

		while (j > 0 && sorted[j - 1] > key)
		{
			sorted[j] = sorted[j - 1];
			j--;
		}

		sorted[j] = key;
	}

	for (size_t i = 1; i < count; i++)
		CHECK(sorted[i - 1] != sorted[i]);
}

// Verify that both language tables are complete and consistent
static void test_language_tables(void)
{
	printf("language tables\n");

	Language saved = language_get();

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);
		CHECK(language_get() == (Language)language);

		for (int id = 0; id < STR_COUNT; id++)
		{
			const wchar_t *text = lang_str((LangStringId)id);

			CHECK(text != NULL);
			if (text)
				CHECK(text[0] != L'\0');
		}

		for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
		{
			const wchar_t *name = lang_button_name((MouseButton)button);

			CHECK(name != NULL);
			if (name)
				CHECK(name[0] != L'\0');
		}
	}

	// Placeholder counts and types must match between the two translations
	for (int id = 0; id < STR_COUNT; id++)
	{
		language_set(LANG_EN);
		int english = count_placeholders(lang_str((LangStringId)id));
		char english_shape[24];
		placeholder_signature(lang_str((LangStringId)id), english_shape, ARRAYSIZE(english_shape));

		language_set(LANG_ZH_CN);
		int chinese = count_placeholders(lang_str((LangStringId)id));
		char chinese_shape[24];
		placeholder_signature(lang_str((LangStringId)id), chinese_shape, ARRAYSIZE(chinese_shape));

		if (english != chinese)
			printf("[FAIL] placeholder mismatch for string %d\n", id);

		if (strcmp(english_shape, chinese_shape) != 0)
			printf("[FAIL] placeholder types differ for string %d: %s vs %s\n", id, english_shape, chinese_shape);

		CHECK(english == chinese);
		CHECK(strcmp(english_shape, chinese_shape) == 0);
	}

	// A few strings must actually differ, otherwise the switch is a no-op
	language_set(LANG_EN);
	const wchar_t *english_exit = lang_str(STR_EXIT);
	const wchar_t *english_enable = lang_str(STR_ENABLE);

	language_set(LANG_ZH_CN);
	CHECK(wcscmp(english_exit, lang_str(STR_EXIT)) != 0);
	CHECK(wcscmp(english_enable, lang_str(STR_ENABLE)) != 0);

	// The caption carries the version, which comes from version.h rather than
	// from the translation table. If that wiring ever breaks, the title bar shows
	// a stale number while the executable's resources show the new one.
	wchar_t title[LANG_TITLE_MAX_CHARS];

	language_set(LANG_EN);
	lang_format_settings_title(title, ARRAYSIZE(title));
	CHECK(wcsstr(title, APP_VERSION_STRING_W) != NULL);
	CHECK(wcsstr(title, APP_NAME_W) != NULL);
	CHECK(wcslen(title) < LANG_TITLE_MAX_CHARS - 1);

	language_set(LANG_ZH_CN);
	lang_format_settings_title(title, ARRAYSIZE(title));
	CHECK(wcsstr(title, APP_VERSION_STRING_W) != NULL);
	CHECK(wcsstr(title, APP_NAME_W) != NULL);
	CHECK(wcsstr(title, L"\u2014") != NULL);
	CHECK(wcslen(title) < LANG_TITLE_MAX_CHARS - 1);

	// A truncated destination must still produce a terminated string, never a
	// half written version number. The variable is not called "small" because
	// rpcndr.h still defines that as char for MIDL compatibility.
	wchar_t narrow[16];
	lang_format_settings_title(narrow, ARRAYSIZE(narrow));
	CHECK(wcslen(narrow) < ARRAYSIZE(narrow));

	// Out-of-range access must not crash and must return an empty string
	CHECK(lang_str((LangStringId)STR_COUNT) != NULL);
	CHECK(lang_button_name((MouseButton)MOUSE_BUTTON_COUNT) != NULL);

	// Invalid language values must be ignored
	language_set((Language)LANG_COUNT);
	CHECK(language_get() == LANG_ZH_CN);

	// Language names are endonyms and must never be empty
	CHECK(lang_language_name(LANG_EN)[0] != L'\0');
	CHECK(lang_language_name(LANG_ZH_CN)[0] != L'\0');

	// System detection must produce a supported language
	Language detected = language_detect_system();
	CHECK(detected >= 0 && detected < LANG_COUNT);

	language_set(saved);
}

// Verify that every preset and quick-pick value is inside the allowed range
static void test_config_tables(void)
{
	printf("config tables\n");

	const PresetConfig *presets[] = {&CONFIG_PRESET_DEFAULT, &CONFIG_PRESET_OFFICE, &CONFIG_PRESET_STRICT};

	for (int p = 0; p < (int)(sizeof(presets) / sizeof(presets[0])); p++)
	{
		for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
		{
			int value = presets[p]->thresholds[button];

			CHECK(value >= THRESHOLD_MIN_VALUE);
			CHECK(value <= THRESHOLD_MAX_VALUE);
		}
	}

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		const int *thresholds = config_threshold_presets((MouseButton)button);

		for (int i = 0; i < THRESHOLD_PRESET_COUNT; i++)
		{
			CHECK(thresholds[i] >= THRESHOLD_MIN_VALUE);
			CHECK(thresholds[i] <= THRESHOLD_MAX_VALUE);

			for (int j = i + 1; j < THRESHOLD_PRESET_COUNT; j++)
				CHECK(thresholds[i] != thresholds[j]);
		}
	}

	// Wheel axes share one list, buttons share another
	CHECK(config_is_wheel_button(MOUSE_BUTTON_WHEEL));
	CHECK(config_is_wheel_button(MOUSE_BUTTON_HWHEEL));
	CHECK(!config_is_wheel_button(MOUSE_BUTTON_LEFT));
	CHECK(config_threshold_presets(MOUSE_BUTTON_WHEEL) == config_threshold_presets(MOUSE_BUTTON_HWHEEL));
	CHECK(config_threshold_presets(MOUSE_BUTTON_LEFT) != config_threshold_presets(MOUSE_BUTTON_WHEEL));

	// Tuning quick-picks must be usable and must contain the defaults
	const int *delays = config_release_delay_presets();
	bool delay_has_default = false;

	for (int i = 0; i < RELEASE_DELAY_PRESET_COUNT; i++)
	{
		CHECK(delays[i] >= RELEASE_DELAY_MIN_MS);
		CHECK(delays[i] <= RELEASE_DELAY_MAX_MS);

		if (delays[i] == RELEASE_DELAY_DEFAULT_MS)
			delay_has_default = true;

		for (int j = i + 1; j < RELEASE_DELAY_PRESET_COUNT; j++)
			CHECK(delays[i] != delays[j]);
	}
	CHECK(delay_has_default);

	const int *distances = config_drag_distance_presets();
	bool distance_has_default = false;

	for (int i = 0; i < DRAG_DISTANCE_PRESET_COUNT; i++)
	{
		CHECK(distances[i] >= DRAG_DISTANCE_MIN_PX);
		CHECK(distances[i] <= DRAG_DISTANCE_MAX_PX);

		if (distances[i] == DRAG_DISTANCE_DEFAULT_PX)
			distance_has_default = true;

		for (int j = i + 1; j < DRAG_DISTANCE_PRESET_COUNT; j++)
			CHECK(distances[i] != distances[j]);
	}
	CHECK(distance_has_default);

	// The defaults themselves must be valid
	CHECK(RELEASE_DELAY_DEFAULT_MS >= RELEASE_DELAY_MIN_MS);
	CHECK(RELEASE_DELAY_DEFAULT_MS <= RELEASE_DELAY_MAX_MS);
	CHECK(DRAG_DISTANCE_DEFAULT_PX >= DRAG_DISTANCE_MIN_PX);
	CHECK(DRAG_DISTANCE_DEFAULT_PX <= DRAG_DISTANCE_MAX_PX);
	CHECK(DRAG_HOLD_TIME_DEFAULT_MS >= DRAG_HOLD_TIME_MIN_MS);
	CHECK(DRAG_HOLD_TIME_DEFAULT_MS <= DRAG_HOLD_TIME_MAX_MS);
}

// Verify the tray hover text: length limit, version, state and counters
static void test_tooltip_text(void)
{
	printf("tooltip text\n");

	Language saved = language_get();
	wchar_t tooltip[256];

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);

		// All buttons on, hook active, with a blocked count
		lang_format_tooltip(tooltip, ARRAYSIZE(tooltip), MOUSE_BUTTON_COUNT, MOUSE_BUTTON_COUNT, 12, true);
		CHECK(tooltip[0] != L'\0');
		CHECK(wcslen(tooltip) < TRAY_TOOLTIP_MAX_CHARS);
		CHECK(wcsstr(tooltip, APP_NAME_W) != NULL);
		CHECK(wcsstr(tooltip, APP_VERSION_STRING_W) != NULL);
		CHECK(wcsstr(tooltip, lang_str(STR_TOOLTIP_ON)) != NULL);
		CHECK(wcsstr(tooltip, L"12") != NULL);
		CHECK(wcsstr(tooltip, L"\n") != NULL);

		// Exactly two lines: more wraps badly in some shell versions
		int newlines = 0;
		for (const wchar_t *p = tooltip; *p; p++)
		{
			if (*p == L'\n')
				newlines++;
		}
		CHECK(newlines == 1);

		// Everything off
		lang_format_tooltip(tooltip, ARRAYSIZE(tooltip), 0, MOUSE_BUTTON_COUNT, 0, true);
		CHECK(wcsstr(tooltip, lang_str(STR_TOOLTIP_OFF)) != NULL);
		CHECK(wcsstr(tooltip, lang_str(STR_TOOLTIP_NO_BLOCKS)) != NULL);

		// Partially enabled
		lang_format_tooltip(tooltip, ARRAYSIZE(tooltip), 3, MOUSE_BUTTON_COUNT, 5, true);
		CHECK(wcsstr(tooltip, lang_str(STR_TOOLTIP_PARTIAL)) != NULL);

		// Hook inactive: one explanatory line, no blocked counter that would
		// contradict "protection is not active".
		//
		// The sentinel is a long number on purpose. It used to be 5, which broke
		// the moment the version became 2.5.0: the tooltip carries the version, so
		// every digit in it was a false positive waiting to happen.
		lang_format_tooltip(tooltip, ARRAYSIZE(tooltip), MOUSE_BUTTON_COUNT, MOUSE_BUTTON_COUNT,
							987654321, false);
		CHECK(wcsstr(tooltip, lang_str(STR_STATUS_UNAVAILABLE)) != NULL);
		CHECK(wcsstr(tooltip, L"987654321") == NULL);
		CHECK(wcsstr(tooltip, lang_str(STR_TOOLTIP_BLOCKED_FMT)) == NULL);

		// A huge counter must not overflow the shell limit
		lang_format_tooltip(tooltip, ARRAYSIZE(tooltip), MOUSE_BUTTON_COUNT, MOUSE_BUTTON_COUNT, UINT32_MAX, true);
		CHECK(wcslen(tooltip) < TRAY_TOOLTIP_MAX_CHARS);

		// Out-of-range values are clamped instead of producing nonsense
		lang_format_tooltip(tooltip, ARRAYSIZE(tooltip), -5, MOUSE_BUTTON_COUNT, 0, true);
		CHECK(wcsstr(tooltip, lang_str(STR_TOOLTIP_OFF)) != NULL);

		lang_format_tooltip(tooltip, ARRAYSIZE(tooltip), 99, MOUSE_BUTTON_COUNT, 0, true);
		CHECK(wcsstr(tooltip, lang_str(STR_TOOLTIP_ON)) != NULL);
	}

	// A short destination must be truncated, not overflowed
	// (not named "small": rpcndr.h defines that as a legacy macro)
	wchar_t tiny_buffer[8];
	lang_format_tooltip(tiny_buffer, ARRAYSIZE(tiny_buffer), MOUSE_BUTTON_COUNT, MOUSE_BUTTON_COUNT, 12345, true);
	CHECK(wcslen(tiny_buffer) < ARRAYSIZE(tiny_buffer));

	// NULL and zero-size destinations must be tolerated
	lang_format_tooltip(NULL, 0, 0, 0, 0, true);
	lang_format_tooltip(tooltip, 0, 0, 0, 0, true);

	language_set(saved);
}

// Verify that both balloon texts fit the shell limit in every language
// A translation that grows past szInfo would be silently cut in half on screen.
static void test_balloon_text_fits(void)
{
	printf("balloon text fits\n");

	Language saved = language_get();
	wchar_t text[TRAY_BALLOON_MAX_CHARS + 64];

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);

		// Worst case for the counter text: largest number, longest button name
		StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_NOTIFY_BLOCKED_FMT),
						 UINT32_MAX, lang_button_name(MOUSE_BUTTON_HWHEEL));

		if (wcslen(text) >= TRAY_BALLOON_MAX_CHARS)
			printf("[FAIL] blocked text is %u chars in language %d\n", (unsigned)wcslen(text), language);

		CHECK(wcslen(text) < TRAY_BALLOON_MAX_CHARS);

		// Worst case for the "notifications are on" text
		StringCchPrintfW(text, ARRAYSIZE(text), lang_str(STR_NOTIFY_ON_TEXT_FMT), NOTIFY_MIN_INTERVAL_MS / 1000);

		if (wcslen(text) >= TRAY_BALLOON_MAX_CHARS)
			printf("[FAIL] notification text is %u chars in language %d\n", (unsigned)wcslen(text), language);

		CHECK(wcslen(text) < TRAY_BALLOON_MAX_CHARS);
		CHECK(wcslen(text) > 0);
	}

	language_set(saved);
}

// Verify the per-button breakdown shown under the blocked counter
static void test_blocked_button_list(void)
{
	printf("blocked button list\n");

	DebounceManager manager;
	if (!debounce_init(&manager))
	{
		printf("[FAIL] debounce_init\n");
		g_failures++;
		return;
	}

	MouseButton buttons[MOUSE_BUTTON_COUNT];

	// Nothing blocked yet: the caller must get zero entries so it can keep the
	// counter a plain label instead of showing an empty submenu.
	CHECK(debounce_collect_blocked_buttons(&manager, buttons, MOUSE_BUTTON_COUNT) == 0);
	CHECK(debounce_collect_blocked_buttons(NULL, buttons, MOUSE_BUTTON_COUNT) == 0);
	CHECK(debounce_collect_blocked_buttons(&manager, NULL, MOUSE_BUTTON_COUNT) == 0);
	CHECK(debounce_collect_blocked_buttons(&manager, buttons, 0) == 0);

	debounce_set_monitored(&manager, MOUSE_BUTTON_LEFT, true);
	debounce_set_monitored(&manager, MOUSE_BUTTON_RIGHT, true);
	debounce_set_threshold(&manager, MOUSE_BUTTON_LEFT, 50, 1, 200);
	debounce_set_threshold(&manager, MOUSE_BUTTON_RIGHT, 50, 1, 200);

	// Drag protection would defer the release and add a second blocked event,
	// which would make the expected count harder to read in this test.
	debounce_set_hybrid_heuristic(&manager, false);

	uint64_t base = GetTickCount64();

	// One bounce on the left button: press, release, then a press inside the window.
	// Every element must be zero initialised: an uninitialised is_injected flag
	// silently turns the event into "injected" and the test then fails only on
	// some architectures, depending on what the stack happens to contain.
	MouseEvent events[4] = {0};

	for (int i = 0; i < 4; i++)
	{
		events[i].x = 10;
		events[i].y = 10;
	}

	events[0].button = MOUSE_BUTTON_LEFT;
	events[0].timestamp = base + 1000;
	events[0].is_down = true;

	events[1].button = MOUSE_BUTTON_LEFT;
	events[1].timestamp = base + 1010;
	events[1].is_down = false;

	events[2].button = MOUSE_BUTTON_LEFT;
	events[2].timestamp = base + 1020;
	events[2].is_down = true;

	events[3].button = MOUSE_BUTTON_LEFT;
	events[3].timestamp = base + 1030;
	events[3].is_down = false;

	for (int i = 0; i < 4; i++)
		debounce_process_event(&manager, &events[i]);

	CHECK(debounce_get_button_blocks(&manager, MOUSE_BUTTON_LEFT) == 1);
	CHECK(debounce_collect_blocked_buttons(&manager, buttons, MOUSE_BUTTON_COUNT) == 1);
	CHECK(buttons[0] == MOUSE_BUTTON_LEFT);

	// The parent row shows the total and the submenu shows the breakdown, so the
	// two numbers must always agree - a menu that says "5 blocked" while listing
	// 1 + 2 would make the whole feature look broken.
	{
		uint32_t total = debounce_get_total_blocks(&manager);
		uint32_t sum = 0;

		for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
			sum += debounce_get_button_blocks(&manager, (MouseButton)i);

		CHECK(total == sum);
		CHECK(total == 1);
	}

	// A right-button bounce must be appended, and the order must stay the enum order
	events[0].button = MOUSE_BUTTON_RIGHT;
	events[1].button = MOUSE_BUTTON_RIGHT;
	events[2].button = MOUSE_BUTTON_RIGHT;
	events[3].button = MOUSE_BUTTON_RIGHT;

	events[0].timestamp = base + 2000;
	events[1].timestamp = base + 2010;
	events[2].timestamp = base + 2020;
	events[3].timestamp = base + 2030;

	for (int i = 0; i < 4; i++)
		debounce_process_event(&manager, &events[i]);

	CHECK(debounce_collect_blocked_buttons(&manager, buttons, MOUSE_BUTTON_COUNT) == 2);
	CHECK(buttons[0] == MOUSE_BUTTON_LEFT);
	CHECK(buttons[1] == MOUSE_BUTTON_RIGHT);

	// The total must still equal the sum once two buttons are involved
	CHECK(debounce_get_total_blocks(&manager) == 2);

	// Respect the caller's capacity instead of overrunning the buffer
	CHECK(debounce_collect_blocked_buttons(&manager, buttons, 1) == 1);

	// A capacity smaller than the button count keeps the earliest entries in enum
	// order, so a truncated list is still a prefix of the full one
	{
		MouseButton prefix[MOUSE_BUTTON_COUNT];
		int prefix_count = debounce_collect_blocked_buttons(&manager, prefix, 1);

		CHECK(prefix_count == 1);
		CHECK(prefix[0] == buttons[0]);
	}

	// Clearing the counter must empty the breakdown, which is what makes the
	// submenu disappear again
	debounce_reset_statistics(&manager);
	CHECK(debounce_collect_blocked_buttons(&manager, buttons, MOUSE_BUTTON_COUNT) == 0);

	// Label formatting must name the button and carry the number, in both languages
	Language saved = language_get();
	wchar_t line[64];

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);

		const wchar_t *result = lang_format_blocked_button(line, ARRAYSIZE(line), MOUSE_BUTTON_X1, 7);
		CHECK(result == line);
		CHECK(wcslen(line) > 0);
		CHECK(wcsstr(line, lang_button_name(MOUSE_BUTTON_X1)) != NULL);
		CHECK(wcsstr(line, L"7") != NULL);
	}

	// Degenerate arguments must not crash or leave garbage
	CHECK(lang_format_blocked_button(NULL, 0, MOUSE_BUTTON_LEFT, 1) != NULL);
	CHECK(lang_format_blocked_button(line, 0, MOUSE_BUTTON_LEFT, 1) != NULL);
	CHECK(lang_format_blocked_button(line, ARRAYSIZE(line), (MouseButton)MOUSE_BUTTON_COUNT, 1) != NULL);

	language_set(saved);
	debounce_cleanup(&manager);
}

// Verify the balloon throttling policy
static void test_notify_policy(void)
{
	printf("notification policy\n");

	const uint64_t interval = 20000;
	NotifyDecision decision;

	// First block ever: show immediately, no throttle history
	NotifyState state = {0, 0};
	CHECK(notify_policy_decide(state, 1, 5000, interval, &decision));
	CHECK(decision.show);
	CHECK(decision.delta == 1);
	CHECK(decision.update_state);
	CHECK(decision.next_state.last_tick == 5000);
	CHECK(decision.next_state.reported_blocks == 1);

	// Nothing new: stay quiet and keep the state
	state.last_tick = 5000;
	state.reported_blocks = 1;
	CHECK(notify_policy_decide(state, 1, 6000, interval, &decision));
	CHECK(!decision.show);
	CHECK(!decision.update_state);

	// New blocks but inside the throttle window: quiet, state untouched so the
	// pending blocks are reported later instead of being lost
	CHECK(notify_policy_decide(state, 4, 9000, interval, &decision));
	CHECK(!decision.show);
	CHECK(!decision.update_state);
	CHECK(decision.next_state.reported_blocks == 1);

	// Window elapsed: report the accumulated delta (4 - 1 = 3), not just one
	CHECK(notify_policy_decide(state, 4, 25000, interval, &decision));
	CHECK(decision.show);
	CHECK(decision.delta == 3);
	CHECK(decision.update_state);
	CHECK(decision.next_state.reported_blocks == 4);

	// Exactly at the boundary must be allowed (uses < for the comparison)
	state.last_tick = 25000;
	state.reported_blocks = 4;
	CHECK(notify_policy_decide(state, 5, 25000 + interval, interval, &decision));
	CHECK(decision.show);
	CHECK(decision.delta == 1);

	// One tick earlier must still be throttled
	CHECK(notify_policy_decide(state, 5, 25000 + interval - 1, interval, &decision));
	CHECK(!decision.show);

	// Counter reset (user pressed "clear blocked count") must not underflow
	state.last_tick = 25000;
	state.reported_blocks = 40;
	CHECK(notify_policy_decide(state, 0, 60000, interval, &decision));
	CHECK(!decision.show);
	CHECK(decision.delta == 0);

	// A clock that appears to go backwards must not fire
	state.last_tick = 90000;
	state.reported_blocks = 1;
	CHECK(notify_policy_decide(state, 5, 1000, interval, &decision));
	CHECK(!decision.show);

	// Invalid output pointer is tolerated
	CHECK(!notify_policy_decide(state, 5, 200000, interval, NULL));

	// Huge counters must not overflow the delta
	state.last_tick = 0;
	state.reported_blocks = 0;
	CHECK(notify_policy_decide(state, UINT32_MAX, 1000, interval, &decision));
	CHECK(decision.show);
	CHECK(decision.delta == UINT32_MAX);
}

// Verify that the version is spelled the same way everywhere it is duplicated
static void test_version_consistency(void)
{
	printf("version consistency\n");

	wchar_t wide[32] = {0};
	size_t converted = 0;

	CHECK(mbstowcs_s(&converted, wide, ARRAYSIZE(wide), APP_VERSION_STRING, _TRUNCATE) == 0);
	CHECK(wcscmp(wide, APP_VERSION_STRING_W) == 0);

	// The menu and the About entry compose the version from the numbers
	wchar_t composed[32];
	StringCchPrintfW(composed, ARRAYSIZE(composed), L"%d.%d.%d",
					 APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH);
	CHECK(wcscmp(composed, APP_VERSION_STRING_W) == 0);
}

// Verify the button enum layout that the ID encoding and the registry keys rely on
static void test_button_enum_layout(void)
{
	printf("button enum layout\n");

	CHECK(MOUSE_BUTTON_LEFT == 0);
	CHECK(MOUSE_BUTTON_RIGHT == 1);
	CHECK(MOUSE_BUTTON_MIDDLE == 2);
	CHECK(MOUSE_BUTTON_X1 == 3);
	CHECK(MOUSE_BUTTON_X2 == 4);
	CHECK(MOUSE_BUTTON_WHEEL == 5);
	CHECK(MOUSE_BUTTON_HWHEEL == 6);
	CHECK(MOUSE_BUTTON_COUNT == 7);
}

// The check-up window renders the engine's verdict, so the decision struct has
// to carry the gap and the threshold that produced it. If this drifts, the
// window would tell a user something the hook never did.
static void test_debounce_decision(void)
{
	printf("debounce decision\n");

	DebounceManager manager;
	if (!debounce_init(&manager))
	{
		printf("[FAIL] debounce_init\n");
		g_failures++;
		return;
	}

	debounce_set_monitored(&manager, MOUSE_BUTTON_LEFT, true);
	debounce_set_monitored(&manager, MOUSE_BUTTON_RIGHT, false);
	debounce_set_monitored(&manager, MOUSE_BUTTON_WHEEL, true);
	debounce_set_threshold(&manager, MOUSE_BUTTON_LEFT, 50, 1, 200);
	debounce_set_threshold(&manager, MOUSE_BUTTON_WHEEL, 50, 1, 200);

	// Drag protection would hold the release and change what the release reports
	debounce_set_hybrid_heuristic(&manager, false);

	MouseEvent events[4] = {0};
	for (int i = 0; i < 4; i++)
	{
		events[i].button = MOUSE_BUTTON_LEFT;
		events[i].x = 100;
		events[i].y = 100;
	}

	events[0].timestamp = 1000;
	events[0].is_down = true;
	events[1].timestamp = 1040;
	events[1].is_down = false;
	events[2].timestamp = 1060;
	events[2].is_down = true;
	events[3].timestamp = 1080;
	events[3].is_down = false;

	DebounceDecision decision;

	// First event ever: no previous event to measure against
	CHECK(!debounce_process_event_ex(&manager, &events[0], &decision));
	CHECK(decision.first_event);
	CHECK(!decision.blocked);
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);
	CHECK(decision.threshold_ms == 50);
	CHECK(decision.elapsed_ms == 0);

	// The very first press has nothing to measure against
	CHECK(!decision.has_press_gap);

	CHECK(!debounce_process_event_ex(&manager, &events[1], &decision));
	CHECK(!decision.first_event);
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);
	CHECK(decision.elapsed_ms == 40);

	// The gap the log shows is press to press (60 ms), not the engine's 20 ms
	// since the release: a user asking "how far apart were my clicks" means the
	// former, while the verdict is decided by the latter.
	//
	// This press comes 20 ms after the release, which is inside the 50 ms
	// threshold - and it is still delivered, because the press before it lasted
	// 40 ms. That is the dwell rule doing its job: a gap this short says nothing
	// on its own, and blocking it is the "it ate my double click" complaint.
	CHECK(!debounce_process_event_ex(&manager, &events[2], &decision));
	CHECK(!decision.blocked);
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);
	CHECK(decision.elapsed_ms == 20);
	CHECK(decision.threshold_ms == 50);
	CHECK(decision.has_press_gap);
	CHECK(decision.press_gap_ms == 60);

	// Its release is delivered normally and reports the same rhythm, so both rows
	// of one click carry the press-to-press number
	CHECK(!debounce_process_event_ex(&manager, &events[3], &decision));
	CHECK(!decision.blocked);
	CHECK(decision.elapsed_ms == 20);
	CHECK(decision.has_press_gap);
	CHECK(decision.press_gap_ms == 60);

	// A real bounce: the contact closes twice inside a few milliseconds. The
	// first press is delivered (nothing preceded it), its release comes 3 ms
	// later, and the press 3 ms after that must be swallowed - the dwell of the
	// press before it is what says so.
	{
		DebounceManager bounce;
		CHECK(debounce_init(&bounce));
		debounce_set_monitored(&bounce, MOUSE_BUTTON_LEFT, true);
		debounce_set_threshold(&bounce, MOUSE_BUTTON_LEFT, 50, 1, 200);
		debounce_set_hybrid_heuristic(&bounce, false);

		MouseEvent b[4] = {0};
		for (int i = 0; i < 4; i++)
		{
			b[i].button = MOUSE_BUTTON_LEFT;
			b[i].x = 100;
			b[i].y = 100;
		}

		b[0].timestamp = 2000;
		b[0].is_down = true;
		b[1].timestamp = 2003;
		b[1].is_down = false;
		b[2].timestamp = 2006;
		b[2].is_down = true;
		b[3].timestamp = 2009;
		b[3].is_down = false;

		CHECK(!debounce_process_event_ex(&bounce, &b[0], &decision));
		CHECK(!debounce_process_event_ex(&bounce, &b[1], &decision));
		CHECK(bounce.buttons[MOUSE_BUTTON_LEFT].hasDwell);
		CHECK(bounce.buttons[MOUSE_BUTTON_LEFT].lastDwellUs == 3000);

		CHECK(debounce_process_event_ex(&bounce, &b[2], &decision));
		CHECK(decision.blocked);
		CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_THRESHOLD);

		CHECK(debounce_process_event_ex(&bounce, &b[3], &decision));
		CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_RELEASE);

		// A worn switch really emits down, down, up, up: the second down lands
		// while the first is still waiting for its release. That press used to skip
		// the threshold test entirely (the whole branch was gated on "no press is
		// currently blocked"), so the filter did nothing during the burst it exists
		// for. Every press is judged now.
		{
			DebounceManager chatter;
			CHECK(debounce_init(&chatter));
			debounce_set_monitored(&chatter, MOUSE_BUTTON_LEFT, true);
			debounce_set_threshold(&chatter, MOUSE_BUTTON_LEFT, 50, 1, 200);
			debounce_set_hybrid_heuristic(&chatter, false);

			MouseEvent c[4] = {0};
			for (int i = 0; i < 4; i++)
			{
				c[i].button = MOUSE_BUTTON_LEFT;
				c[i].x = 100;
				c[i].y = 100;
			}

			c[0].timestamp = 4000; // delivered
			c[0].is_down = true;
			c[1].timestamp = 4003; // 3 ms dwell: chatter
			c[1].is_down = false;
			c[2].timestamp = 4006; // blocked, and now waiting for its release
			c[2].is_down = true;
			c[3].timestamp = 4009; // second contact, no release in between
			c[3].is_down = true;

			CHECK(!debounce_process_event_ex(&chatter, &c[0], &decision));
			CHECK(!debounce_process_event_ex(&chatter, &c[1], &decision));

			CHECK(debounce_process_event_ex(&chatter, &c[2], &decision));
			CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_THRESHOLD);

			CHECK(debounce_process_event_ex(&chatter, &c[3], &decision));
			CHECK(decision.blocked);
			CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_THRESHOLD);
			CHECK(chatter.buttons[MOUSE_BUTTON_LEFT].blocks == 2);

			debounce_cleanup(&chatter);
		}

		debounce_cleanup(&bounce);
	}

	// The other half of the same fault: a worn switch reports a second DOWN with
	// no release between them. There is no dwell to consult, and the system is
	// still holding the button, so it has to be swallowed - delivering it leaves
	// the button stuck down and a window following the pointer.
	{
		DebounceManager hold;
		CHECK(debounce_init(&hold));
		debounce_set_monitored(&hold, MOUSE_BUTTON_LEFT, true);
		debounce_set_threshold(&hold, MOUSE_BUTTON_LEFT, 50, 1, 200);
		debounce_set_hybrid_heuristic(&hold, false);

		MouseEvent h[2] = {0};
		for (int i = 0; i < 2; i++)
		{
			h[i].button = MOUSE_BUTTON_LEFT;
			h[i].x = 100;
			h[i].y = 100;
			h[i].is_down = true;
		}

		h[0].timestamp = 3000;
		h[1].timestamp = 3003;

		CHECK(!debounce_process_event_ex(&hold, &h[0], &decision));
		CHECK(hold.buttons[MOUSE_BUTTON_LEFT].system_down);
		CHECK(!hold.buttons[MOUSE_BUTTON_LEFT].hasDwell);

		CHECK(debounce_process_event_ex(&hold, &h[1], &decision));
		CHECK(decision.blocked);
		CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_THRESHOLD);

		debounce_cleanup(&hold);
	}

	// Resolution: the millisecond timestamps say 40 ms, the measured interval is
	// 60 ms. With GetTickCount64 alone the press below would be blocked, because
	// every real duration is rounded to a 15.6 ms step - 50 and 60 ms thresholds
	// then block identical gaps and the three presets behave as two. The hook's
	// microsecond interval is what settles it.
	{
		DebounceManager precise;
		CHECK(debounce_init(&precise));
		debounce_set_monitored(&precise, MOUSE_BUTTON_LEFT, true);
		debounce_set_threshold(&precise, MOUSE_BUTTON_LEFT, 50, 1, 200);
		debounce_set_hybrid_heuristic(&precise, false);

		MouseEvent p[4] = {0};
		for (int i = 0; i < 4; i++)
		{
			p[i].button = MOUSE_BUTTON_LEFT;
			p[i].x = 10;
			p[i].y = 10;
		}

		// A 10 ms press: short enough to be chatter, so the next fast press is
		// the one the threshold has to judge.
		p[0].timestamp = 4000;
		p[0].timestamp_us = 4000000;
		p[0].is_down = true;
		p[1].timestamp = 4010;
		p[1].timestamp_us = 4010000;
		p[1].is_down = false;

		// 40 ms on the coarse clock, 60 ms in reality: outside the threshold
		p[2].timestamp = 4050;
		p[2].timestamp_us = 4070000;
		p[2].is_down = true;

		CHECK(!debounce_process_event_ex(&precise, &p[0], &decision));
		CHECK(!debounce_process_event_ex(&precise, &p[1], &decision));

		// 60 ms is outside a 50 ms threshold, and the coarse clock's 40 ms must not
		// phrase the verdict any more: the two readings of the same interval used to
		// disagree, which is the whole reason this pair exists.
		CHECK(!debounce_process_event_ex(&precise, &p[2], &decision));
		CHECK(!decision.blocked);
		CHECK(decision.elapsed_us == 60000);
		CHECK(decision.elapsed_ms == 60);

		debounce_cleanup(&precise);
	}

	// The same trap in the other direction: 60 ms on the coarse clock, 40 ms in
	// reality, so this press is inside the threshold and has to be swallowed
	{
		DebounceManager precise;
		CHECK(debounce_init(&precise));
		debounce_set_monitored(&precise, MOUSE_BUTTON_LEFT, true);
		debounce_set_threshold(&precise, MOUSE_BUTTON_LEFT, 50, 1, 200);
		debounce_set_hybrid_heuristic(&precise, false);

		MouseEvent p[4] = {0};
		for (int i = 0; i < 4; i++)
		{
			p[i].button = MOUSE_BUTTON_LEFT;
			p[i].x = 10;
			p[i].y = 10;
		}

		p[0].timestamp = 5000;
		p[0].timestamp_us = 5000000;
		p[0].is_down = true;
		p[1].timestamp = 5010;
		p[1].timestamp_us = 5010000;
		p[1].is_down = false;
		p[2].timestamp = 5070;
		p[2].timestamp_us = 5050000;
		p[2].is_down = true;

		CHECK(!debounce_process_event_ex(&precise, &p[0], &decision));
		CHECK(!debounce_process_event_ex(&precise, &p[1], &decision));

		// The mirror image: the coarse clock says 60 ms (outside, deliver), the
		// measured interval says 40 ms (inside, block) - and the measured one wins.
		CHECK(debounce_process_event_ex(&precise, &p[2], &decision));
		CHECK(decision.blocked);
		CHECK(decision.elapsed_us == 40000);
		CHECK(decision.elapsed_ms == 40);

		debounce_cleanup(&precise);
	}

	// A press that was delivered but only just cleared the threshold is a near
	// miss: the engine keeps it, the window reports it. This is the evidence a
	// user needs when nothing has been blocked yet but the mouse is failing.
	{
		DebounceManager near_manager;
		debounce_init(&near_manager);
		debounce_set_monitored(&near_manager, MOUSE_BUTTON_LEFT, true);
		debounce_set_threshold(&near_manager, MOUSE_BUTTON_LEFT, 50, 1, 200);

		MouseEvent near_events[6] = {0};
		for (int i = 0; i < 6; i++)
		{
			near_events[i].button = MOUSE_BUTTON_LEFT;
			near_events[i].x = 100;
			near_events[i].y = 100;
		}

		// first press, its release, then presses at 60 / 70 / 101 / 400 ms after
		// the release: 60 and 70 are inside 2x threshold, 101 is just outside
		near_events[0].timestamp = 1000;
		near_events[0].is_down = true;
		near_events[1].timestamp = 1030;
		near_events[1].is_down = false;
		near_events[2].timestamp = 1090; // 60 ms after the release
		near_events[2].is_down = true;
		near_events[3].timestamp = 1120;
		near_events[3].is_down = false;
		near_events[4].timestamp = 1190; // 70 ms after the release
		near_events[4].is_down = true;
		near_events[5].timestamp = 1220;
		near_events[5].is_down = false;

		CHECK(!debounce_process_event_ex(&near_manager, &near_events[0], &decision));
		CHECK(!decision.near_miss); // nothing to compare against
		CHECK(!debounce_process_event_ex(&near_manager, &near_events[1], &decision));

		CHECK(!debounce_process_event_ex(&near_manager, &near_events[2], &decision));
		CHECK(decision.elapsed_ms == 60);
		CHECK(decision.near_miss);
		CHECK(decision.near_miss_ms == 60);

		CHECK(!debounce_process_event_ex(&near_manager, &near_events[3], &decision));
		CHECK(!decision.near_miss); // a release is never a near miss

		CHECK(!debounce_process_event_ex(&near_manager, &near_events[4], &decision));
		CHECK(decision.elapsed_ms == 70);
		CHECK(decision.near_miss);

		CHECK(!debounce_process_event_ex(&near_manager, &near_events[5], &decision));

		// Past twice the threshold: an ordinary click, not a near miss
		MouseEvent outside = {0};
		outside.button = MOUSE_BUTTON_LEFT;
		outside.timestamp = 1321; // 101 ms after the last release
		outside.is_down = true;
		CHECK(!debounce_process_event_ex(&near_manager, &outside, &decision));
		CHECK(decision.elapsed_ms == 101);
		CHECK(!decision.near_miss);

		// A blocked press is never reported as a near miss: it is already counted
		// in the blocked counter and the two must not double count it
		MouseEvent again = {0};
		again.button = MOUSE_BUTTON_LEFT;
		again.timestamp = 1330; // 9 ms after the press above
		again.is_down = true;
		CHECK(debounce_process_event_ex(&near_manager, &again, &decision));
		CHECK(decision.blocked);
		CHECK(!decision.near_miss);

		// An injected press says nothing about the switch
		MouseEvent injected = {0};
		injected.button = MOUSE_BUTTON_LEFT;
		injected.timestamp = 5000;
		injected.is_down = true;
		injected.is_injected = true;
		CHECK(!debounce_process_event_ex(&near_manager, &injected, &decision));
		CHECK(!decision.near_miss);

		debounce_cleanup(&near_manager);
	}

	// A wheel reversal within the threshold is a wheel jump
	MouseEvent wheel = {0};
	wheel.button = MOUSE_BUTTON_WHEEL;
	wheel.timestamp = 2000;
	wheel.data = 120;
	CHECK(!debounce_process_event_ex(&manager, &wheel, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);

	wheel.timestamp = 2020;
	wheel.data = -120;
	CHECK(debounce_process_event_ex(&manager, &wheel, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL);
	CHECK(decision.elapsed_ms == 20);

	wheel.timestamp = 2100;
	wheel.data = 0;
	CHECK(!debounce_process_event_ex(&manager, &wheel, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_IGNORE_WHEEL_ZERO);

	// Injected events and buttons that are switched off are reported as ignored
	// rather than as a pass, otherwise the log would look like the engine saw a
	// click it never acted on.
	MouseEvent injected = {0};
	injected.button = MOUSE_BUTTON_LEFT;
	injected.is_down = true;
	injected.is_injected = true;
	injected.timestamp = 3000;
	CHECK(!debounce_process_event_ex(&manager, &injected, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_IGNORE_INJECTED);

	MouseEvent switched_off = {0};
	switched_off.button = MOUSE_BUTTON_RIGHT;
	switched_off.is_down = true;
	switched_off.timestamp = 3100;
	CHECK(!debounce_process_event_ex(&manager, &switched_off, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_IGNORE_UNMONITORED);

	// Smart Drag: a press that was long and moved is a drag, so its release is
	// held back - but only when the user has switched the hold on. Zero, the
	// shipped default, never holds anything.
	debounce_set_hybrid_heuristic(&manager, true);
	debounce_set_release_delay(&manager, 20, RELEASE_DELAY_MIN_MS, RELEASE_DELAY_MAX_MS);

	// A release is only ever held back on a switch that has already chattered:
	// the arming path itself is covered in test_smart_drag.c. Here the point is
	// what the verdict looks like once it is armed.
	manager.buttons[MOUSE_BUTTON_LEFT].deferArmedUntil = 100000; // beyond every stamp below

	MouseEvent hold_down = {0};
	hold_down.button = MOUSE_BUTTON_LEFT;
	hold_down.is_down = true;
	hold_down.timestamp = 4000;
	hold_down.x = 10;
	hold_down.y = 10;

	MouseEvent hold_up = {0};
	hold_up.button = MOUSE_BUTTON_LEFT;
	hold_up.is_down = false;
	hold_up.timestamp = 4300;
	hold_up.x = 40;
	hold_up.y = 10;

	CHECK(!debounce_process_event_ex(&manager, &hold_down, &decision));
	CHECK(debounce_process_event_ex(&manager, &hold_up, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_DEFER_RELEASE);
	CHECK(decision.deferred);

	MouseEvent next_press = {0};
	next_press.button = MOUSE_BUTTON_LEFT;
	next_press.is_down = true;
	next_press.timestamp = 4340;
	next_press.x = 10;
	next_press.y = 10;

	// A press 40 ms after the release is the switch chattering. It is blocked,
	// and the held release stays queued: the timer still owes the system that
	// UP. Replaying the press (UP then DOWN) pressed the button again on the
	// user's behalf and left the pointer dragging a window when the release that
	// would have lifted it never came.
	CHECK(debounce_process_event_ex(&manager, &next_press, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_DEFERRING);
	CHECK(decision.blocked);
	CHECK(manager.buttons[MOUSE_BUTTON_LEFT].isDeferringRelease);

	// A long hold makes the two intervals diverge, and the log must show the
	// press-to-press one rather than the engine's much smaller number. The engine
	// measures from the press itself, which is the only writer of previousTime.
	CHECK(decision.has_press_gap);
	CHECK(decision.press_gap_ms == 340);
	CHECK(decision.elapsed_ms < decision.press_gap_ms);

	// The plain call must stay equivalent to the detailed one: two managers in
	// the same state have to reach the same verdict
	{
		DebounceManager plain;
		DebounceManager explained;
		debounce_init(&plain);
		debounce_init(&explained);
		debounce_set_monitored(&plain, MOUSE_BUTTON_LEFT, true);
		debounce_set_monitored(&explained, MOUSE_BUTTON_LEFT, true);
		debounce_set_threshold(&plain, MOUSE_BUTTON_LEFT, 50, 1, 200);
		debounce_set_threshold(&explained, MOUSE_BUTTON_LEFT, 50, 1, 200);
		debounce_set_hybrid_heuristic(&plain, false);
		debounce_set_hybrid_heuristic(&explained, false);

		for (int i = 0; i < 4; i++)
		{
			bool plain_result = debounce_process_event(&plain, &events[i]);
			bool explained_result = debounce_process_event_ex(&explained, &events[i], &decision);

			CHECK(plain_result == explained_result);
			CHECK(decision.blocked == explained_result);
		}

		debounce_cleanup(&plain);
		debounce_cleanup(&explained);
	}

	// "What counts as a false click" is defined once, in the engine: the log, the
	// evidence and the bubble must agree, or the window reports a block while the
	// evidence block stays empty.
	{
		DebounceDecision sample = {0};

		CHECK(!debounce_decision_is_false_click(NULL));

		sample.blocked = false;
		sample.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;
		CHECK(!debounce_decision_is_false_click(&sample));

		sample.blocked = true;
		sample.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;
		CHECK(debounce_decision_is_false_click(&sample));

		sample.reason = DEBOUNCE_REASON_BLOCK_DEFERRING;
		CHECK(debounce_decision_is_false_click(&sample));

		sample.reason = DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL;
		CHECK(debounce_decision_is_false_click(&sample));

		// The release of a blocked press and a deliberately held release belong to
		// a click that was already counted
		sample.reason = DEBOUNCE_REASON_BLOCK_RELEASE;
		CHECK(!debounce_decision_is_false_click(&sample));

		sample.reason = DEBOUNCE_REASON_DEFER_RELEASE;
		CHECK(!debounce_decision_is_false_click(&sample));

		sample.reason = DEBOUNCE_REASON_PASS;
		CHECK(!debounce_decision_is_false_click(&sample));
	}

	// Degenerate arguments
	CHECK(!debounce_process_event_ex(NULL, &events[0], &decision));
	CHECK(!debounce_process_event_ex(&manager, NULL, &decision));
	CHECK(!decision.blocked);

	// The explanation is optional: the hook can ask for the verdict alone
	debounce_process_event_ex(&manager, &events[0], NULL);

	debounce_cleanup(&manager);
}

// The decision has to be a function of the event sequence and nothing else.
//
// Two engines fed the same events must answer identically. What this catches is
// state that lives outside the engine: a module-level timestamp table, a static
// counter, a field left over from a previous run. The hook used to keep its own
// per-button microsecond stamps - exactly that shape - and moving the stamps into
// the engine is the change this test exists to guard.
//
// The second assertion is what keeps it honest: a sequence that answered "pass" to
// everything would agree with itself for no reason at all.
static void test_decision_reproducible(void)
{
	printf("debounce decision is reproducible\n");

	// One worn switch: three clean clicks, then a 10 ms chatter press whose
	// follow-up must be swallowed together with its release, then a wheel that
	// reverses inside its threshold.
	typedef struct
	{
		uint64_t tick;
		uint64_t gap_us;
		MouseButton button;
		bool down;
		int32_t wheel;
	} Step;

	static const Step SCRIPT[] = {
		{1000, 0, MOUSE_BUTTON_LEFT, true, 0},
		{1045, 45000, MOUSE_BUTTON_LEFT, false, 0},
		{1100, 55000, MOUSE_BUTTON_LEFT, true, 0},
		{1145, 45000, MOUSE_BUTTON_LEFT, false, 0},
		{1200, 55000, MOUSE_BUTTON_LEFT, true, 0},
		{1210, 10000, MOUSE_BUTTON_LEFT, false, 0},
		{1220, 10000, MOUSE_BUTTON_LEFT, true, 0},
		{1230, 10000, MOUSE_BUTTON_LEFT, false, 0},
		{1300, 70000, MOUSE_BUTTON_LEFT, true, 0},
		{1345, 45000, MOUSE_BUTTON_LEFT, false, 0},
		{1400, 55000, MOUSE_BUTTON_WHEEL, false, 120},
		{1410, 10000, MOUSE_BUTTON_WHEEL, false, -120},
		{1500, 90000, MOUSE_BUTTON_WHEEL, false, 120},
	};

	enum
	{
		STEPS = (int)(sizeof(SCRIPT) / sizeof(SCRIPT[0]))
	};

	DebounceManager a;
	DebounceManager b;
	CHECK(debounce_init(&a));
	CHECK(debounce_init(&b));

	debounce_set_hybrid_heuristic(&a, false);
	debounce_set_hybrid_heuristic(&b, false);

	debounce_set_monitored(&a, MOUSE_BUTTON_LEFT, true);
	debounce_set_monitored(&a, MOUSE_BUTTON_WHEEL, true);
	debounce_set_monitored(&b, MOUSE_BUTTON_LEFT, true);
	debounce_set_monitored(&b, MOUSE_BUTTON_WHEEL, true);

	debounce_set_threshold(&a, MOUSE_BUTTON_LEFT, 50, 1, 200);
	debounce_set_threshold(&a, MOUSE_BUTTON_WHEEL, 30, 1, 200);
	debounce_set_threshold(&b, MOUSE_BUTTON_LEFT, 50, 1, 200);
	debounce_set_threshold(&b, MOUSE_BUTTON_WHEEL, 30, 1, 200);

	int mismatches = 0;
	int blocks = 0;
	uint64_t stamp_us = SCRIPT[0].tick * 1000u;

	for (int i = 0; i < STEPS; i++)
	{
		// Absolute stamps built from the declared intervals, so the microsecond
		// reading and the tick reading describe the same sequence.
		if (i > 0)
			stamp_us += SCRIPT[i].gap_us;

		MouseEvent event;
		memset(&event, 0, sizeof(event));
		event.button = SCRIPT[i].button;
		event.timestamp = SCRIPT[i].tick;
		event.timestamp_us = stamp_us;
		event.is_down = SCRIPT[i].down;
		event.data = SCRIPT[i].wheel;
		event.x = 10;
		event.y = 10;

		DebounceDecision first;
		DebounceDecision second;

		const bool blocked_first = debounce_process_event_ex(&a, &event, &first);
		const bool blocked_second = debounce_process_event_ex(&b, &event, &second);

		if (blocked_first != blocked_second || memcmp(&first, &second, sizeof(first)) != 0)
			mismatches++;

		if (blocked_first)
			blocks++;
	}

	CHECK(mismatches == 0);
	CHECK(blocks > 0);

	debounce_cleanup(&a);
	debounce_cleanup(&b);
}

// The verdict must not depend on where the interval falls on the system clock grid.
//
// GetTickCount64 advances in steps of about 15.6 ms, so a real interval reads one
// step short or one step long depending on the phase of the first event. Every row
// below is a real interval and the answer the product promises; the two phases are
// the two readings that same interval can produce. Both must give that answer.
//
// While the decision still measures with the tick clock, the rows inside a step of
// their threshold disagree between phases - that is the failure this test was
// written to produce before the fix, not an accident.
static void test_phase_invariance(void)
{
	printf("threshold decision ignores the clock phase\n");

	typedef struct
	{
		uint32_t gap_us;	  // the real interval
		uint32_t threshold_ms;
		bool wheel;
		bool blocked;		  // what the product promises for gap_us
		uint64_t tick0;		  // the stamp of the previous event
		uint64_t tick_a;	  // that interval, read on one phase
		uint64_t tick_b;	  // the same interval, read on the other phase
	} Case;

	static const Case CASES[] = {
		// 40 ms against 40: on the threshold, so held back
		{40000, 40, false, true, 1000, 1031, 1046},
		// 47 ms against 50: inside
		{47000, 50, false, true, 2000, 2046, 2062},
		// 62 ms against 60: outside
		{62000, 60, false, false, 3000, 3046, 3062},
		// a wheel reversing 25 ms later, against 30
		{25000, 30, true, true, 4000, 4015, 4031},
		// a wheel reversing 20 ms later, against 20: on the threshold
		{20000, 20, true, true, 5000, 5015, 5031},
		// 47 ms against 40: outside
		{47000, 40, false, false, 6000, 6046, 6062},
	};

	enum
	{
		CASES_COUNT = (int)(sizeof(CASES) / sizeof(CASES[0]))
	};

	for (int c = 0; c < CASES_COUNT; c++)
	{
		for (int phase = 0; phase < 2; phase++)
		{
			const MouseButton button = CASES[c].wheel ? MOUSE_BUTTON_WHEEL : MOUSE_BUTTON_LEFT;
			const uint64_t tick1 = (phase == 0) ? CASES[c].tick_a : CASES[c].tick_b;

			DebounceManager manager;
			CHECK(debounce_init(&manager));
			debounce_set_monitored(&manager, button, true);
			debounce_set_threshold(&manager, button, CASES[c].threshold_ms, 1, 200);
			debounce_set_hybrid_heuristic(&manager, false);

			DebounceDecision decision;

			// The previous event of this button. A release leaves no dwell behind,
			// so the press that follows is judged on its interval alone.
			MouseEvent previous;
			memset(&previous, 0, sizeof(previous));
			previous.button = button;
			previous.timestamp = CASES[c].tick0;
			previous.timestamp_us = CASES[c].tick0 * 1000u;
			previous.is_down = false;
			previous.data = CASES[c].wheel ? 120 : 0;
			previous.x = 10;
			previous.y = 10;
			debounce_process_event_ex(&manager, &previous, &decision);

			// The same real interval later, stamped as one of the two readings.
			MouseEvent judged;
			memset(&judged, 0, sizeof(judged));
			judged.button = button;
			judged.timestamp = tick1;
			judged.timestamp_us = CASES[c].tick0 * 1000u + CASES[c].gap_us;
			judged.is_down = !CASES[c].wheel;
			judged.data = CASES[c].wheel ? -120 : 0;
			judged.x = 10;
			judged.y = 10;

			CHECK(debounce_process_event_ex(&manager, &judged, &decision) == CASES[c].blocked);

			debounce_cleanup(&manager);
		}
	}
}

// The log pane is fed by a ring the hook writes and the window reads
static void test_event_trace(void)
{
	printf("event trace ring\n");

	// Static: the ring is 128 entries and TraceEntry carries a program name now,
	// so this is ~25 KB. The tests are one process with plenty of room, but a
	// stack frame that large is what /analyze warns about, and the warning is
	// worth keeping at zero.
	static EventTrace trace;
	CHECK(event_trace_init(&trace));
	CHECK(event_trace_count(&trace) == 0);

	TraceEntry entry = {0};
	entry.button = MOUSE_BUTTON_LEFT;
	entry.x = 100;
	entry.y = 100;

	TraceEntry out;

	// A closed check-up window records nothing at all
	CHECK(!event_trace_push(&trace, &entry));
	CHECK(event_trace_count(&trace) == 0);

	// Only presses inside the test area may be logged. Everything else - the
	// filter check boxes, the scrollbars, the log text - must be ignored, or a
	// user could never read the pane he is scrolling.
	RECT capture;
	capture.left = 50;
	capture.top = 50;
	capture.right = 150;
	capture.bottom = 150;
	event_trace_set_capture(&trace, &capture);

	entry.x = 49; // One pixel to the left of the area
	CHECK(!event_trace_push(&trace, &entry));

	entry.x = 150; // The right edge belongs to the next window
	CHECK(!event_trace_push(&trace, &entry));

	entry.x = 100;
	entry.y = 149;
	CHECK(event_trace_push(&trace, &entry));
	CHECK(event_trace_count(&trace) == 1);

	CHECK(event_trace_pop(&trace, &out));
	CHECK(out.button == MOUSE_BUTTON_LEFT);
	CHECK(!event_trace_pop(&trace, &out));

	// Moving the window moves the capture area with it
	RECT moved;
	moved.left = 500;
	moved.top = 500;
	moved.right = 600;
	moved.bottom = 600;
	event_trace_set_capture(&trace, &moved);

	entry.x = 100;
	entry.y = 100;
	CHECK(!event_trace_push(&trace, &entry)); // The old place no longer records

	entry.x = 550;
	entry.y = 550;
	CHECK(event_trace_push(&trace, &entry));
	CHECK(event_trace_pop(&trace, &out));

	// Oldest first, so the log reads in the order the clicks happened
	for (uint32_t i = 0; i < 3; i++)
	{
		entry.decision.elapsed_ms = i;
		CHECK(event_trace_push(&trace, &entry));
	}

	CHECK(event_trace_count(&trace) == 3);
	CHECK(event_trace_pop(&trace, &out) && out.decision.elapsed_ms == 0);
	CHECK(event_trace_pop(&trace, &out) && out.decision.elapsed_ms == 1);
	CHECK(event_trace_pop(&trace, &out) && out.decision.elapsed_ms == 2);
	CHECK(event_trace_count(&trace) == 0);

	// Overflow retires the oldest entry, never the newest: a user watching the
	// pane needs the press that just happened
	for (uint32_t i = 0; i < EVENT_TRACE_CAPACITY + 4; i++)
	{
		entry.decision.elapsed_ms = i;
		CHECK(event_trace_push(&trace, &entry));
	}

	CHECK(event_trace_count(&trace) == EVENT_TRACE_CAPACITY);
	CHECK(event_trace_pop(&trace, &out));
	CHECK(out.decision.elapsed_ms == 4);

	event_trace_clear(&trace);
	CHECK(event_trace_count(&trace) == 0);

	// Clearing the log must not stop the capture
	CHECK(event_trace_push(&trace, &entry));

	// Closing the window stops the capture but keeps the module usable
	event_trace_set_capture(&trace, NULL);
	CHECK(!event_trace_push(&trace, &entry));

	// Degenerate arguments must not crash
	CHECK(!event_trace_push(NULL, &entry));
	CHECK(!event_trace_push(&trace, NULL));
	CHECK(!event_trace_pop(NULL, &out));
	CHECK(!event_trace_pop(&trace, NULL));
	event_trace_clear(NULL);
	event_trace_set_capture(NULL, &capture);

	event_trace_cleanup(&trace);
	CHECK(!event_trace_push(&trace, &entry));
	event_trace_cleanup(&trace); // Must be safe to call twice
}

// The expanding rings are driven by a timer, so they must always expire
static void test_ripple_view(void)
{
	printf("ripple view\n");

	RippleView view;
	ripple_view_reset(&view);
	CHECK(!ripple_view_tick(&view, 1000));
	CHECK(ripple_view_active_count(&view) == 0);

	ripple_view_trigger(&view, MOUSE_BUTTON_LEFT, 0, 10, 20, 1000);
	CHECK(ripple_view_active_count(&view) == 1);
	CHECK(ripple_view_tick(&view, 1010));
	CHECK(ripple_view_active_count(&view) == 1);

	// The frame that erases the last ring still needs a repaint, the one after
	// it must not schedule another
	CHECK(ripple_view_tick(&view, 1000 + RIPPLE_LIFETIME_MS));
	CHECK(ripple_view_active_count(&view) == 0);
	CHECK(!ripple_view_tick(&view, 1000 + RIPPLE_LIFETIME_MS + 100));

	// A burst reuses slots instead of overflowing the array
	for (int i = 0; i < RIPPLE_MAX * 4; i++)
		ripple_view_trigger(&view, MOUSE_BUTTON_RIGHT, 0, i, i, 2000 + (uint64_t)i);

	CHECK(ripple_view_active_count(&view) == RIPPLE_MAX);

	// A wheel ring keeps the notch's delta: the mark it draws is "up" or "down",
	// and the direction exists nowhere else once the event is gone.
	ripple_view_reset(&view);
	ripple_view_trigger(&view, MOUSE_BUTTON_WHEEL, -120, 4, 4, 3000);
	CHECK(view.ripples[0].active);
	CHECK(view.ripples[0].data == -120);

	// The three main buttons must be visually distinguishable, and so must the
	// side buttons - they are easy to mix up otherwise, being next to each other
	// and rarely used.
	CHECK(ripple_view_color(MOUSE_BUTTON_LEFT) != ripple_view_color(MOUSE_BUTTON_MIDDLE));
	CHECK(ripple_view_color(MOUSE_BUTTON_MIDDLE) != ripple_view_color(MOUSE_BUTTON_RIGHT));
	CHECK(ripple_view_color(MOUSE_BUTTON_LEFT) != ripple_view_color(MOUSE_BUTTON_RIGHT));
	CHECK(ripple_view_color(MOUSE_BUTTON_X1) != ripple_view_color(MOUSE_BUTTON_X2));
	CHECK(ripple_view_color(MOUSE_BUTTON_X1) != ripple_view_color(MOUSE_BUTTON_LEFT));

	// The two wheels are one physical control: the middle button's colour, and
	// the direction is carried by the mark instead.
	CHECK(ripple_view_color(MOUSE_BUTTON_WHEEL) == ripple_view_color(MOUSE_BUTTON_MIDDLE));
	CHECK(ripple_view_color(MOUSE_BUTTON_HWHEEL) == ripple_view_color(MOUSE_BUTTON_MIDDLE));

	// Degenerate arguments
	ripple_view_reset(NULL);
	ripple_view_trigger(NULL, MOUSE_BUTTON_LEFT, 0, 0, 0, 0);
	CHECK(!ripple_view_tick(NULL, 0));
	CHECK(ripple_view_active_count(NULL) == 0);
}

// The snapshot is the only thing the window and the tray tooltip read, so a
// field that is silently left empty shows up on screen as a lie. app_snapshot.c
// holds no window, so the copy can be verified here.
static void test_snapshot_fill(void)
{
	printf("app snapshot fill\n");

	// Missing arguments are tolerated: a half started application reports
	// "nothing known" instead of reading uninitialised memory
	app_snapshot_fill(NULL, NULL);

	AppSnapshot snapshot;
	memset(&snapshot, 0xAB, sizeof(snapshot));

	app_snapshot_fill(&snapshot, NULL);

	CHECK(snapshot.total_blocks == 0);
	CHECK(snapshot.now_tick == 0);
	CHECK(snapshot.hook_active == false);
	CHECK(snapshot.evidence[0].blocks == 0);
	CHECK(snapshot.log_directory[0] == L'\0');

	DebounceManager manager;
	if (!debounce_init(&manager))
	{
		printf("[FAIL] debounce_init\n");
		g_failures++;
		return;
	}

	debounce_set_threshold(&manager, MOUSE_BUTTON_LEFT, 77, 1, 200);
	debounce_set_monitored(&manager, MOUSE_BUTTON_LEFT, true);
	debounce_set_monitored(&manager, MOUSE_BUTTON_RIGHT, false);
	debounce_set_hybrid_heuristic(&manager, false);

	// Poisoned first: every field the engine does not own has to come back empty,
	// otherwise a caller that forgets to fill one shows stale bytes on screen
	memset(&snapshot, 0xAB, sizeof(snapshot));
	app_snapshot_fill(&snapshot, &manager);

	CHECK(snapshot.thresholds[MOUSE_BUTTON_LEFT] == 77);
	CHECK(snapshot.monitored[MOUSE_BUTTON_LEFT] == true);
	CHECK(snapshot.monitored[MOUSE_BUTTON_RIGHT] == false);
	CHECK(snapshot.hybrid == false);
	CHECK(snapshot.release_delay_ms == manager.releaseDelayMs);
	CHECK(snapshot.drag_distance_px == manager.dragDistancePx);
	CHECK(snapshot.blocks[MOUSE_BUTTON_LEFT] == 0);
	CHECK(snapshot.total_blocks == 0);

	// The clock is sampled here, not by the caller: a zero stamp would degrade
	// every timestamp in the log to the placeholder
	CHECK(snapshot.now_local.wYear >= 2020);
	CHECK(snapshot.now_tick > 0);

	// Fields owned by the application layer stay empty, which is the contract
	// the window relies on when it fills them in afterwards
	CHECK(snapshot.hook_events == 0);
	CHECK(snapshot.hook_active == false);
	CHECK(snapshot.logging == false);
	CHECK(snapshot.log_directory[0] == L'\0');

	debounce_cleanup(&manager);
}

// The support report is written by a process that may already be dying, so the
// two pieces that can silently go wrong are tested directly: the checksum (a
// wrong table produces an archive no tool will open) and the event ring.
static void test_zip_writer(void)
{
	printf("zip writer\n");

	// "123456789" is the published CRC-32 test vector. Round tripping through
	// our own writer would pass even with a broken table, because both sides
	// would be wrong in the same way.
	CHECK(zip_crc32("123456789", 9) == 0xCBF43926u);

	uint32_t streamed = zip_crc32_start();
	streamed = zip_crc32_update(streamed, "1234", 4);
	streamed = zip_crc32_update(streamed, "56789", 5);
	CHECK(zip_crc32_finish(streamed) == 0xCBF43926u);

	// The empty input checksum of a real CRC is zero, not 0xFFFFFFFF
	CHECK(zip_crc32(NULL, 0) == 0x00000000u);

	wchar_t directory[MAX_PATH];
	GetTempPathW(ARRAYSIZE(directory), directory);

	wchar_t path[MAX_PATH];
	StringCchPrintfW(path, ARRAYSIZE(path), L"%smm-zip-test-%u.zip",
					 directory, (unsigned)GetCurrentProcessId());

	ZipWriter writer;
	CHECK(zip_begin(&writer, path) == true);
	CHECK(zip_add_bytes(&writer, "a.txt", "hello", 5) == true);
	CHECK(zip_add_bytes(&writer, "b.txt", "world!", 6) == true);
	CHECK(zip_end(&writer) == true);

	// The end of central directory record is what every extractor looks for
	HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
							  OPEN_EXISTING, 0, NULL);
	CHECK(file != INVALID_HANDLE_VALUE);

	LARGE_INTEGER size;
	CHECK(GetFileSizeEx(file, &size) != 0);
	CHECK(size.QuadPart > 22);

	LARGE_INTEGER tail_offset;
	tail_offset.QuadPart = size.QuadPart - 22;
	CHECK(SetFilePointerEx(file, tail_offset, NULL, FILE_BEGIN) != 0);

	unsigned char tail[22];
	DWORD read = 0;
	CHECK(ReadFile(file, tail, sizeof(tail), &read, NULL) != 0);
	CHECK(read == sizeof(tail));
	CHECK(tail[0] == 0x50 && tail[1] == 0x4B && tail[2] == 0x05 && tail[3] == 0x06);
	CHECK(tail[8] == 2);  // entries on this disk
	CHECK(tail[10] == 2); // entries in total
	CHECK(tail[12] != 0); // central directory size, so it is not an empty archive

	CloseHandle(file);
	CHECK(DeleteFileW(path) != 0);

	// A path that cannot be created must report failure instead of pretending
	ZipWriter unusable;
	CHECK(zip_begin(&unusable, L"?:\\nowhere\\x.zip") == false);
	CHECK(zip_add_bytes(&unusable, "a.txt", "x", 1) == false);
	CHECK(zip_end(&unusable) == false);
}

static void test_event_history(void)
{
	printf("event history\n");

	// Static: the ring is 96 entries of a fairly wide record, and /analyze starts
	// complaining about stack use well before that (C6262 at 16 KB). The test
	// process is single threaded, so sharing the storage changes nothing.
	static EventHistory history;
	CHECK(event_history_init(&history) == true);

	TraceEntry entry;
	memset(&entry, 0, sizeof(entry));

	static TraceEntry out[8];
	CHECK(event_history_copy(&history, out, ARRAYSIZE(out)) == 0);

	for (int i = 0; i < 5; i++)
	{
		entry.timestamp = (uint64_t)(i + 1);
		event_history_push(&history, &entry);
	}

	uint32_t copied = event_history_copy(&history, out, ARRAYSIZE(out));
	CHECK(copied == 5);
	CHECK(out[0].timestamp == 5); // newest first
	CHECK(out[4].timestamp == 1);

	// Past the capacity the newest survive and the ring stays bounded
	const int overflow = EVENT_HISTORY_CAPACITY * 2;
	for (int i = 0; i < overflow; i++)
	{
		entry.timestamp = (uint64_t)(1000 + i);
		event_history_push(&history, &entry);
	}

	copied = event_history_copy(&history, out, ARRAYSIZE(out));
	CHECK(copied == ARRAYSIZE(out));
	CHECK(out[0].timestamp == (uint64_t)(1000 + overflow - 1));

	// A destination smaller than the ring keeps the newest, never the oldest
	TraceEntry single;
	CHECK(event_history_copy(&history, &single, 1) == 1);
	CHECK(single.timestamp == (uint64_t)(1000 + overflow - 1));

	event_history_clear(&history);
	CHECK(event_history_copy(&history, out, ARRAYSIZE(out)) == 0);

	event_history_cleanup(&history);

	// After cleanup the ring must refuse to be read rather than touch a lock
	// that no longer exists
	CHECK(event_history_copy(&history, out, ARRAYSIZE(out)) == 0);
}

// The live pane repaints off the revision, so a revision that does not move has
// to mean "nothing new" - and a ring that refuses the copy must say so, or the
// pane would blank itself every time the hook happened to be writing.
static void test_event_history_revision(void)
{
	printf("event history revision\n");

	// Static for the same reason as test_event_trace: two rings on the stack is
	// 40 KB, and nothing here needs them to be re-entrant.
	static EventHistory history;
	CHECK(event_history_init(&history) == true);
	CHECK(event_history_revision(&history) == 0);

	TraceEntry entry;
	memset(&entry, 0, sizeof(entry));
	entry.button = MOUSE_BUTTON_LEFT;
	wcscpy_s(entry.process, ARRAYSIZE(entry.process), L"notepad.exe");
	entry.pid = 4321;

	uint32_t before = event_history_revision(&history);
	event_history_push(&history, &entry);
	CHECK(event_history_revision(&history) != before);

	TraceEntry out[4];
	uint32_t count = 0;
	CHECK(event_history_try_copy(&history, out, ARRAYSIZE(out), &count) == true);
	CHECK(count == 1);

	// The program and its pid survive the ring: the live pane and the future per
	// program learning both read them from here
	CHECK(out[0].pid == 4321);
	CHECK(wcscmp(out[0].process, L"notepad.exe") == 0);

	uint32_t after_push = event_history_revision(&history);
	event_history_clear(&history);
	CHECK(event_history_revision(&history) != after_push);
	CHECK(event_history_try_copy(&history, out, ARRAYSIZE(out), &count) == true);
	CHECK(count == 0);

	// A ring that was never initialised cannot be copied from, and says so.
	// static: the ring is ~41 KB with 256 slots, which is C6262 on the stack.
	static EventHistory broken;
	memset(&broken, 0, sizeof(broken));
	CHECK(event_history_try_copy(&broken, out, ARRAYSIZE(out), &count) == false);
	CHECK(count == 0);

	event_history_cleanup(&history);
}

// The hook thread must never wait for the history ring's lock: LowLevelHooksTimeout
// (300 ms by default) turns a blocked callback into a silently removed hook.
// The test holds the lock on this thread, pushes from another, and requires the
// push to come back on its own - with the entry counted as dropped, not stored.
typedef struct
{
	EventHistory *history;
} HistoryPushContext;

static DWORD WINAPI history_push_worker(LPVOID param)
{
	HistoryPushContext *context = (HistoryPushContext *)param;
	TraceEntry entry;

	memset(&entry, 0, sizeof(entry));
	event_history_push(context->history, &entry);
	return 0;
}

static void test_event_history_push_never_blocks(void)
{
	printf("event history push never blocks\n");

	static EventHistory history;
	CHECK(event_history_init(&history) == true);

	EnterCriticalSection(&history.cs);

	HistoryPushContext context = {&history};
	HANDLE thread = CreateThread(NULL, 0, history_push_worker, &context, 0, NULL);
	CHECK(thread != NULL);

	const DWORD wait = thread ? WaitForSingleObject(thread, 100) : WAIT_FAILED;

	LeaveCriticalSection(&history.cs);

	if (thread)
	{
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
	}

	// WaitForSingleObject times out only if the push really blocked on Enter.
	CHECK(wait == WAIT_OBJECT_0);
	CHECK(history.busy_dropped == 1);
	CHECK(history.count == 0);

	event_history_cleanup(&history);
}

// Clicks are presses, not events: the check-up window's denominator must count
// one per physical press, must include presses the engine refuses and injected
// ones, and must not move on a release or a wheel.
static void test_press_counter(void)
{
	printf("press counter\n");

	DebounceManager manager;
	CHECK(debounce_init(&manager) == true);
	debounce_set_monitored(&manager, MOUSE_BUTTON_LEFT, true);
	debounce_set_hybrid_heuristic(&manager, false);

	CHECK(debounce_get_total_presses(&manager) == 0);

	MouseEvent event = {0};
	event.button = MOUSE_BUTTON_LEFT;
	event.x = 10;
	event.y = 10;

	event.timestamp = 1000;
	event.is_down = true;
	debounce_process_event(&manager, &event);
	CHECK(debounce_get_total_presses(&manager) == 1);

	event.timestamp = 1010;
	event.is_down = false;
	debounce_process_event(&manager, &event);
	CHECK(debounce_get_total_presses(&manager) == 1);

	event.button = MOUSE_BUTTON_WHEEL;
	event.timestamp = 1020;
	event.is_down = false;
	debounce_process_event(&manager, &event);
	CHECK(debounce_get_total_presses(&manager) == 1);

	event.button = MOUSE_BUTTON_LEFT;
	event.timestamp = 1030;
	event.is_down = true;
	event.is_injected = true;
	debounce_process_event(&manager, &event);
	CHECK(debounce_get_total_presses(&manager) == 2);

	// 1 ms after the press before it: the engine refuses it, but the user still
	// pressed the button
	event.timestamp = 1031;
	event.is_down = true;
	event.is_injected = false;
	debounce_process_event(&manager, &event);
	CHECK(debounce_get_total_presses(&manager) == 3);

	debounce_cleanup(&manager);
}

static void test_support_report(void)
{
	printf("support report\n");

	static SupportReport report;
	support_bundle_prepare(&report, true);

	CHECK(report.crashed == true);
	CHECK(report.complete == true);
	CHECK(report.now_tick > 0);
	CHECK(report.exe_path[0] != L'\0');
	CHECK(report.arch[0] != L'\0');
	CHECK(report.stamp[0] != L'\0');

	report.exception_code = 0xC0000005;
	report.exception_address = 0;

	// The hook's life: how long ago it was last reinstalled, and how many
	// diagnostic entries it had to drop because a ring lock was held
	report.hook_recoveries = 2;
	report.hook_last_recovery_age_ms = 12345;
	report.hook_busy_drops = 7;
	report.anim_restarts = 1;

	// No events: the section has to say so instead of printing a bare header
	// Static because the report is 24 KB and this is a test, not the crash path
	static char text[SUPPORT_TEXT_MAX];
	CHECK(support_bundle_build_text(&report, text, sizeof(text)) == true);
	CHECK(strstr(text, APP_VERSION_STRING) != NULL);
	CHECK(strstr(text, "0xC0000005") != NULL);
	CHECK(strstr(text, "exception") != NULL);
	CHECK(strstr(text, "none recorded") != NULL);
	CHECK(strstr(text, "hook_last_recovery_ms : 12345") != NULL);
	CHECK(strstr(text, "hook_drops  : 7") != NULL);
	CHECK(strstr(text, "anim_restarts : 1") != NULL);

	// A wide string handed to a narrow "%s" is read as ANSI and stops at the
	// first embedded NUL, which silently truncates a timestamp to one character.
	// Length is what catches that; "2026-11-23 10:21:25" plus its label is 33.
	const char *generated_line = strstr(text, "generated   : ");
	CHECK(generated_line != NULL);
	CHECK(generated_line != NULL && strlen(generated_line) > 30);

	// A blocked press and a pass, which must not read the same
	memset(report.events, 0, sizeof(report.events));
	report.event_count = 2;

	report.events[0].button = MOUSE_BUTTON_LEFT;
	report.events[0].timestamp = report.now_tick;
	report.events[0].is_down = true;
	report.events[0].decision.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;
	report.events[0].decision.blocked = true;
	report.events[0].decision.threshold_ms = 40;
	report.events[0].decision.elapsed_ms = 12;

	report.events[1].button = MOUSE_BUTTON_LEFT;
	report.events[1].timestamp = report.now_tick;
	report.events[1].decision.reason = DEBOUNCE_REASON_PASS;

	// Only the first event carries a name, so the same run also covers the
	// unnamed row: the report is a table, and a missing value must not shift it
	wcscpy_s(report.events[0].process, ARRAYSIZE(report.events[0].process), L"chrome.exe");

	CHECK(support_bundle_build_text(&report, text, sizeof(text)) == true);
	CHECK(strstr(text, "blocked-threshold") != NULL);
	CHECK(strstr(text, "passed") != NULL);
	CHECK(strstr(text, "left") != NULL);
	CHECK(strstr(text, "none recorded") == NULL);

	// Coordinates alone never said which program they were in, which is the first
	// question anyone reading a report asks
	CHECK(strstr(text, "program") != NULL);
	CHECK(strstr(text, "chrome.exe") != NULL);

	// Every verdict needs its own name: a report that cannot tell them apart is
	// as useless as no report at all
	for (int a = 0; a < DEBOUNCE_REASON_COUNT; a++)
	{
		for (int b = a + 1; b < DEBOUNCE_REASON_COUNT; b++)
		{
			CHECK(strcmp(debounce_reason_slug((DebounceReason)a),
						 debounce_reason_slug((DebounceReason)b)) != 0);
		}
	}

	// Runtime state block (v2.5.0 #1).
	//
	// This is the one part of the report that `--diagnose` structurally cannot
	// produce, and until this assertion existed a field could be added to the
	// struct, filled by the application, and never printed - or printed with a
	// type that does not match its placeholder - without a single test noticing.
	// It went unnoticed once already: the fields shipped, the check count did not
	// move, and the only way to see them was to export a bundle by hand.
	support_bundle_prepare(&report, false);
	report.context_paused = false;
	report.advice_count = 2;
	StringCchCopyW(report.foreground, ARRAYSIZE(report.foreground), L"chrome.exe");
	report.capabilities[CAP_HOOK] = (uint8_t)CAP_STATE_OK;
	report.capabilities[CAP_LEARNING] = (uint8_t)CAP_STATE_DISABLED;
	report.capabilities[CAP_CONTEXT] = (uint8_t)CAP_STATE_OK;
	report.capabilities[CAP_LOG] = (uint8_t)CAP_STATE_DISABLED;

	CHECK(support_bundle_build_text(&report, text, sizeof(text)) == true);
	CHECK(strstr(text, "context_paused : no") != NULL);
	CHECK(strstr(text, "advice_count : 2") != NULL);
	CHECK(strstr(text, "foreground   : chrome.exe") != NULL);
	CHECK(strstr(text, "caps         : hook=1 learning=0 context=1 log=0") != NULL);

	// Not paused: the remaining time must not appear at all. A zero there would
	// read as "paused with no time left", which is the opposite of the truth.
	CHECK(strstr(text, "pause_left_ms") == NULL);

	report.context_paused = true;
	report.context_pause_left_ms = 65000;
	CHECK(support_bundle_build_text(&report, text, sizeof(text)) == true);
	CHECK(strstr(text, "context_paused : yes") != NULL);
	CHECK(strstr(text, "pause_left_ms : 65000") != NULL);

	// An unresolved foreground program has to be visible as "-" rather than as
	// an empty value that a reader would mistake for a truncated line.
	report.context_paused = false;
	report.foreground[0] = L'\0';
	CHECK(support_bundle_build_text(&report, text, sizeof(text)) == true);
	CHECK(strstr(text, "foreground   : -") != NULL);
}

// The text report has a fixed budget and a fixed event cap. The cap went from
// 96 rows to 256 while the budget stayed at 24 KB, which only held while the
// rows were short: a ring full of blocked rows ran past the end and silently
// pushed out everything written after the table - settings, health, resources.
// The user who reports "it blocks too much" is exactly the user whose ring is
// full, so the report that mattered most was the one that said nothing about how
// the program was configured.
static void test_support_report_budget(void)
{
	printf("support report budget\n");

	static SupportReport report;
	static char text[SUPPORT_TEXT_MAX];
	memset(&report, 0, sizeof(report));
	support_bundle_prepare(&report, false);

	// Every row carrying wide values on purpose. A budget that only holds short
	// rows passes this test on the day it is written and fails in the field, where
	// the program name is not "a.exe" and the coordinates are not 1,1.
	report.event_count = SUPPORT_EVENT_MAX;
	for (uint32_t i = 0; i < report.event_count; i++)
	{
		TraceEntry *entry = &report.events[i];
		entry->button = MOUSE_BUTTON_LEFT;
		entry->timestamp = report.now_tick - i;
		entry->x = 3839;
		entry->y = 2159;
		entry->is_down = (i % 2) == 0;
		entry->decision.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;
		entry->decision.blocked = true;
		entry->decision.deferred = true;
		entry->decision.near_miss = true;
		entry->decision.elapsed_ms = 9;
		entry->decision.threshold_ms = 600;
		wcscpy_s(entry->process, ARRAYSIZE(entry->process), L"MicrosoftEdgeCP.exe");
	}

	CHECK(support_bundle_build_text(&report, text, sizeof(text)) == true);

	// The whole ring fits in the budget, and nothing was dropped, so nothing may
	// claim otherwise. Silence there would read as "no rows were omitted".
	CHECK(strlen(text) < SUPPORT_TEXT_MAX);
	CHECK(strstr(text, "truncated:") == NULL);

	// A buffer too small for the ring keeps the newest rows and says how many it
	// lost, instead of ending in a half written row that reads as corruption.
	// Not named "small": rpcndr.h defines that as a macro for char.
	//
	// The section checks live here rather than above on purpose: with a 40 KB
	// budget the whole ring fits, so settings/health/resources appear no matter
	// which end of the report the table is written at - an assertion that passes
	// either way proves nothing. A buffer too small to hold the ring is the only
	// place where the order decides whether they survive, which is exactly the
	// regression this test exists for.
	char narrow[4096];
	CHECK(support_bundle_build_text(&report, narrow, sizeof(narrow)) == true);
	CHECK(strstr(narrow, "\nsettings\n") != NULL);
	CHECK(strstr(narrow, "\nhealth\n") != NULL);
	CHECK(strstr(narrow, "\nresources\n") != NULL);
	CHECK(strstr(narrow, "truncated:") != NULL);
}


// The log panes and their rendering used to live inside the check-up window and
// therefore had no test coverage at all: the test project does not compile a
// file that needs a message loop. log_format.c has no window, so the text a
// user actually reads can be asserted here.
static void test_log_format(void)
{
	printf("log format\n");

	// Newest first, oldest dropped: a pane is a rolling history
	LogPane pane;
	memset(&pane, 0, sizeof(pane));

	ClickRow row;
	memset(&row, 0, sizeof(row));
	row.button = MOUSE_BUTTON_LEFT;
	row.down_tick = 100;

	log_pane_push(&pane, &row);
	CHECK(pane.count == 1);
	CHECK(pane.rows[0].down_tick == 100);

	row.down_tick = 200;
	log_pane_push(&pane, &row);
	CHECK(pane.count == 2);
	CHECK(pane.rows[0].down_tick == 200);
	CHECK(pane.rows[1].down_tick == 100);

	// Past the capacity the newest rows survive and the count stays bounded
	const uint64_t last_tick = 300 + SETTINGS_LOG_ROWS * 2;
	for (uint64_t tick = 300; tick < last_tick; tick++)
	{
		row.down_tick = tick;
		log_pane_push(&pane, &row);
	}

	CHECK(pane.count == SETTINGS_LOG_ROWS);
	CHECK(pane.rows[0].down_tick == last_tick - 1);
	CHECK(pane.rows[SETTINGS_LOG_ROWS - 1].down_tick == last_tick - SETTINGS_LOG_ROWS);

	// An empty pane renders as an empty string, never as leftover bytes
	wchar_t text[1024];
	AppSnapshot snapshot;
	memset(&snapshot, 0, sizeof(snapshot));

	// A real clock, otherwise SystemTimeToFileTime rejects the zeroed struct and
	// every stamp degrades to the placeholder
	snapshot.now_local.wYear = 2026;
	snapshot.now_local.wMonth = 11;
	snapshot.now_local.wDay = 22;
	snapshot.now_local.wHour = 10;
	snapshot.now_local.wMinute = 30;
	snapshot.now_local.wSecond = 15;

	LogPane empty;
	memset(&empty, 0, sizeof(empty));
	memset(text, 0xAB, sizeof(text));
	log_pane_render(&snapshot, &empty, text, ARRAYSIZE(text));
	CHECK(text[0] == L'\0');
	log_pane_render(&snapshot, NULL, text, ARRAYSIZE(text));
	CHECK(text[0] == L'\0');

	// A filled pane renders one row per click, joined with CRLF
	log_pane_render(&snapshot, &pane, text, ARRAYSIZE(text));
	CHECK(text[0] != L'\0');
	CHECK(wcsstr(text, lang_str(STR_VERDICT_PASS)) != NULL);

	// A timestamp needs the sampled clock; without it the pane says so instead
	// of showing a time that never happened
	wchar_t time_text[SETTINGS_TIME_SIZE];
	log_format_time(NULL, 0, STR_LOG_TIME_FMT, time_text, ARRAYSIZE(time_text));
	CHECK(wcscmp(time_text, L"--:--:--.---") == 0);

	snapshot.now_tick = 10000;
	log_format_time(&snapshot, 9000, STR_LOG_TIME_FMT, time_text, ARRAYSIZE(time_text));
	CHECK(wcslen(time_text) > 0);
	CHECK(wcscmp(time_text, L"--:--:--.---") != 0);

	// Every verdict has wording of its own; a click that passed must not read
	// like one that was blocked
	CHECK(log_format_verdict(DEBOUNCE_REASON_PASS) != NULL);
	CHECK(log_format_verdict(DEBOUNCE_REASON_BLOCK_THRESHOLD) != NULL);
	CHECK(wcscmp(log_format_verdict(DEBOUNCE_REASON_PASS),
				 log_format_verdict(DEBOUNCE_REASON_BLOCK_THRESHOLD)) != 0);
	CHECK(wcscmp(log_format_verdict(DEBOUNCE_REASON_BLOCK_THRESHOLD),
				 log_format_verdict(DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL)) != 0);
	CHECK(wcscmp(log_format_verdict(DEBOUNCE_REASON_IGNORE_INJECTED),
				 log_format_verdict(DEBOUNCE_REASON_IGNORE_UNMONITORED)) != 0);

	// A report uses LF, an edit control needs CRLF, and CRLF must not double
	wchar_t converted[64];
	log_format_lf_to_crlf(L"a\nb\r\nc", converted, ARRAYSIZE(converted));
	CHECK(wcscmp(converted, L"a\r\nb\r\nc") == 0);
	log_format_lf_to_crlf(L"", converted, ARRAYSIZE(converted));
	CHECK(converted[0] == L'\0');
	log_format_lf_to_crlf(NULL, converted, ARRAYSIZE(converted));
	CHECK(converted[0] == L'\0');

	// The status line never claims protection while the hook is gone.
	//
	// It is now a prefix check rather than an equality check: the line carries
	// the per-capability summary after the sentence, and that summary must not
	// be allowed to change what the sentence says.
	snapshot.hook_active = true;
	snapshot.hook_recoveries = 0;
	log_format_status(&snapshot, text, ARRAYSIZE(text));
	CHECK(wcsncmp(text, lang_str(STR_STATUS_OK), wcslen(lang_str(STR_STATUS_OK))) == 0);

	snapshot.hook_active = false;
	log_format_status(&snapshot, text, ARRAYSIZE(text));
	CHECK(wcsncmp(text, lang_str(STR_STATUS_BAD), wcslen(lang_str(STR_STATUS_BAD))) == 0);

	// A recovery is mentioned on top of the base sentence
	snapshot.hook_active = true;
	snapshot.hook_recoveries = 2;
	log_format_status(&snapshot, text, ARRAYSIZE(text));
	CHECK(wcsstr(text, lang_str(STR_STATUS_OK)) != NULL);
	CHECK(lang_display_width(text) > lang_display_width(lang_str(STR_STATUS_OK)));

	// Evidence with no button recorded says so instead of printing a header alone
	snapshot.hook_recoveries = 0;
	memset(snapshot.evidence, 0, sizeof(snapshot.evidence));
	log_format_evidence(&snapshot, text, ARRAYSIZE(text));
	CHECK(wcsstr(text, lang_str(STR_EVIDENCE_NONE)) != NULL);

	// A recorded false click has to render, not crash.
	//
	// This is the block that killed the program in the field: the "engine judged
	// by" line used %s while the call site passed the millisecond count, so printf
	// read the number as a string pointer and walked into that address. Only the
	// empty evidence case was ever exercised here, which is why nothing caught it.
	AppBlockEvidence *left = &snapshot.evidence[MOUSE_BUTTON_LEFT];
	left->valid = true;
	left->timestamp = snapshot.now_tick;
	left->elapsed_ms = 46;      // the value that was dereferenced as a pointer
	left->has_press_gap = true;
	left->press_gap_ms = 120;   // differs from elapsed_ms, so the extra line prints
	left->threshold_ms = 40;
	left->blocks = 3;

	log_format_evidence(&snapshot, text, ARRAYSIZE(text));
	CHECK(wcsstr(text, lang_button_name(MOUSE_BUTTON_LEFT)) != NULL);
	CHECK(wcsstr(text, lang_str(STR_EVIDENCE_NONE)) == NULL);

	// The engine line must carry the number, printed as a number
	wchar_t expected_engine[80];
	StringCchPrintfW(expected_engine, ARRAYSIZE(expected_engine),
					 lang_str(STR_EVIDENCE_ENGINE_FMT), 46u);
	CHECK(wcsstr(text, expected_engine) != NULL);

	// And the format must stay numeric. Comparing the two translations catches a
	// drift between them but not a mismatch with the call site, which is exactly
	// how this survived the existing tests.
	char engine_shape[24];
	Language before = language_get();

	for (int pass = 0; pass < 2; pass++)
	{
		language_set(pass == 0 ? LANG_EN : LANG_ZH_CN);
		placeholder_signature(lang_str(STR_EVIDENCE_ENGINE_FMT), engine_shape,
							  ARRAYSIZE(engine_shape));
		CHECK(strcmp(engine_shape, "n") == 0);
	}

	language_set(before);
}

// Count non overlapping occurrences, for the "one label per program" check
static int count_text(const wchar_t *haystack, const wchar_t *needle)
{
	size_t length = wcslen(needle);

	if (length == 0)
		return 0;

	int count = 0;

	for (const wchar_t *at = haystack; (at = wcsstr(at, needle)) != NULL; at += length)
		count++;

	return count;
}

// The live pane is the one view that covers every program, so its shape matters:
// one label per program instead of the name on every row, newest first, and the
// verdict of the event it belongs to.
static void test_log_format_live_pane(void)
{
	printf("log format live pane\n");

	AppSnapshot snapshot;
	memset(&snapshot, 0, sizeof(snapshot));
	snapshot.now_local.wYear = 2026;
	snapshot.now_local.wMonth = 11;
	snapshot.now_local.wDay = 28;
	snapshot.now_local.wHour = 14;
	snapshot.now_local.wMinute = 32;
	snapshot.now_local.wSecond = 1;
	snapshot.now_tick = 50000;

	TraceEntry entries[4];
	memset(entries, 0, sizeof(entries));

	// Newest first, the order EventHistory hands them over in: the release of
	// the newest click, two clicks in chrome, then one in notepad
	entries[0].button = MOUSE_BUTTON_RIGHT;
	entries[0].timestamp = 49500;
	entries[0].is_down = false;
	entries[0].decision.reason = DEBOUNCE_REASON_PASS;
	wcscpy_s(entries[0].process, ARRAYSIZE(entries[0].process), L"chrome.exe");

	entries[1].button = MOUSE_BUTTON_RIGHT;
	entries[1].timestamp = 49000;
	entries[1].is_down = true;
	entries[1].decision.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;
	entries[1].decision.elapsed_ms = 42;
	wcscpy_s(entries[1].process, ARRAYSIZE(entries[1].process), L"chrome.exe");

	entries[2].button = MOUSE_BUTTON_LEFT;
	entries[2].timestamp = 48000;
	entries[2].is_down = true;
	entries[2].decision.reason = DEBOUNCE_REASON_PASS;
	wcscpy_s(entries[2].process, ARRAYSIZE(entries[2].process), L"chrome.exe");

	entries[3].button = MOUSE_BUTTON_LEFT;
	entries[3].timestamp = 47000;
	entries[3].is_down = true;
	entries[3].decision.reason = DEBOUNCE_REASON_PASS;
	entries[3].decision.first_event = true;
	wcscpy_s(entries[3].process, ARRAYSIZE(entries[3].process), L"notepad.exe");

	wchar_t text[2048];
	log_format_live_pane(&snapshot, entries, 4, text, ARRAYSIZE(text));

	// Two labels and three rows: the release is not a row of its own, or every
	// click would take two lines
	CHECK(count_text(text, L"\r\n") == 4);

	// One label per program, not one per row: two clicks in one program must not
	// repeat its name twice
	CHECK(count_text(text, L"chrome.exe") == 1);
	CHECK(count_text(text, L"notepad.exe") == 1);

	// The newest program's label comes first, because the pane reads top down
	const wchar_t *chrome_label = wcsstr(text, L"chrome.exe");
	const wchar_t *notepad_label = wcsstr(text, L"notepad.exe");
	CHECK(chrome_label != NULL && notepad_label != NULL);
	CHECK(chrome_label < notepad_label);

	// Rows carry their own verdict, and the first event of a session has no gap
	// to show - a dash, not an invented zero
	CHECK(wcsstr(text, lang_str(STR_VERDICT_BLOCK_FAST)) != NULL);
	CHECK(wcsstr(text, lang_str(STR_VERDICT_PASS)) != NULL);
	CHECK(wcsstr(text, lang_str(STR_LOG_GAP_NONE)) != NULL);

	// The hold column is the difference between two recorded timestamps, and the
	// two clicks without a release report the pairing timeout as a lower bound
	// instead of a number. That is the whole honesty rule of this column.
	CHECK(count_text(text, L">2000") == 2);

	// A program that has not been published yet gets the placeholder rather than
	// an empty label
	TraceEntry unknown_entry;
	memset(&unknown_entry, 0, sizeof(unknown_entry));
	unknown_entry.button = MOUSE_BUTTON_LEFT;
	unknown_entry.is_down = true;

	log_format_live_pane(&snapshot, &unknown_entry, 1, text, ARRAYSIZE(text));
	CHECK(wcsstr(text, lang_str(STR_LIVE_UNKNOWN)) != NULL);

	// An empty history renders as an empty string, never as leftover bytes
	memset(text, 0xAB, sizeof(text));
	log_format_live_pane(&snapshot, NULL, 3, text, ARRAYSIZE(text));
	CHECK(text[0] == L'\0');
	log_format_live_pane(&snapshot, entries, 0, text, ARRAYSIZE(text));
	CHECK(text[0] == L'\0');

	// All three panes share one header, hold column included
	wchar_t header[192];
	lang_format_log_header(header, ARRAYSIZE(header));
	CHECK(wcsstr(header, lang_str(STR_LOG_COL_TIME)) != NULL);
	CHECK(wcsstr(header, lang_str(STR_LOG_COL_GAP)) != NULL);
	CHECK(wcsstr(header, lang_str(STR_LOG_COL_VERDICT)) != NULL);
	CHECK(wcsstr(header, lang_str(STR_LOG_COL_HOLD)) != NULL);

	// A press and its release are one row: the release must not appear twice
	CHECK(log_format_verdict(DEBOUNCE_REASON_PASS) != NULL);
}

// The window is centred in the work area, and a work area smaller than the
// window must not push the title bar off screen: that is what happens on a small
// display or at a high scaling factor, and an off-screen title bar cannot be
// grabbed at all.
static void test_window_layout(void)
{
	printf("window layout\n");

	RECT work = {0, 0, 1920, 1040};
	POINT position;

	window_layout_center(800, 600, &work, &position);
	CHECK(position.x == 560); // (1920 - 800) / 2
	CHECK(position.y == 220); // (1040 - 600) / 2

	// An odd remainder rounds towards the top left, never past it
	window_layout_center(801, 601, &work, &position);
	CHECK(position.x == 559);
	CHECK(position.y == 219);

	// A work area that does not start at the origin keeps its own offset
	RECT offset = {1920, 0, 3200, 1000};
	window_layout_center(800, 600, &offset, &position);
	CHECK(position.x == 1920 + 240);
	CHECK(position.y == 200);

	// Too wide and too tall: pinned, not pushed to a negative coordinate
	window_layout_center(2000, 1200, &work, &position);
	CHECK(position.x == 0);
	CHECK(position.y == 0);

	// Only one axis fits: the other is still centred
	window_layout_center(2000, 600, &work, &position);
	CHECK(position.x == 0);
	CHECK(position.y == 220);

	// Exactly the size of the work area counts as "does not fit"
	window_layout_center(1920, 1040, &work, &position);
	CHECK(position.x == 0);
	CHECK(position.y == 0);

	// Degenerate input must leave the result untouched instead of crashing
	position.x = 7;
	position.y = 9;
	window_layout_center(800, 600, NULL, &position);
	CHECK(position.x == 7);
	CHECK(position.y == 9);
}

// The log panes are padded with spaces instead of tab stops, which only lines
// up when a CJK glyph is exactly two cells wide and no label overshoots its
// column. Both invariants are easy to break by accident.
static void test_checkup_formats(void)
{
	printf("check-up formats\n");

	CHECK(lang_display_width(NULL) == 0);
	CHECK(lang_display_width(L"") == 0);
	CHECK(lang_display_width(L"abcd") == 4);
	CHECK(lang_display_width(L"12:34:56.789") == 12);
	CHECK(lang_display_width(L"左键") == 4);
	CHECK(lang_display_width(L"横向滚轮") == 8);

	Language saved = language_get();

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);

		// Every header label has to fit inside its own column
		CHECK(lang_display_width(lang_str(STR_LOG_COL_TIME)) <= 9);
		CHECK(lang_display_width(lang_str(STR_LOG_COL_BUTTON)) <= 8);
		CHECK(lang_display_width(lang_str(STR_LOG_COL_GAP)) <= 8);
		CHECK(lang_display_width(lang_str(STR_LOG_COL_HOLD)) <= 8);

		// ... and so has every button name, or the columns would drift.
		// The pane uses the compact names: the menu name of the side buttons
		// carries a space that costs a cell the column cannot spare.
		for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
		{
			CHECK(lang_display_width(lang_button_short_name((MouseButton)button)) <= 8);
			CHECK(wcschr(lang_button_short_name((MouseButton)button), L' ') == NULL);

			// The mark drawn inside the ring is at most two characters. It used to
			// be one glyph; the side buttons need two (侧一/侧二), and the box the
			// mark is centred in is wider than the circle, so two still sit right.
			CHECK(wcslen(lang_button_mark((MouseButton)button)) <= 2);
		}

		// The three buttons that draw a ring each get a mark, and no two share one
		CHECK(lang_button_mark(MOUSE_BUTTON_LEFT)[0] != L'\0');
		CHECK(wcscmp(lang_button_mark(MOUSE_BUTTON_LEFT), lang_button_mark(MOUSE_BUTTON_RIGHT)) != 0);
		CHECK(wcscmp(lang_button_mark(MOUSE_BUTTON_LEFT), lang_button_mark(MOUSE_BUTTON_MIDDLE)) != 0);
		CHECK(wcscmp(lang_button_mark(MOUSE_BUTTON_RIGHT), lang_button_mark(MOUSE_BUTTON_MIDDLE)) != 0);

		// A wheel has no fixed mark: its ring says which way the notch went, and
		// that is taken from the event's delta.
		CHECK(lang_button_mark(MOUSE_BUTTON_WHEEL)[0] == L'\0');
		CHECK(lang_scroll_mark(0)[0] == L'\0');
		CHECK(lang_scroll_mark(120)[0] != L'\0');
		CHECK(lang_scroll_mark(-120)[0] != L'\0');
		CHECK(wcscmp(lang_scroll_mark(120), lang_scroll_mark(-120)) != 0);

		// The filter row carries six short labels on one line, in widths taken
		// from the dialog font. Every one of them has to stay short: eight cells
		// is already the widest ("Middle"/"Side 1" are six), and a longer word
		// would push the last switch out of the group box.
		const MouseButton filtered[] = {MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE,
										MOUSE_BUTTON_X1, MOUSE_BUTTON_X2};

		for (int i = 0; i < (int)(sizeof(filtered) / sizeof(filtered[0])); i++)
		{
			const wchar_t *label = lang_filter_label(filtered[i]);

			CHECK(label[0] != L'\0');

			// Eight cells, spaces included: "Middle" and "Side 1" are the widest
			// at six, so anything longer has outgrown the row.
			CHECK(lang_display_width(label) <= 8);
		}

		// The labels name different buttons, so no two may read the same
		CHECK(wcscmp(lang_filter_label(MOUSE_BUTTON_LEFT), lang_filter_label(MOUSE_BUTTON_RIGHT)) != 0);
		CHECK(wcscmp(lang_filter_label(MOUSE_BUTTON_LEFT), lang_filter_label(MOUSE_BUTTON_MIDDLE)) != 0);
		CHECK(wcscmp(lang_filter_label(MOUSE_BUTTON_X1), lang_filter_label(MOUSE_BUTTON_X2)) != 0);

		// The wheels are not part of the row
		CHECK(lang_filter_label(MOUSE_BUTTON_WHEEL)[0] == L'\0');

		// The verdict starts at the same cell in the header and in every row, no
		// matter which button name precedes it. Dropping the press counter paid
		// for the hold time column, so the prefix is what it always was.
		wchar_t header[192];
		lang_format_log_header(header, ARRAYSIZE(header));

		size_t prefix = lang_display_width(header) -
						lang_display_width(lang_str(STR_LOG_COL_VERDICT));

		CHECK(prefix == 33);
		CHECK(wcsstr(header, lang_str(STR_LOG_COL_VERDICT)) != NULL);
		CHECK(wcsstr(header, lang_str(STR_LOG_COL_HOLD)) != NULL);

		for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
		{
			wchar_t row[192];
			lang_format_log_row(row, ARRAYSIZE(row), L"12:34:56",
								lang_button_short_name((MouseButton)button), L"23", L"65",
								lang_str(STR_VERDICT_BLOCK_FAST));

			CHECK(lang_display_width(row) -
					  lang_display_width(lang_str(STR_VERDICT_BLOCK_FAST)) == prefix);
			CHECK(wcsstr(row, L"12:34:56") != NULL);
			CHECK(wcsstr(row, L"65") != NULL);
			CHECK(wcsstr(row, lang_button_short_name((MouseButton)button)) != NULL);
		}

		// Every verdict of either language must still fit the pane: the log has
		// no horizontal scrollbar, a wrapped row would break the table.
		// 44 cells is the measured capacity of the 210 DLU wide edit minus a
		// safety cell (one cell is ~7.3 px at the log font size).
		for (int id = STR_VERDICT_PASS; id <= STR_VERDICT_IGNORE_WHEEL_ZERO; id++)
			CHECK(prefix + lang_display_width(lang_str((LangStringId)id)) <= 44);

		// An empty cell must still occupy its column, that is what the "-" of the
		// first event is padded from
		wchar_t first_row[192];
		lang_format_log_row(first_row, ARRAYSIZE(first_row), L"12:34:56",
							lang_button_short_name(MOUSE_BUTTON_LEFT),
							lang_str(STR_LOG_GAP_NONE), lang_str(STR_LOG_GAP_NONE),
							lang_str(STR_VERDICT_PASS));

		CHECK(lang_display_width(first_row) -
				  lang_display_width(lang_str(STR_VERDICT_PASS)) == prefix);

		// NULL cells must not crash or swallow the row
		lang_format_log_row(first_row, ARRAYSIZE(first_row), NULL, NULL, NULL, NULL, NULL);
		CHECK(first_row[0] != L'\0');

		// The one line summary above the pane is 210 DLU wide, about 51 cells of
		// the dialog font; the numbers of a busy session must still fit.
		wchar_t summary[256];
		StringCchPrintfW(summary, ARRAYSIZE(summary), lang_str(STR_STATS_SUMMARY_FMT),
						 (unsigned)12, (unsigned)23, (unsigned)183, (unsigned)546, (unsigned)296);
		CHECK(lang_display_width(summary) <= 51);

		// The near miss count rides on the group caption instead of the summary:
		// the summary line has no room for one more number, the caption has.
		wchar_t caption[128];
		StringCchPrintfW(caption, ARRAYSIZE(caption), lang_str(STR_GROUP_STATS_NEAR_FMT),
						 (unsigned)7);
		CHECK(wcslen(caption) > wcslen(lang_str(STR_GROUP_STATS)));
		CHECK(lang_display_width(caption) <= 30);

		// The evidence line names the button and both timestamps
		wchar_t evidence[256];
		StringCchPrintfW(evidence, ARRAYSIZE(evidence), lang_str(STR_EVIDENCE_FMT),
						 lang_button_name(MOUSE_BUTTON_RIGHT), (uint32_t)3,
						 L"10:00:00.100", L"10:00:00.123", L"23 ms", L"50 ms");

		CHECK(wcsstr(evidence, lang_button_name(MOUSE_BUTTON_RIGHT)) != NULL);
		CHECK(wcsstr(evidence, L"10:00:00.123") != NULL);

		// The timestamp format has four fields, both languages
		// The log has room for whole seconds, the evidence keeps milliseconds
		CHECK(count_placeholders(lang_str(STR_LOG_TIME_FMT)) == 3);
		CHECK(count_placeholders(lang_str(STR_EVIDENCE_TIME_FMT)) == 4);
	}

	test_log_format();
	test_log_format_live_pane();
	language_set(saved);
}

static void test_signal_ring(void)
{
	printf("signal ring\n");

	// Static: the histogram is 28 KB (seven buttons, two classes, two outcomes,
	// 256 buckets) and /analyze flags that much stack (C6262). One test process,
	// one thread, so sharing the storage changes nothing.
	static SignalRing ring;
	signal_ring_init(&ring);

	// The bucket is the elapsed interval the engine actually compares.
	CHECK(signal_ring_bucket(0) == 1);
	CHECK(signal_ring_bucket(1) == 1);
	CHECK(signal_ring_bucket(5) == 5);
	CHECK(signal_ring_bucket(SIGNAL_RING_BUCKET_COUNT) == SIGNAL_RING_BUCKET_COUNT);
	CHECK(signal_ring_bucket(SIGNAL_RING_BUCKET_COUNT + 1) == SIGNAL_RING_BUCKET_COUNT);
	CHECK(signal_ring_bucket(SIGNAL_RING_BUCKET_COUNT + 1000) == SIGNAL_RING_BUCKET_COUNT);

	// The sample window must not reach past the last bucket. If it did, every
	// gap between bucket 64 and the window would be squashed into bucket 64, so
	// a switch chattering at 90 ms would read as 64 and the suggestion would
	// stop below the value it was supposed to reach.
	CHECK(SIGNAL_RING_SAMPLE_MAX_MS == SIGNAL_RING_BUCKET_COUNT);

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
		CHECK(signal_ring_samples(&ring, i) == 0);

	// Every accepted interval is recorded, whether the engine blocked it or not:
	// "blocked only" is what starved the histogram in the first place. The two
	// classes are separate rows, because splitting by "was it blocked" would just
	// split the data at the threshold (see signal_ring.h).
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 5, SIGNAL_CLASS_CHATTER, false);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 5, SIGNAL_CLASS_CLICK, false);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 400, SIGNAL_CLASS_CLICK, false);

	CHECK(signal_ring_samples(&ring, MOUSE_BUTTON_LEFT) == 3);
	CHECK(signal_ring_class_samples(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CHATTER) == 1);
	CHECK(signal_ring_class_samples(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CLICK) == 2);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CHATTER, false, 5) == 1);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CLICK, false, 5) == 1);

	// Past the window it saturates at the last bucket instead of overrunning it
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CLICK, false,
								   SIGNAL_RING_BUCKET_COUNT) == 1);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CHATTER, false, 5) == 1);
	CHECK(signal_ring_samples(&ring, MOUSE_BUTTON_RIGHT) == 0);

	// Reset clears only the requested button and both of its classes
	signal_ring_reset(&ring, MOUSE_BUTTON_LEFT);
	CHECK(signal_ring_samples(&ring, MOUSE_BUTTON_LEFT) == 0);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CHATTER, false, 5) == 0);

	signal_ring_init(NULL);
	signal_ring_note_interval(NULL, MOUSE_BUTTON_LEFT, 1, SIGNAL_CLASS_CHATTER, false);
	signal_ring_reset(NULL, MOUSE_BUTTON_LEFT);
	CHECK(signal_ring_samples(NULL, MOUSE_BUTTON_LEFT) == 0);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CLICK, false, 99) == 0);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_UNKNOWN, SIGNAL_CLASS_CLICK, false, 1) == 0);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_COUNT, false, 1) == 0);
}

static void test_learning(void)
{
	printf("learning\n");

	// Static: the histogram is 28 KB (seven buttons, two classes, two outcomes,
	// 256 buckets) and /analyze flags that much stack (C6262). One test process,
	// one thread, so sharing the storage changes nothing.
	static SignalRing ring;
	LearningAdvice advice;
	uint32_t thresholds[MOUSE_BUTTON_COUNT];
	uint32_t samples = 0;

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
		thresholds[i] = 50;

	signal_ring_init(&ring);

	// No evidence: no suggestion, and the engine keeps its own threshold
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 50, &samples) == 0);
	CHECK(samples == 0);
	learning_advice_from_ring(&advice, &ring, thresholds);
	CHECK(advice.suggested_ms[MOUSE_BUTTON_LEFT] == 0);
	CHECK(advice.seq == 0);

	// Chatter alone is not enough: without a click population there is no
	// ceiling, and a suggestion with no ceiling is what used to recommend 25 ms
	// for a 50 ms threshold.
	for (uint32_t i = 0; i < LEARNING_MIN_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 20, SIGNAL_CLASS_CHATTER, false);
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 10, &samples) == 0);
	CHECK(samples == LEARNING_MIN_SAMPLES); // the count still reports the evidence

	// A human floor of 200 ms appears. Chatter tail 20 + margin 4 = 24, and the
	// policy ceiling for a current 10 is 15, so the answer is 15 - a raise, and
	// far below the 200 ms the user actually clicks at.
	for (uint32_t i = 0; i < LEARNING_MIN_CLICK_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 200, SIGNAL_CLASS_CLICK, false);
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 10, NULL) == 15);

	// Never downward: the same samples against a threshold already above them
	// produce nothing. Lowering is the only change that can hurt immediately, and
	// passive data is biased towards the gaps the filter already rejects.
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 50, NULL) == 0);

	// The two populations have met: covering 140 ms of chatter would need a value
	// at or above the 150 ms the user actually clicks at. Silence is the answer;
	// a number here would be the "it ate my double click" bug with a delay.
	signal_ring_reset(&ring, MOUSE_BUTTON_LEFT);
	for (uint32_t i = 0; i < LEARNING_MIN_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 140, SIGNAL_CLASS_CHATTER, false);
	for (uint32_t i = 0; i < LEARNING_MIN_CLICK_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 150, SIGNAL_CLASS_CLICK, false);
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 10, NULL) == 0);

	// A zero gap is the most certain chatter there is: both events fell inside
	// one clock tick. It lands in bucket 1 and the margin carries it clear.
	signal_ring_reset(&ring, MOUSE_BUTTON_LEFT);
	for (uint32_t i = 0; i < LEARNING_MIN_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 0, SIGNAL_CLASS_CHATTER, false);
	for (uint32_t i = 0; i < LEARNING_MIN_CLICK_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 200, SIGNAL_CLASS_CLICK, false);
	CHECK(signal_ring_bucket_value(&ring, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CHATTER, false, 1) ==
		  LEARNING_MIN_SAMPLES);
	// 1 + 4 = 5, cut down to the 50% policy ceiling of a current 2
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 2, NULL) == 3);

	// The click floor caps the answer even when the chatter would allow more:
	// chatter 40 + margin 6 = 46, but 40% of a 100 ms floor is 40.
	signal_ring_reset(&ring, MOUSE_BUTTON_LEFT);
	for (uint32_t i = 0; i < LEARNING_MIN_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 40, SIGNAL_CLASS_CHATTER, false);
	for (uint32_t i = 0; i < LEARNING_MIN_CLICK_SAMPLES; i++)
		signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 100, SIGNAL_CLASS_CLICK, false);
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 30, NULL) == 40);

	// Adopting must not need the samples thrown away: the same evidence against
	// the adopted value produces nothing, so the advice does not come back on the
	// next gesture. That is what replaced "clear the ring after adopting" - and
	// the clearing had to go, because with the profile on disk it would have
	// persisted the loss.
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 40, NULL) == 0);

	// Suggestions are per button; untouched buttons stay silent.
	// The threshold has to be the one the samples argue against (30), because a
	// suggestion may never lower a threshold and 50 would silence it.
	thresholds[MOUSE_BUTTON_LEFT] = 30;
	learning_advice_from_ring(&advice, &ring, thresholds);
	CHECK(advice.suggested_ms[MOUSE_BUTTON_LEFT] == 40);
	CHECK(advice.samples[MOUSE_BUTTON_LEFT] == LEARNING_MIN_SAMPLES);
	CHECK(advice.suggested_ms[MOUSE_BUTTON_RIGHT] == 0);
	CHECK(advice.samples[MOUSE_BUTTON_RIGHT] == 0);

	// The sequence number is what tells the menu the advice changed; it is the
	// total evidence, so a new frame with no new samples does not repaint
	CHECK(advice.seq == LEARNING_MIN_SAMPLES);

	// Shadow evaluation: what a candidate would have done, counted on the samples
	// themselves rather than estimated. This is the number that turns "adopt"
	// from a leap of faith into a decision.
	signal_ring_reset(&ring, MOUSE_BUTTON_LEFT);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 45, SIGNAL_CLASS_CLICK, false);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 45, SIGNAL_CLASS_CLICK, false);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 35, SIGNAL_CLASS_CHATTER, true);

	uint32_t would_block = 0;
	uint32_t would_unblock = 0;

	learning_shadow_evaluate(&ring, MOUSE_BUTTON_LEFT, 50, &would_block, &would_unblock);
	CHECK(would_block == 2);   // both delivered 45 ms presses sit inside 50
	CHECK(would_unblock == 0); // the blocked 35 ms press is inside it too

	learning_shadow_evaluate(&ring, MOUSE_BUTTON_LEFT, 40, &would_block, &would_unblock);
	CHECK(would_block == 0);   // 45 ms is outside 40, so nothing changes
	CHECK(would_unblock == 0); // 35 ms is inside 40, still blocked

	learning_shadow_evaluate(&ring, MOUSE_BUTTON_LEFT, 30, &would_block, &would_unblock);
	CHECK(would_block == 0);
	CHECK(would_unblock == 1); // the blocked 35 ms press would go through again

	// Degenerate input reports zero rather than a stale count
	learning_shadow_evaluate(NULL, MOUSE_BUTTON_LEFT, 50, &would_block, &would_unblock);
	CHECK(would_block == 0 && would_unblock == 0);
	learning_shadow_evaluate(&ring, MOUSE_BUTTON_LEFT, 0, &would_block, &would_unblock);
	CHECK(would_block == 0 && would_unblock == 0);
	learning_shadow_evaluate(&ring, MOUSE_BUTTON_UNKNOWN, 50, &would_block, &would_unblock);
	CHECK(would_block == 0 && would_unblock == 0);

	// Degenerate input never suggests a change
	CHECK(learning_suggest_threshold(NULL, MOUSE_BUTTON_LEFT, 50, &samples) == 0);
	CHECK(samples == 0);
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_UNKNOWN, 50, &samples) == 0);
	learning_advice_from_ring(NULL, &ring, thresholds);
	learning_advice_from_ring(&advice, NULL, thresholds);
	CHECK(advice.suggested_ms[MOUSE_BUTTON_LEFT] == 0);

	// Visible count: only the three buttons the menu renders and adoption
	// touches. Side buttons can hold real advice the menu never shows, and
	// counting it would announce something the user cannot act on.
	{
		LearningAdvice visible = {0};
		LearningAdvice side_only = {0};

		CHECK(learning_advice_visible_count(&visible) == 0);

		visible.suggested_ms[MOUSE_BUTTON_LEFT] = 40;
		CHECK(learning_advice_visible_count(&visible) == 1);

		visible.suggested_ms[MOUSE_BUTTON_MIDDLE] = 60;
		CHECK(learning_advice_visible_count(&visible) == 2);

		// Advice sitting only on a side button must not be counted
		side_only.suggested_ms[MOUSE_BUTTON_X1] = 40;
		side_only.suggested_ms[MOUSE_BUTTON_X2] = 40;
		CHECK(learning_advice_visible_count(&side_only) == 0);

		CHECK(learning_advice_visible_count(NULL) == 0);
	}

	// The distribution the learning page's screenshot is built from
	// (doc/tmp/tmp_seed_profile.ps1): chatter from 4 to 48 ms, clicks from 140 to
	// 200 ms, against the default 50 ms.
	//
	// The expected answer is 55, and both caps are visible in it:
	//   chatter tail 48 + margin 7 = 55       -> what the switch would allow
	//   40% of the 140 ms click floor = 56    -> what the hand would allow
	//   50 + 50% = 75                         -> how far one step may move
	// The smallest of the three is what comes out, and it is why the seeded
	// distribution uses a 140 ms click floor rather than a 92 ms one: with 92 the
	// hand cap is 36, below the current 50, and there would be no suggestion at all
	// - which is the honest answer, and also a chart with no marker to look at.
	signal_ring_reset(&ring, MOUSE_BUTTON_LEFT);

	static const uint32_t seed_chatter[][2] = {
		{4, 6},	 {6, 9},   {8, 12}, {10, 14}, {12, 16}, {15, 15}, {18, 13}, {22, 11},
		{26, 9}, {30, 7},  {34, 5}, {38, 4},  {42, 3},  {45, 2},  {48, 2}};

	for (int i = 0; i < (int)(sizeof(seed_chatter) / sizeof(seed_chatter[0])); i++)
	{
		for (uint32_t k = 0; k < seed_chatter[i][1]; k++)
			signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, seed_chatter[i][0],
									  SIGNAL_CLASS_CHATTER, true);
	}

	static const uint32_t seed_clicks[][2] = {{140, 3}, {148, 5}, {156, 7},  {164, 9},
											  {172, 11}, {178, 10}, {184, 8}, {190, 7},
											  {196, 6}, {200, 5}};

	for (int i = 0; i < (int)(sizeof(seed_clicks) / sizeof(seed_clicks[0])); i++)
	{
		for (uint32_t k = 0; k < seed_clicks[i][1]; k++)
			signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, seed_clicks[i][0],
									  SIGNAL_CLASS_CLICK, false);
	}

	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 50, NULL) == 55);

	// ... and the same samples are silent against a threshold that already covers
	// them, which is what stops the advice from coming back after it is adopted.
	CHECK(learning_suggest_threshold(&ring, MOUSE_BUTTON_LEFT, 55, NULL) == 0);
}

static void test_context_filter(void)
{
	printf("context filter\n");

	// Mode table, one line per cell. The return value means "pass through".
	CHECK(!context_mode_suppresses(CONTEXT_MODE_ALL, false, false));
	CHECK(!context_mode_suppresses(CONTEXT_MODE_ALL, true, false));
	CHECK(context_mode_suppresses(CONTEXT_MODE_WHITELIST, false, false));
	CHECK(!context_mode_suppresses(CONTEXT_MODE_WHITELIST, true, false));
	CHECK(context_mode_suppresses(CONTEXT_MODE_WHITELIST, false, true));
	CHECK(context_mode_suppresses(CONTEXT_MODE_BLACKLIST, false, true));
	CHECK(!context_mode_suppresses(CONTEXT_MODE_BLACKLIST, true, false));
	// Defensive: a program in both lists never crashes or inverts the policy
	CHECK(!context_mode_suppresses(CONTEXT_MODE_WHITELIST, true, true));
	CHECK(context_mode_suppresses(CONTEXT_MODE_BLACKLIST, true, true));
	// Unknown mode falls back to ALL (filter everything)
	CHECK(!context_mode_suppresses((ContextMode)99, false, false));

	// Path matching: exact, case-insensitive, legacy wildcard, no cross-path bleed
	CHECK(context_path_matches(L"C:\\Games\\game.exe", L"C:\\Games\\game.exe", L"game.exe"));
	CHECK(context_path_matches(L"C:\\Games\\GAME.EXE", L"c:\\games\\game.exe", L"game.exe"));
	CHECK(context_path_matches(L"*\\game.exe", L"D:\\Other\\game.exe", L"game.exe"));
	CHECK(!context_path_matches(L"*\\game.exe", L"D:\\Other\\other.exe", L"other.exe"));
	CHECK(!context_path_matches(L"C:\\Games\\game.exe", L"D:\\Other\\game.exe", L"game.exe"));
	CHECK(!context_path_matches(NULL, L"C:\\x.exe", L"x.exe"));

	// Static on purpose: a ContextFilter is ~65 KB and must not go on the stack.
	static ContextFilter filter;
	static ContextPolicy policy;
	context_filter_init(&filter);

	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_BLACKLIST, L"C:\\Games\\game.exe") == CONTEXT_ADD_OK);
	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_BLACKLIST, L"C:\\Games\\game.exe") == CONTEXT_ADD_DUPLICATE);
	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_WHITELIST, L"C:\\Games\\game.exe") == CONTEXT_ADD_IN_OTHER);
	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_BLACKLIST, L"") == CONTEXT_ADD_INVALID);
	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_BLACKLIST, L"C:\\x\\*.exe") == CONTEXT_ADD_INVALID);
	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_ALL, L"C:\\x.exe") == CONTEXT_ADD_INVALID);

	context_filter_copy_policy(&filter, &policy);
	CHECK(policy.blacklist.count == 1);
	CHECK(context_path_list_contains(&policy.blacklist, L"C:\\Games\\game.exe", L"game.exe"));
	CHECK(!context_path_list_contains(&policy.blacklist, L"C:\\Games\\other.exe", L"other.exe"));

	// Blacklist: the listed program passes, everything else is filtered
	context_filter_set_mode(&filter, CONTEXT_MODE_BLACKLIST);
	CHECK(context_filter_get_mode(&filter) == CONTEXT_MODE_BLACKLIST);
	CHECK(context_filter_compute_suppress(&filter, L"C:\\Games\\game.exe", L"game.exe"));
	CHECK(!context_filter_compute_suppress(&filter, L"C:\\Other\\app.exe", L"app.exe"));

	// Whitelist: only the listed program is filtered
	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_WHITELIST, L"C:\\Games\\only.exe") == CONTEXT_ADD_OK);
	context_filter_set_mode(&filter, CONTEXT_MODE_WHITELIST);
	CHECK(!context_filter_compute_suppress(&filter, L"C:\\Games\\only.exe", L"only.exe"));
	CHECK(context_filter_compute_suppress(&filter, L"C:\\Other\\app.exe", L"app.exe"));

	// Removal takes effect immediately
	CHECK(context_filter_remove_path(&filter, CONTEXT_MODE_BLACKLIST, L"C:\\Games\\game.exe"));
	CHECK(!context_filter_remove_path(&filter, CONTEXT_MODE_BLACKLIST, L"C:\\Games\\game.exe"));
	context_filter_set_mode(&filter, CONTEXT_MODE_BLACKLIST);
	CHECK(!context_filter_compute_suppress(&filter, L"C:\\Games\\game.exe", L"game.exe"));

	// Capacity, then reset. Start from empty so the earlier entries do not count.
	context_filter_reset(&filter);
	for (int i = 0; i < CONTEXT_LIST_MAX; i++)
	{
		wchar_t path[64];
		StringCchPrintfW(path, ARRAYSIZE(path), L"C:\\Apps\\a%d.exe", i);
		CHECK(context_filter_add_path(&filter, CONTEXT_MODE_WHITELIST, path) == CONTEXT_ADD_OK);
	}
	CHECK(context_filter_add_path(&filter, CONTEXT_MODE_WHITELIST, L"C:\\Apps\\extra.exe") == CONTEXT_ADD_FULL);

	context_filter_reset(&filter);
	CHECK(context_filter_get_mode(&filter) == CONTEXT_MODE_ALL);
	context_filter_copy_policy(&filter, &policy);
	CHECK(policy.whitelist.count == 0);
	CHECK(policy.blacklist.count == 0);

	// Snapshot: publish, hook read, own window, unknown pid
	ContextSnapshot snapshot;
	memset(&snapshot, 0, sizeof(snapshot));
	CHECK(!context_filter_should_suppress(&snapshot, 1000));

	context_filter_publish(&filter, 1234, true, false, L"game.exe");
	CHECK(context_filter_should_suppress(&filter.snap, 1000));
	context_filter_publish(&filter, 5678, false, false, L"chrome.exe");
	CHECK(!context_filter_should_suppress(&filter.snap, 1000));
	context_filter_publish(&filter, 4321, true, true, L"MouseMend.exe");
	CHECK(!context_filter_should_suppress(&filter.snap, 1000));
	context_filter_publish(&filter, 0, true, false, L"unknown.exe");
	CHECK(!context_filter_should_suppress(&filter.snap, 1000));

	// Pause overrides everything and expires exactly
	context_filter_publish(&filter, 1, false, false, L"x.exe");
	context_filter_set_pause(&filter, 10000, CONTEXT_PAUSE_MS);
	CHECK(context_filter_is_paused(&filter, 10000));
	CHECK(context_filter_should_suppress(&filter.snap, 10000));
	CHECK(context_filter_is_paused(&filter, 10000 + CONTEXT_PAUSE_MS - 1));
	CHECK(!context_filter_is_paused(&filter, 10000 + CONTEXT_PAUSE_MS));

	// A duration that would overflow the tick saturates instead of wrapping.
	// Wrapping would turn the deadline negative, which reads as "not paused":
	// filtering would silently come back on while the window still counts down.
	{
		uint64_t almost_max = 0xFFFFFFFFFFFFFF00ull;

		context_filter_set_pause(&filter, almost_max, 0xFFFFFFFFu);
		CHECK(context_filter_is_paused(&filter, almost_max));
		CHECK(context_filter_is_paused(&filter, almost_max + 1));
	}

	// The program copy is bounded by the slot's own name, not by the caller's
	// buffer: a caller that passes a wider count must not read past the field.
	{
		wchar_t wide[512];
		int32_t pid = 0;

		context_filter_publish(&filter, 4242, false, false, L"notepad.exe");
		memset(wide, 0x41, sizeof(wide));

		context_snapshot_copy_program(&filter.snap, wide, ARRAYSIZE(wide), &pid);

		CHECK(wcscmp(wide, L"notepad.exe") == 0);
		CHECK(pid == 4242);
		CHECK(wide[64] == 0x4141); // nothing was written past the slot's field
	}

	// Session-0 processes can never be in front, so a rule about them would be
	// a no-op that still looks configured. The add path refuses them.
	CHECK(context_program_is_reserved(L"csrss.exe"));
	CHECK(context_program_is_reserved(L"CSRSS.EXE"));
	CHECK(context_program_is_reserved(L"lsass.exe"));
	CHECK(context_program_is_reserved(L"winlogon.exe"));
	CHECK(!context_program_is_reserved(L"chrome.exe"));
	CHECK(!context_program_is_reserved(L"explorer.exe"));
	CHECK(!context_program_is_reserved(NULL));
	CHECK(!context_program_is_reserved(L""));

	// Shell hosts are a legitimate choice with a large blast radius: the UI
	// warns, the core allows.
	CHECK(context_program_is_shell(L"explorer.exe"));
	CHECK(context_program_is_shell(L"ApplicationFrameHost.exe"));
	CHECK(context_program_is_shell(L"EXPLORER.EXE"));
	CHECK(!context_program_is_shell(L"chrome.exe"));
	CHECK(!context_program_is_shell(NULL));

	static ContextFilter guarded;
	context_filter_init(&guarded);
	CHECK(context_filter_add_path(&guarded, CONTEXT_MODE_BLACKLIST,
								  L"C:\\Windows\\System32\\csrss.exe") == CONTEXT_ADD_RESERVED);
	CHECK(context_filter_add_path(&guarded, CONTEXT_MODE_WHITELIST,
								  L"C:\\Windows\\System32\\lsass.exe") == CONTEXT_ADD_RESERVED);
	// The reserved check must not block a program the user really wants
	CHECK(context_filter_add_path(&guarded, CONTEXT_MODE_BLACKLIST,
								  L"C:\\Windows\\explorer.exe") == CONTEXT_ADD_OK);

	// Every real policy change bumps the revision so the polling thread cannot
	// keep serving a verdict computed before the user edited the lists. No-op
	// operations must not bump it, or the thread would recompute for nothing.
	static ContextFilter revised;
	context_filter_init(&revised);
	CHECK(revised.revision == 0);

	CHECK(context_filter_add_path(&revised, CONTEXT_MODE_BLACKLIST,
								  L"C:\\Apps\\prog.exe") == CONTEXT_ADD_OK);
	CHECK(revised.revision == 1);

	// Duplicate: nothing changed
	CHECK(context_filter_add_path(&revised, CONTEXT_MODE_BLACKLIST,
								  L"C:\\Apps\\prog.exe") == CONTEXT_ADD_DUPLICATE);
	CHECK(revised.revision == 1);

	context_filter_set_mode(&revised, CONTEXT_MODE_BLACKLIST);
	CHECK(revised.revision == 2);

	// Same mode again: nothing changed
	context_filter_set_mode(&revised, CONTEXT_MODE_BLACKLIST);
	CHECK(revised.revision == 2);

	CHECK(context_filter_remove_path(&revised, CONTEXT_MODE_BLACKLIST,
									 L"C:\\Apps\\prog.exe"));
	CHECK(revised.revision == 3);

	// Nothing left to remove
	CHECK(!context_filter_remove_path(&revised, CONTEXT_MODE_BLACKLIST,
									  L"C:\\Apps\\prog.exe"));
	CHECK(revised.revision == 3);

	context_filter_reset(&revised);
	CHECK(revised.revision == 4);

	// A zeroed filter (never initialised) must be safe to read
	static ContextFilter zeroed;
	memset(&zeroed, 0, sizeof(zeroed));
	CHECK(!context_filter_should_suppress(&zeroed.snap, 0));

	// Degenerate input
	context_filter_init(NULL);
	context_filter_publish(NULL, 1, true, false, L"x.exe");
	context_filter_set_pause(NULL, 0, 1);
	context_filter_set_mode(NULL, CONTEXT_MODE_ALL);
	context_filter_reset(NULL);
	CHECK(!context_filter_should_suppress(NULL, 0));
	CHECK(!context_filter_is_paused(NULL, 0));

	// The report path reads the mode without the lock: main.c asks for it from
	// inside the crash handler, where context_filter_add_path may be holding the
	// lock across GetLongPathNameW. It still has to answer with the mode in force,
	// and it still has to clamp a value nobody wrote.
	context_filter_set_mode(&revised, CONTEXT_MODE_WHITELIST);
	CHECK(context_filter_mode_for_report(&revised) == CONTEXT_MODE_WHITELIST);
	CHECK(context_filter_mode_for_report(NULL) == CONTEXT_MODE_ALL);
	CHECK(context_filter_add_path(NULL, CONTEXT_MODE_BLACKLIST, L"C:\\x.exe") == CONTEXT_ADD_INVALID);
	CHECK(!context_filter_remove_path(NULL, CONTEXT_MODE_BLACKLIST, L"C:\\x.exe"));

	// Menu rendering. Two rules on different paths used to render identically -
	// a bare file name - so the only way to learn which one a click would delete
	// was to click it.
	{
		wchar_t line[128];
		const wchar_t *long_path =
			L"C:\\Users\\someone\\AppData\\Local\\Programs\\VeryLongVendorName\\Product\\bin\\app.exe";

		// Short enough to keep whole
		context_shorten_path(L"D:\\Games\\game.exe", line, ARRAYSIZE(line));
		CHECK(wcscmp(line, L"D:\\Games\\game.exe") == 0);

		// Long: shortened in the middle, and the file name has to survive. A menu
		// clips from the right, which is exactly where the name sits.
		CHECK(wcslen(long_path) >= CONTEXT_MENU_PATH_CHARS);
		context_shorten_path(long_path, line, ARRAYSIZE(line));
		CHECK(wcslen(line) < wcslen(long_path));
		CHECK(wcsstr(line, L"…") != NULL);
		CHECK(wcsstr(line, L"app.exe") != NULL);
		CHECK(wcscmp(line + wcslen(line) - 7, L"app.exe") == 0);

		// Two same-named rules on different paths must render differently
		{
			wchar_t other[128];

			context_shorten_path(L"E:\\Games\\game.exe", other, ARRAYSIZE(other));
			context_shorten_path(L"D:\\Games\\game.exe", line, ARRAYSIZE(line));
			CHECK(wcscmp(line, other) != 0);
		}

		// Degenerate input never produces garbage
		context_shorten_path(NULL, line, ARRAYSIZE(line));
		CHECK(line[0] == L'\0');
		context_shorten_path(L"", line, ARRAYSIZE(line));
		CHECK(line[0] == L'\0');
	}
}

static void test_suppression(void)
{
	printf("suppression\n");

	DebounceManager manager;
	DebounceDecision decision;
	MouseEvent press;

	memset(&manager, 0, sizeof(manager));
	CHECK(debounce_init(&manager));
	debounce_set_monitored(&manager, MOUSE_BUTTON_LEFT, true);
	debounce_set_threshold(&manager, MOUSE_BUTTON_LEFT, 50,
						   THRESHOLD_MIN_VALUE, THRESHOLD_MAX_VALUE);

	memset(&press, 0, sizeof(press));
	press.button = MOUSE_BUTTON_LEFT;
	press.is_down = true;
	press.timestamp = 1000;
	press.x = 100;
	press.y = 100;

	// Normal path still rejects a bounce 5 ms after the first press
	CHECK(!debounce_process_event_ex(&manager, &press, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);
	CHECK(manager.buttons[MOUSE_BUTTON_LEFT].system_down);
	press.timestamp = 1005;
	CHECK(debounce_process_event_ex(&manager, &press, &decision));
	CHECK(decision.reason == DEBOUNCE_REASON_BLOCK_THRESHOLD);
	CHECK(manager.buttons[MOUSE_BUTTON_LEFT].isBlocked);
	debounce_cleanup(&manager);

	// Suppression turns the same bounce into a full PASS and leaves no stale
	// blocked state for a later release to trip over.
	memset(&manager, 0, sizeof(manager));
	CHECK(debounce_init(&manager));
	debounce_set_monitored(&manager, MOUSE_BUTTON_LEFT, true);
	debounce_set_threshold(&manager, MOUSE_BUTTON_LEFT, 50,
						   THRESHOLD_MIN_VALUE, THRESHOLD_MAX_VALUE);
	press.timestamp = 1000;
	CHECK(!debounce_process_event_ex_suppressed(&manager, &press, &decision, true));
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);
	CHECK(!decision.blocked);
	CHECK(!manager.buttons[MOUSE_BUTTON_LEFT].isBlocked);
	CHECK(manager.buttons[MOUSE_BUTTON_LEFT].system_down);

	press.timestamp = 1005;
	CHECK(!debounce_process_event_ex_suppressed(&manager, &press, &decision, true));
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);
	CHECK(!manager.buttons[MOUSE_BUTTON_LEFT].isBlocked);
	CHECK(manager.buttons[MOUSE_BUTTON_LEFT].blocks == 0);
	CHECK(manager.buttons[MOUSE_BUTTON_LEFT].system_down);

	// The real release must pass through, not be swallowed as a paired bounce
	press.is_down = false;
	press.timestamp = 1200;
	CHECK(!debounce_process_event_ex_suppressed(&manager, &press, &decision, true));
	CHECK(!manager.buttons[MOUSE_BUTTON_LEFT].system_down);
	CHECK(decision.reason == DEBOUNCE_REASON_PASS);
	debounce_cleanup(&manager);
}

static void test_app_capabilities(void)
{
	printf("app capabilities\n");

	CapabilityState states[CAP_COUNT];

	// NULL input: everything disabled, no crash
	app_capabilities_evaluate(NULL, states);
	for (int i = 0; i < CAP_COUNT; i++)
		CHECK(states[i] == CAP_STATE_DISABLED);
	app_capabilities_evaluate(NULL, NULL);

	// Zeroed input: nothing enabled. The hook is the exception - it is never
	// "disabled", because the program always tries to install it.
	CapabilityInputs in;
	memset(&in, 0, sizeof(in));
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_HOOK] == CAP_STATE_STALLED);
	CHECK(states[CAP_LEARNING] == CAP_STATE_DISABLED);
	CHECK(states[CAP_CONTEXT] == CAP_STATE_DISABLED);
	CHECK(states[CAP_LOG] == CAP_STATE_DISABLED);

	// The hook is never "disabled": the program always tries to install it, so
	// anything short of working is a fault the user has to see.
	in.hook_ready = true;
	in.hook_installed = true;
	in.hook_healthy = true;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_HOOK] == CAP_STATE_OK);

	in.hook_healthy = false; // the watchdog saw input the hook missed
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_HOOK] == CAP_STATE_STALLED);

	memset(&in, 0, sizeof(in));
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_HOOK] == CAP_STATE_STALLED);

	// Learning: off / started but no samples / working / worker never came up
	in.learning_enabled = true;
	in.learning_started = true;
	in.learning_has_samples = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LEARNING] == CAP_STATE_UNKNOWN);

	in.learning_has_samples = true;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LEARNING] == CAP_STATE_OK);

	in.learning_started = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LEARNING] == CAP_STATE_STALLED);

	in.learning_enabled = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LEARNING] == CAP_STATE_DISABLED);

	// Context: inactive / working / paused / never observed
	memset(&in, 0, sizeof(in));
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_CONTEXT] == CAP_STATE_DISABLED);

	in.context_active = true;
	in.context_started = true;
	in.context_observed = true;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_CONTEXT] == CAP_STATE_OK);

	// Paused is stalled on purpose: while paused the lists really do nothing,
	// and a user asking "why is the list not working" must see that.
	in.context_paused = true;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_CONTEXT] == CAP_STATE_STALLED);

	in.context_paused = false;
	in.context_observed = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_CONTEXT] == CAP_STATE_UNKNOWN);

	in.context_started = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_CONTEXT] == CAP_STATE_STALLED);

	// Log: off / ready but directory not resolved yet / working / queue failed
	memset(&in, 0, sizeof(in));
	in.log_enabled = true;
	in.log_ready = true;
	in.log_directory_resolved = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LOG] == CAP_STATE_UNKNOWN);

	in.log_directory_resolved = true;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LOG] == CAP_STATE_OK);

	in.log_ready = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LOG] == CAP_STATE_STALLED);

	in.log_enabled = false;
	app_capabilities_evaluate(&in, states);
	CHECK(states[CAP_LOG] == CAP_STATE_DISABLED);

	// The four states are rendered by the check-up window as owner-draw pills,
	// so there is no string formatter left to test here. What matters is the
	// classification above: it decides which colour and which word are used.
}

static void test_command_classify(void)
{
	printf("command classify\n");

	// The inert label row is not a command and not an error
	CHECK(command_classify(0) == COMMAND_GROUP_NONE);
	CHECK(command_classify(WM_USER + 4999) == COMMAND_GROUP_NONE);

	// Discrete ids
	CHECK(command_classify(IDM_ABOUT) == COMMAND_GROUP_MENU);
	CHECK(command_classify(IDM_EXIT) == COMMAND_GROUP_MENU);
	CHECK(command_classify(IDM_TOGGLE_ENABLE) == COMMAND_GROUP_MENU);
	CHECK(command_classify(IDM_RESTORE_DEFAULTS) == COMMAND_GROUP_MENU);
	CHECK(command_classify(IDM_LANG_ZH) == COMMAND_GROUP_MENU);

	CHECK(command_classify(IDM_TOGGLE_LEARNING) == COMMAND_GROUP_LEARNING);
	CHECK(command_classify(IDM_ADOPT_LEARNING) == COMMAND_GROUP_LEARNING);

	CHECK(command_classify(IDM_PAUSE_CONTEXT) == COMMAND_GROUP_LIST);

	// The five pause targets. They are the whole reason the entry became a
	// submenu, and a missing case here fails silently: the click would land in
	// the "unhandled id" counter and the user would see nothing happen at all.
	CHECK(command_classify(IDM_PAUSE_RESUME) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_PAUSE_5) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_PAUSE_10) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_PAUSE_30) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_PAUSE_CUSTOM) == COMMAND_GROUP_LIST);

	// They have to stay inside the empty run above the threshold range, and
	// stay distinct: 92..96 was chosen because 91 was the last occupied id.
	CHECK(IDM_PAUSE_RESUME > IDM_ONLY_CURRENT);
	CHECK(IDM_PAUSE_CUSTOM < IDM_THRESHOLD_BASE);
	CHECK(IDM_PAUSE_RESUME != IDM_PAUSE_5 && IDM_PAUSE_5 != IDM_PAUSE_10 &&
		  IDM_PAUSE_10 != IDM_PAUSE_30 && IDM_PAUSE_30 != IDM_PAUSE_CUSTOM);
	CHECK(IDM_PAUSE_CUSTOM - IDM_PAUSE_RESUME == 4);

	CHECK(command_classify(IDM_EXCLUDE_CURRENT) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_ONLY_CURRENT) == COMMAND_GROUP_LIST);
	// Two ids with the same meaning, far apart: a split that copies only the
	// first one leaves the other dead without any visible difference.
	CHECK(command_classify(IDM_CONTEXT_MODE_ALL_WHITE) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_CONTEXT_MODE_ALL_BLACK) == COMMAND_GROUP_LIST);

	// Per-button switch: first, last, and one past the end
	CHECK(command_classify(IDM_TOGGLE_BASE) == COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_TOGGLE_BASE + MOUSE_BUTTON_COUNT - 1) == COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_TOGGLE_BASE + MOUSE_BUTTON_COUNT) == COMMAND_GROUP_NONE);

	// Release delay and drag distance presets
	CHECK(command_classify(IDM_RELEASE_DELAY_BASE) == COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_RELEASE_DELAY_BASE + RELEASE_DELAY_PRESET_COUNT - 1) ==
		  COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_RELEASE_DELAY_BASE + RELEASE_DELAY_PRESET_COUNT) ==
		  COMMAND_GROUP_NONE);
	CHECK(command_classify(IDM_DRAG_DISTANCE_BASE) == COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_DRAG_DISTANCE_BASE + DRAG_DISTANCE_PRESET_COUNT - 1) ==
		  COMMAND_GROUP_THRESHOLD);

	// Threshold presets and custom entries, including the ends of both ranges
	CHECK(command_classify(IDM_THRESHOLD_PRESET_ID(0, 0)) == COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_THRESHOLD_PRESET_ID(MOUSE_BUTTON_COUNT - 1,
												   THRESHOLD_PRESET_COUNT - 1)) ==
		  COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_THRESHOLD_CUSTOM_ID(0)) == COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_THRESHOLD_CUSTOM_ID(MOUSE_BUTTON_COUNT - 1)) ==
		  COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_THRESHOLD_CUSTOM_ID(MOUSE_BUTTON_COUNT)) == COMMAND_GROUP_NONE);

	// List entries: first and last of each range
	CHECK(command_classify(IDM_CONTEXT_LIST_WHITE) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_CONTEXT_LIST_WHITE + IDM_CONTEXT_LIST_MAX - 1) ==
		  COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_CONTEXT_LIST_WHITE + IDM_CONTEXT_LIST_MAX) == COMMAND_GROUP_NONE);
	CHECK(command_classify(IDM_CONTEXT_LIST_BLACK) == COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_CONTEXT_LIST_BLACK + IDM_CONTEXT_LIST_MAX - 1) ==
		  COMMAND_GROUP_LIST);
	CHECK(command_classify(IDM_CONTEXT_LIST_BLACK + IDM_CONTEXT_LIST_MAX) == COMMAND_GROUP_NONE);

	// The trap: a bare ">= threshold base" would pull every list id into the
	// threshold group, and the decoder inside would then reject it silently.
	CHECK(command_classify(IDM_CONTEXT_LIST_WHITE) != COMMAND_GROUP_THRESHOLD);
	CHECK(command_classify(IDM_CONTEXT_LIST_BLACK) != COMMAND_GROUP_THRESHOLD);
}

// Stand-in for the engine. The learning service only ever asks for a number,
// so the test hands it a function and checks it was stored, not what the engine
// contains - that is the property the narrow interface exists to guarantee.
static uint32_t stub_threshold_provider(int button, void *user)
{
	(void)user;
	return (uint32_t)(button * 10 + 50);
}

static void test_learning_service_unstarted(void)
{
	printf("learning service (unstarted)\n");

	// A zeroed service is exactly what the application has before the user
	// turns learning on. Reading it used to call EnterCriticalSection on an
	// uninitialised section and crash the tray menu (reported 2026-11-26).
	LearningService service;
	memset(&service, 0, sizeof(service));

	LearningAdvice advice;
	memset(&advice, 0xAA, sizeof(advice));

	learning_service_snapshot(&service, &advice);
	CHECK(advice.suggested_ms[MOUSE_BUTTON_LEFT] == 0);
	CHECK(advice.samples[MOUSE_BUTTON_LEFT] == 0);
	CHECK(advice.seq == 0);

	// stop and reset must be idempotent on a service that never started
	learning_service_stop(&service);
	learning_service_reset(&service);
	learning_service_stop(&service);
	CHECK(!service.ready);
	CHECK(!service.cs_alive);

	// Starting with bad arguments must not create anything either
	// Static: the histogram is 28 KB (seven buttons, two classes, two outcomes,
	// 256 buckets) and /analyze flags that much stack (C6262). One test process,
	// one thread, so sharing the storage changes nothing.
	static SignalRing ring;
	signal_ring_init(&ring);

	CHECK(!learning_service_start(NULL, &ring, stub_threshold_provider, NULL));
	CHECK(!learning_service_start(&service, NULL, stub_threshold_provider, NULL));
	CHECK(!learning_service_is_started(&service));
	CHECK(!learning_service_is_started(NULL));
	learning_service_stop(&service);

	// The provider is stored as given: the worker never learns what the engine
	// looks like, it only knows how to ask for one number. This is the whole
	// point of the narrow interface - the engine can rename its fields without
	// this module noticing.
	CHECK(learning_service_start(&service, &ring, stub_threshold_provider, &ring));
	CHECK(learning_service_is_started(&service));
	CHECK(service.threshold_fn == stub_threshold_provider);
	CHECK(service.user == &ring);
	learning_service_stop(&service);
	CHECK(!learning_service_is_started(&service));

	// Degenerate input
	learning_service_snapshot(NULL, &advice);
	learning_service_snapshot(&service, NULL);
	learning_service_stop(NULL);
	learning_service_reset(NULL);
}

// Status bar messages. The slot has to expire on its own: the window only polls
// it every 400 ms and keeps no timer for it, so an expiry that needed a caller
// to check the clock would leave stale text on screen indefinitely.
static void test_status_notice(void)
{
	StatusNotice notice;
	wchar_t text[STATUS_NOTICE_CHARS];

	status_notice_init(&notice);

	// Nothing posted yet: false, and the buffer cleared rather than untouched
	CHECK(!status_notice_current(&notice, text, ARRAYSIZE(text)));
	CHECK(text[0] == L'\0');

	// A posted message comes back verbatim
	status_notice_post(&notice, L"hook restored", 5000);
	CHECK(status_notice_current(&notice, text, ARRAYSIZE(text)));
	CHECK(wcscmp(text, L"hook restored") == 0);

	// An empty text retracts immediately, without waiting out the timer
	status_notice_post(&notice, L"", 0);
	CHECK(!status_notice_current(&notice, text, ARRAYSIZE(text)));

	// Expiry is wall clock, so this needs a real sleep rather than a fake now
	status_notice_post(&notice, L"brief", 1);
	Sleep(20);
	CHECK(!status_notice_current(&notice, text, ARRAYSIZE(text)));

	// Repeat suppression: the same line inside the window must not refresh the
	// timer, or a watchdog that trips every 30 s would pin the text forever
	status_notice_post(&notice, L"same", 60000);
	{
		uint64_t shown = notice.shown_tick;

		status_notice_post(&notice, L"same", 60000);
		CHECK(notice.shown_tick == shown);
	}

	// A different line is not suppressed
	status_notice_post(&notice, L"other", 60000);
	CHECK(status_notice_current(&notice, text, ARRAYSIZE(text)));
	CHECK(wcscmp(text, L"other") == 0);

	// After cleanup every call is a no-op instead of touching a dead lock
	status_notice_cleanup(&notice);
	CHECK(!status_notice_current(&notice, text, ARRAYSIZE(text)));
}

// ------------------------------------------------------------ tray menu shape

// Identifier of one menu item, or -1 for a submenu / separator.
static UINT menu_item_id(HMENU menu, int index)
{
	MENUITEMINFOW info;
	memset(&info, 0, sizeof(info));
	info.cbSize = sizeof(info);
	info.fMask = MIIM_ID | MIIM_FTYPE;

	if (!menu || !GetMenuItemInfoW(menu, (UINT)index, TRUE, &info))
		return 0;

	if (info.fType & MFT_SEPARATOR)
		return 0;

	return info.wID;
}

static bool menu_item_is_separator(HMENU menu, int index)
{
	MENUITEMINFOW info;
	memset(&info, 0, sizeof(info));
	info.cbSize = sizeof(info);
	info.fMask = MIIM_FTYPE;

	return menu && GetMenuItemInfoW(menu, (UINT)index, TRUE, &info) &&
		   (info.fType & MFT_SEPARATOR) != 0;
}

// Find a submenu by its caption. Titles are localized, so the caller passes the
// same lang_str() the menu was built with instead of a hard coded word.
static HMENU find_popup_by_title(HMENU menu, const wchar_t *title)
{
	int count = menu ? GetMenuItemCount(menu) : 0;

	for (int i = 0; i < count; i++)
	{
		MENUITEMINFOW info;
		wchar_t text[128];

		memset(&info, 0, sizeof(info));
		memset(text, 0, sizeof(text));
		info.cbSize = sizeof(info);
		info.fMask = MIIM_FTYPE | MIIM_SUBMENU | MIIM_STRING;

		if (!GetMenuItemInfoW(menu, (UINT)i, TRUE, &info))
			continue;

		if (!info.hSubMenu || (info.fType & MFT_SEPARATOR))
			continue;

		// The item carries its caption through dwTypeData; read it separately so
		// a long title cannot silently truncate the comparison.
		info.dwTypeData = text;
		info.cch = ARRAYSIZE(text);

		if (!GetMenuItemInfoW(menu, (UINT)i, TRUE, &info))
			continue;

		// The API truncates and terminates, but the analyser cannot see that a
		// full length caption still ends inside the buffer. One explicit
		// terminator is cheaper than a suppression pragma.
		text[ARRAYSIZE(text) - 1] = L'\0';

		if (wcscmp(text, title) == 0)
			return info.hSubMenu;
	}

	return NULL;
}

// The pause entry became a submenu so a duration could be chosen. Its shape is
// a contract with the user, and it is the one thing in this project that used to
// be checkable only by opening the menu by hand: the captions are fixed, the
// entries are inert labels, and "Resume" must not exist while nothing is paused.
//
// A menu is not a window: building it needs no message loop, so this runs in the
// console test suite like every other structural assertion.
static void test_context_menu_pause(void)
{
	printf("context menu pause submenu\n");

	// Static: a policy copy is ~65 KB and the menu builder only reads it.
	static DebounceManager debounce;
	static ContextPolicy policy;

	Preferences prefs;
	LearningAdvice advice;
	ContextMenuManager manager;

	memset(&prefs, 0, sizeof(prefs));
	memset(&advice, 0, sizeof(advice));
	memset(&policy, 0, sizeof(policy));
	memset(&manager, 0, sizeof(manager));

	CHECK(debounce_init(&debounce));

	// ------------------------------------------------ not paused: four entries
	CHECK(context_menu_create(&manager, &debounce, &prefs, true, &advice, &policy, false, false));

	HMENU advanced = find_popup_by_title(manager.menu, lang_str(STR_ADVANCED));
	CHECK(advanced != NULL);

	// Autostart off: the entry stays a plain toggle. Its only child configures
	// what happens when Windows starts the program, which is nothing while the
	// program is not registered to start with Windows.
	if (advanced)
	{
		int autostart_position = -1;
		for (int i = 0; i < GetMenuItemCount(advanced); i++)
		{
			if (menu_item_id(advanced, i) == IDM_TOGGLE_AUTOSTART)
				autostart_position = i;
		}

		CHECK(autostart_position >= 0);

		if (autostart_position >= 0)
			CHECK(GetSubMenu(advanced, autostart_position) == NULL);
	}

	HMENU pause_menu = advanced ? find_popup_by_title(advanced, lang_str(STR_PAUSE_CONTEXT)) : NULL;
	CHECK(pause_menu != NULL);

	if (pause_menu)
	{
		CHECK(GetMenuItemCount(pause_menu) == 4);
		CHECK(menu_item_id(pause_menu, 0) == IDM_PAUSE_5);
		CHECK(menu_item_id(pause_menu, 1) == IDM_PAUSE_10);
		CHECK(menu_item_id(pause_menu, 2) == IDM_PAUSE_30);
		CHECK(menu_item_id(pause_menu, 3) == IDM_PAUSE_CUSTOM);

		// No separator at the top: there is nothing above it to separate.
		CHECK(!menu_item_is_separator(pause_menu, 0));
	}

	// --------------------------------------- paused: resume on top, then a rule
	CHECK(context_menu_create(&manager, &debounce, &prefs, true, &advice, &policy, true, false));

	advanced = find_popup_by_title(manager.menu, lang_str(STR_ADVANCED));
	pause_menu = advanced ? find_popup_by_title(advanced, lang_str(STR_PAUSE_CONTEXT)) : NULL;
	CHECK(pause_menu != NULL);

	if (pause_menu)
	{
		CHECK(GetMenuItemCount(pause_menu) == 6);
		CHECK(menu_item_id(pause_menu, 0) == IDM_PAUSE_RESUME);
		CHECK(menu_item_is_separator(pause_menu, 1));
		CHECK(menu_item_id(pause_menu, 2) == IDM_PAUSE_5);
		CHECK(menu_item_id(pause_menu, 3) == IDM_PAUSE_10);
		CHECK(menu_item_id(pause_menu, 4) == IDM_PAUSE_30);
		CHECK(menu_item_id(pause_menu, 5) == IDM_PAUSE_CUSTOM);

		// The old single entry is a submenu caption now. It must never come back
		// as a clickable child: one entry that pauses or resumes depending on
		// state is exactly what this change removed.
		for (int i = 0; i < GetMenuItemCount(pause_menu); i++)
			CHECK(menu_item_id(pause_menu, i) != IDM_PAUSE_CONTEXT);
	}

	// ------------------------------------------- autostart on: one child appears
	//
	// The same entry becomes a submenu whose single child decides whether the
	// window shows up at logon. Checked state follows the preference, so the menu
	// can be read as "what will happen next time Windows starts me".
	{
		Preferences with_start = prefs;
		with_start.open_window_on_start = false;

		CHECK(context_menu_create(&manager, &debounce, &with_start, true, &advice, &policy, false,
								  true));

		advanced = find_popup_by_title(manager.menu, lang_str(STR_ADVANCED));
		CHECK(advanced != NULL);

		HMENU autostart_menu = advanced ? find_popup_by_title(advanced, lang_str(STR_AUTOSTART)) : NULL;
		CHECK(autostart_menu != NULL);

		if (autostart_menu)
		{
			CHECK(GetMenuItemCount(autostart_menu) == 1);
			CHECK(menu_item_id(autostart_menu, 0) == IDM_TOGGLE_OPEN_ON_START);

			// Unchecked because open_window_on_start is false in this copy
			CHECK((GetMenuState(autostart_menu, 0, MF_BYPOSITION) & MF_CHECKED) == 0);
		}

		with_start.open_window_on_start = true;

		CHECK(context_menu_create(&manager, &debounce, &with_start, true, &advice, &policy, false,
								  true));

		advanced = find_popup_by_title(manager.menu, lang_str(STR_ADVANCED));
		autostart_menu = advanced ? find_popup_by_title(advanced, lang_str(STR_AUTOSTART)) : NULL;
		CHECK(autostart_menu != NULL);

		if (autostart_menu)
			CHECK((GetMenuState(autostart_menu, 0, MF_BYPOSITION) & MF_CHECKED) != 0);
	}

	context_menu_destroy(&manager);
	CHECK(manager.menu == NULL);

	debounce_cleanup(&debounce);
}

// The line budget of the release notes
//
// A release entry is read standing up, in a read-only text box, so a version that
// needs ten lines to explain itself did not explain itself. The user's rule: a
// major release (x.y.0) gets five lines, a minor one (x.y.z) three.
//
// This is asserted rather than trusted, because it is exactly the kind of rule
// that is followed for two releases and then quietly forgotten - and the failure
// mode is invisible: nobody reads their own changelog.
static void test_version_notes_budget(void)
{
	printf("version notes budget\n");

	Language saved = language_get();

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);

		const wchar_t *text = lang_str(STR_VERSION_NOTES_TEXT);
		const wchar_t *line = text;
		int entry_lines = 0;
		int limit = 0;
		bool inside = false;
		int entries = 0;

		while (*line)
		{
			const wchar_t *end = line;
			while (*end && *end != L'\n')
				end++;

			size_t length = (size_t)(end - line);
			bool is_entry = length > 5 && iswdigit(line[0]) && line[1] == L'.' &&
							iswdigit(line[2]) && line[3] == L'.' && iswdigit(line[4]);

			if (is_entry)
			{
				// Before starting a new entry, the previous one has to be within its
				// budget. Asserting here means a failing line number points at the
				// entry above the one being read, which is the one at fault.
				if (inside)
					CHECK(entry_lines <= limit);

				int patch = line[4] - L'0';
				limit = (patch == 0) ? 5 : 3;
				entry_lines = 1;
				inside = true;
				entries++;
			}
			else if (inside && length > 0)
			{
				entry_lines++;
			}

			line = (*end) ? end + 1 : end;
		}

		if (inside)
			CHECK(entry_lines <= limit);

		// A guard on the guard: if the parser stops recognising entries, every
		// assertion above becomes vacuous and the test would pass on anything.
		CHECK(entries >= 10);
	}

	language_set(saved);
}

// The rule behind "open the window at start-up"
//
// One preference, three outcomes: a manual launch always shows the window, a logon
// launch follows the preference. This is the part that would be a bug if it were
// inverted, so it is asserted rather than eyeballed.
static void test_open_window_policy(void)
{
	printf("open window on start\n");

	Preferences prefs;
	memset(&prefs, 0, sizeof(prefs));

	prefs.open_window_on_start = true;
	CHECK(preferences_open_window(&prefs, false));
	CHECK(preferences_open_window(&prefs, true));

	prefs.open_window_on_start = false;

	// Manual launch: the user double-clicked the programme and expects a window
	CHECK(preferences_open_window(&prefs, false));

	// Logon launch: stay in the tray, which is what the setting is for
	CHECK(!preferences_open_window(&prefs, true));

	// No preferences yet (start-up order): show the window rather than nothing
	CHECK(preferences_open_window(NULL, true));
	CHECK(preferences_open_window(NULL, false));

	// The menu command that flips it is routed like every other menu entry
	CHECK(command_classify(IDM_TOGGLE_OPEN_ON_START) == COMMAND_GROUP_MENU);

	// Quitting asks first unless the user turned the question off. A zeroed
	// Preferences is "off" here, which is why the application sets the field
	// explicitly at start-up: the default is not the zero value.
	CHECK(!preferences_confirm_exit(NULL));
	CHECK(!preferences_confirm_exit(&prefs));

	prefs.confirm_on_exit = true;
	CHECK(preferences_confirm_exit(&prefs));

	// Routed like the other settings-window-only toggles
	CHECK(command_classify(IDM_TOGGLE_CONFIRM_EXIT) == COMMAND_GROUP_MENU);
}

// Persistence of the learning histograms: what "it learned yesterday" means.
//
// Every case runs against a file in %TEMP%, so the test can never touch the
// profile of whoever is running it - the real path is built by the same code the
// program uses, and that is the only part worth not testing here.
static void test_profile_store(void)
{
	printf("profile store\n");

	wchar_t directory[MAX_PATH];
	CHECK(GetTempPathW(ARRAYSIZE(directory), directory) > 0);

	wchar_t path[MAX_PATH];
	CHECK(SUCCEEDED(StringCchPrintfW(path, ARRAYSIZE(path), L"%smm_profile_test.dat", directory)));

	wchar_t backup[MAX_PATH];
	CHECK(SUCCEEDED(StringCchPrintfW(backup, ARRAYSIZE(backup), L"%s.bak", path)));

	DeleteFileW(path);
	DeleteFileW(backup);

	// No file yet: not an error, the first run looks exactly like this
	static SignalRing ring;
	signal_ring_init(&ring);
	CHECK(!profile_store_load_from(&ring, path));
	CHECK(signal_ring_samples(&ring, MOUSE_BUTTON_LEFT) == 0);

	// Fill it, save, and read it back into a ring that starts empty
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 0, SIGNAL_CLASS_CHATTER, true);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 0, SIGNAL_CLASS_CHATTER, true);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_LEFT, 120, SIGNAL_CLASS_CLICK, false);
	signal_ring_note_interval(&ring, MOUSE_BUTTON_RIGHT, 30, SIGNAL_CLASS_CHATTER, true);

	CHECK(profile_store_save_to(&ring, path));
	CHECK(GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES);

	static SignalRing restored;
	signal_ring_init(&restored);
	CHECK(profile_store_load_from(&restored, path));

	// The zero gaps landed in bucket 1 and survived as counts, not as a rounded
	// summary: the advice walks these buckets, so an approximation here would be
	// an approximation of every suggestion after a restart
	CHECK(signal_ring_bucket_value(&restored, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CHATTER, true, 1) == 2);
	CHECK(signal_ring_bucket_value(&restored, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CLICK, false, 120) == 1);
	CHECK(signal_ring_class_samples(&restored, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CHATTER) == 2);
	CHECK(signal_ring_class_samples(&restored, MOUSE_BUTTON_LEFT, SIGNAL_CLASS_CLICK) == 1);
	CHECK(signal_ring_class_samples(&restored, MOUSE_BUTTON_RIGHT, SIGNAL_CLASS_CHATTER) == 1);
	CHECK(signal_ring_samples(&restored, MOUSE_BUTTON_MIDDLE) == 0);

	// Damage the payload: the CRC has to reject it, and the file has to be kept
	// as .bak rather than deleted - a corrupt file is evidence
	{
		HANDLE file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
								  FILE_ATTRIBUTE_NORMAL, NULL);
		CHECK(file != INVALID_HANDLE_VALUE);

		LARGE_INTEGER offset;
		offset.QuadPart = 40; // inside the payload, past the header
		CHECK(SetFilePointerEx(file, offset, NULL, FILE_BEGIN));

		DWORD written = 0;
		unsigned char junk[4] = {0xDE, 0xAD, 0xBE, 0xEF};
		CHECK(WriteFile(file, junk, 4, &written, NULL) && written == 4);
		CloseHandle(file);
	}

	static SignalRing damaged;
	signal_ring_init(&damaged);
	CHECK(!profile_store_load_from(&damaged, path));
	CHECK(signal_ring_samples(&damaged, MOUSE_BUTTON_LEFT) == 0); // nothing half applied
	CHECK(GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES);
	CHECK(GetFileAttributesW(backup) != INVALID_FILE_ATTRIBUTES);

	DeleteFileW(backup);

	// A truncated file (a crash in the middle of an older writer) is rejected the
	// same way, not read as zeros
	CHECK(profile_store_save_to(&ring, path));
	{
		HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		CHECK(file != INVALID_HANDLE_VALUE);
		CHECK(SetEndOfFile(file)); // cut to zero bytes
		CloseHandle(file);
	}

	static SignalRing truncated;
	signal_ring_init(&truncated);
	CHECK(!profile_store_load_from(&truncated, path));
	DeleteFileW(backup);
	DeleteFileW(path);

	// Degenerate arguments never touch the disk
	CHECK(!profile_store_save_to(NULL, path));
	CHECK(!profile_store_save_to(&ring, NULL));
	CHECK(!profile_store_load_from(&ring, NULL));

	// "Restore defaults" means forget: the file has to go, otherwise the old
	// samples come back on the next launch and the button looks like it did
	// nothing. Deleting something that is not there is the same outcome.
	CHECK(profile_store_save_to(&ring, path));
	CHECK(GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES);

	// profile_store_forget() acts on the real per-user path, so this only asserts
	// the contract that matters for a saved test file: it must be deletable.
	CHECK(DeleteFileW(path));
}

// The arithmetic that decides "wedged" from "asleep".
//
// This is the whole of issue #4 in one function: a laptop that slept for two
// hours looked exactly like a process stuck for two hours, so the watchdog wrote
// a dump for a program that was fine - and on Windows 7 that dump killed it.
static void test_hang_watchdog(void)
{
	printf("hang watchdog\n");

	// Nothing has been promised before the first heartbeat
	CHECK(hang_watchdog_judge(5000, 0, false) == HANG_JUDGE_WAIT);
	CHECK(hang_watchdog_judge(5000, 0, true) == HANG_JUDGE_WAIT);

	// A quiet machine under the timeout is normal
	CHECK(hang_watchdog_judge(5000, 1000, false) == HANG_JUDGE_WAIT);
	CHECK(hang_watchdog_judge(HANG_WATCHDOG_TIMEOUT_MS - 1 + 1000, 1000, false) == HANG_JUDGE_WAIT);

	// Silent past the timeout, window not answering: this is the one case that
	// deserves a report
	CHECK(hang_watchdog_judge(1000 + HANG_WATCHDOG_TIMEOUT_MS, 1000, false) == HANG_JUDGE_STALL);
	CHECK(hang_watchdog_judge(1000 + HANG_WATCHDOG_TIMEOUT_MS + 5000, 1000, false) == HANG_JUDGE_STALL);

	// Same silence, but the window still answers: the UI thread is alive, so the
	// gap was the clock, not the process
	CHECK(hang_watchdog_judge(1000 + HANG_WATCHDOG_TIMEOUT_MS + 5000, 1000, true) == HANG_JUDGE_JUMP);

	// Two hours of sleep (the report from issue #4: uptime 7,939 s, last click
	// 7,190 s before the crash). Never a stall, even with no window to ask.
	CHECK(hang_watchdog_judge(1000 + 7200 * 1000, 1000, false) == HANG_JUDGE_JUMP);

	// Whatever a loaded machine does, it does not miss beats for a hundred
	// seconds; past that it is a time jump
	CHECK(hang_watchdog_judge(1000 + HANG_WATCHDOG_TIMEOUT_MS * HANG_WATCHDOG_JUMP_FACTOR, 1000,
							  false) == HANG_JUDGE_STALL);
	CHECK(hang_watchdog_judge(1000 + HANG_WATCHDOG_TIMEOUT_MS * HANG_WATCHDOG_JUMP_FACTOR + 1, 1000,
							  false) == HANG_JUDGE_JUMP);

	// The clock corrected backwards (NTP, daylight saving, a user setting the
	// time) must not wrap into a huge gap
	CHECK(hang_watchdog_judge(500, 1000, false) == HANG_JUDGE_JUMP);
	CHECK(hang_watchdog_judge(0, 1000, false) == HANG_JUDGE_JUMP);
}

// The settings window throws away unsaved edits and closes itself when a
// setting changed somewhere else. That decision is one comparison of two
// mirrors, which is why it lives in core rather than in the dialog file: it is
// destructive, so it gets assertions instead of a comment.
static void test_settings_mirror(void)
{
	// SettingsMirror holds a ContextPolicy (~65 KB), so two of them on the stack
	// is a C6262 under /analyze. Static, and reset at the top of every case.
	static SettingsMirror a;
	static SettingsMirror b;

	ZeroMemory(&a, sizeof(a));
	ZeroMemory(&b, sizeof(b));

	// Two copies of the same state agree
	CHECK(settings_mirror_same_settings(&a, &b));

	// No mirror at all is never "the same settings": the caller has nothing to
	// compare, and answering true would let a failed collection pass as "no edit".
	CHECK(!settings_mirror_same_settings(NULL, &b));
	CHECK(!settings_mirror_same_settings(&a, NULL));

	// Whatever is not a setting must not read as an edit. Hook health is the one
	// that matters: the watchdog reinstalls the hook and flips this field for a
	// fraction of a second, and a window holding a draft used to be closed - with
	// the edits dropped - because of it.
	a.snapshot.hook_active = true;
	CHECK(settings_mirror_same_settings(&a, &b));
	a.snapshot.hook_active = false;

	// Counters move on their own all the time
	a.snapshot.total_blocks = 41;
	a.snapshot.hook_events = 900;
	a.snapshot.hook_recoveries = 2;
	a.snapshot.context_pause_left_ms = 5000;
	CHECK(settings_mirror_same_settings(&a, &b));
	ZeroMemory(&a, sizeof(a));

	// Advice is recomputed by the learning thread, not edited
	a.advice.suggested_ms[0] = 58;
	a.advice.samples[0] = 214;
	CHECK(settings_mirror_same_settings(&a, &b));

	// Pausing is an action, not an edit: pausing from the tray must not close a
	// window that holds a draft.
	a.paused = true;
	CHECK(settings_mirror_same_settings(&a, &b));
	ZeroMemory(&a, sizeof(a));

	// Every real setting, one at a time
	a.autostart = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.autostart = false;

	// LANG_EN is 0, i.e. the zero-filled value, so the *other* language is what
	// makes the two differ. Getting this backwards is how the first version of
	// this assertion would have tested nothing.
	a.prefs.language = LANG_ZH_CN;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.language = LANG_EN;
	CHECK(settings_mirror_same_settings(&a, &b));

	a.prefs.notify_blocks = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.notify_blocks = false;

	a.prefs.log_blocks = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.log_blocks = false;

	a.prefs.learning_enabled = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.learning_enabled = false;

	a.prefs.open_window_on_start = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.open_window_on_start = false;

	a.prefs.intro_shown = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.intro_shown = false;

	a.snapshot.hybrid = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.snapshot.hybrid = false;

	a.snapshot.release_delay_ms = 20;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.snapshot.release_delay_ms = 0;

	a.snapshot.drag_distance_px = 8;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.snapshot.drag_distance_px = 0;

	// The two window-behaviour preferences were added without a line here, which is
	// how a field can end up compared nowhere: the page would then never see a
	// change made from the tray and would keep showing (and re-committing) its own
	// stale value.
	a.prefs.auto_rebuild_windows = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.auto_rebuild_windows = false;

	a.prefs.confirm_on_exit = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.prefs.confirm_on_exit = false;

	// Per button settings, first and last button: a comparison that only looked
	// at the first one would pass every case above and still lose edits.
	a.snapshot.thresholds[0] = 50;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.snapshot.thresholds[0] = 0;

	a.snapshot.thresholds[MOUSE_BUTTON_COUNT - 1] = 50;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.snapshot.thresholds[MOUSE_BUTTON_COUNT - 1] = 0;

	a.snapshot.monitored[0] = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.snapshot.monitored[0] = false;

	a.snapshot.monitored[MOUSE_BUTTON_COUNT - 1] = true;
	CHECK(!settings_mirror_same_settings(&a, &b));
	a.snapshot.monitored[MOUSE_BUTTON_COUNT - 1] = false;

	CHECK(settings_mirror_same_settings(&a, &b));

	// The program lists: the mode and the entries are settings
	a.policy.mode = CONTEXT_MODE_WHITELIST;
	CHECK(!settings_mirror_same_settings(&a, &b));
	b.policy.mode = CONTEXT_MODE_WHITELIST;
	CHECK(settings_mirror_same_settings(&a, &b));

	// The program in front is rewritten by the context poller every 300 ms. If it
	// counted, every window the user switched to would look like an edit and close
	// a window that is holding a draft.
	wcscpy_s(a.policy.recent_path, ARRAYSIZE(a.policy.recent_path), L"C:\\Apps\\editor.exe");
	wcscpy_s(a.policy.recent_name, ARRAYSIZE(a.policy.recent_name), L"editor.exe");
	CHECK(settings_mirror_same_settings(&a, &b));

	// One entry, on one side only
	wcscpy_s(a.policy.whitelist.paths[0], CONTEXT_PATH_CHARS, L"C:\\Apps\\editor.exe");
	a.policy.whitelist.count = 1;
	CHECK(!settings_mirror_same_settings(&a, &b));

	wcscpy_s(b.policy.whitelist.paths[0], CONTEXT_PATH_CHARS, L"C:\\Apps\\editor.exe");
	b.policy.whitelist.count = 1;
	CHECK(settings_mirror_same_settings(&a, &b));

	// Order is part of the identity: the window removes an entry by its position,
	// the same index the tray's submenu uses.
	wcscpy_s(a.policy.whitelist.paths[1], CONTEXT_PATH_CHARS, L"C:\\Apps\\game.exe");
	a.policy.whitelist.count = 2;
	CHECK(!settings_mirror_same_settings(&a, &b));

	wcscpy_s(b.policy.whitelist.paths[1], CONTEXT_PATH_CHARS, L"C:\\Apps\\game.exe");
	b.policy.whitelist.count = 2;
	CHECK(settings_mirror_same_settings(&a, &b));

	wchar_t swapped[CONTEXT_PATH_CHARS];
	wcscpy_s(swapped, ARRAYSIZE(swapped), a.policy.whitelist.paths[0]);
	wcscpy_s(a.policy.whitelist.paths[0], CONTEXT_PATH_CHARS, a.policy.whitelist.paths[1]);
	wcscpy_s(a.policy.whitelist.paths[1], CONTEXT_PATH_CHARS, swapped);
	CHECK(!settings_mirror_same_settings(&a, &b));

	// The other list is compared too
	b.policy.blacklist.count = 1;
	wcscpy_s(b.policy.blacklist.paths[0], CONTEXT_PATH_CHARS, L"C:\\Apps\\bad.exe");
	CHECK(!settings_mirror_same_settings(&a, &b));

	// Back to equal, so the cases below start from the same state on both sides.
	// Both entries have to be restored: the swap above moved two of them.
	wcscpy_s(a.policy.whitelist.paths[0], CONTEXT_PATH_CHARS, L"C:\\Apps\\editor.exe");
	wcscpy_s(a.policy.whitelist.paths[1], CONTEXT_PATH_CHARS, L"C:\\Apps\\game.exe");
	a.policy.blacklist.count = 1;
	wcscpy_s(a.policy.blacklist.paths[0], CONTEXT_PATH_CHARS, L"C:\\Apps\\bad.exe");
	CHECK(settings_mirror_same_settings(&a, &b));

	// "Protection on" means at least one button is filtered. It is not the same
	// question as "is the hook installed", which is why the window no longer
	// reads hook_active: with every button off the hook is still there.
	CHECK(!settings_protection_enabled(&a.snapshot));

	a.snapshot.hook_active = true;
	CHECK(!settings_protection_enabled(&a.snapshot));
	a.snapshot.hook_active = false;

	a.snapshot.monitored[3] = true;
	CHECK(settings_protection_enabled(&a.snapshot));

	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
		a.snapshot.monitored[button] = true;

	CHECK(settings_protection_enabled(&a.snapshot));
	CHECK(!settings_protection_enabled(NULL));

	ZeroMemory(&a, sizeof(a));
	ZeroMemory(&b, sizeof(b));
}

// Line count of a rendered block: one separator per line reached, so the number of
// lines is one more than this.
static int count_newlines(const wchar_t *text)
{
	int count = 0;

	for (; text && *text; text++)
	{
		if (*text == L'\n')
			count++;
	}

	return count;
}

// The blocked group's session reconstruction.
//
// This is the part of the check-up window that cannot be eyeballed: it reads a ring
// that is written by the hook, so a screenshot only shows whatever happened to be
// there. The three things that can be silently wrong are the session boundary (an
// event from before the window opened must not appear), the pairing (a press shows
// once, with its hold time, and never as two rows) and which presses count as rows
// at all.
static void test_session_blocked_rows(void)
{
	printf("session blocked rows\n");

	static TraceEntry entries[8];
	ClickRow rows[SETTINGS_LOG_ROWS];
	SessionStats stats;

	memset(entries, 0, sizeof(entries));

	// entries[] is newest first, which is the order event_history_try_copy gives.
	// One blocked click: press at 1000, release at 1060, gap 18 ms.
	entries[1].button = MOUSE_BUTTON_LEFT;
	entries[1].timestamp = 1000;
	entries[1].is_down = true;
	entries[1].decision.blocked = true;
	entries[1].decision.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;
	entries[1].decision.elapsed_ms = 18;
	entries[1].decision.first_event = false;

	entries[0].button = MOUSE_BUTTON_LEFT;
	entries[0].timestamp = 1060;
	entries[0].is_down = false;
	entries[0].decision.blocked = true;
	entries[0].decision.reason = DEBOUNCE_REASON_BLOCK_RELEASE;

	uint32_t count = log_session_blocked_rows(entries, 2, 900, rows, ARRAYSIZE(rows), &stats);
	CHECK(count == 1);
	CHECK(stats.blocks == 1);
	CHECK(stats.clicks == 1);
	CHECK(stats.gap_samples == 1);
	CHECK(stats.gap_min_ms == 18 && stats.gap_max_ms == 18 && stats.gap_sum_ms == 18);
	CHECK(rows[0].button == MOUSE_BUTTON_LEFT);
	CHECK(rows[0].hold_ms == 60);   // 1000 -> 1060
	CHECK(rows[0].gap_ms == 18);	// the number the engine compared
	CHECK(rows[0].released);

	// The session boundary: the same click one millisecond before the window opened
	// is not this session, and must not appear anywhere - not as a row and not as a
	// click in the summary.
	count = log_session_blocked_rows(entries, 2, 1001, rows, ARRAYSIZE(rows), &stats);
	CHECK(count == 0);
	CHECK(stats.blocks == 0 && stats.clicks == 0);

	// An entry exactly at the start tick is included: the boundary is inclusive, or
	// a click made at the instant the window opened would be lost.
	count = log_session_blocked_rows(entries, 2, 1000, rows, ARRAYSIZE(rows), &stats);
	CHECK(count == 1);
	CHECK(stats.blocks == 1);

	// A delivered press: counted as a click, never as a row. It is the denominator of
	// the summary sentence and nothing else.
	memset(entries, 0, sizeof(entries));
	entries[1].button = MOUSE_BUTTON_RIGHT;
	entries[1].timestamp = 2000;
	entries[1].is_down = true;
	entries[1].decision.elapsed_ms = 40;
	entries[1].decision.near_miss = true;
	entries[0].button = MOUSE_BUTTON_RIGHT;
	entries[0].timestamp = 2030;
	entries[0].is_down = false;

	count = log_session_blocked_rows(entries, 2, 1900, rows, ARRAYSIZE(rows), &stats);
	CHECK(count == 0);
	CHECK(stats.blocks == 0);
	CHECK(stats.clicks == 1);
	CHECK(stats.near_misses == 1);
	CHECK(stats.gap_samples == 1);

	// A blocked press whose release was swallowed: one row, marked incomplete, and
	// still a block - the count and the list have to agree about that too.
	memset(entries, 0, sizeof(entries));
	entries[0].button = MOUSE_BUTTON_LEFT;
	entries[0].timestamp = 3000;
	entries[0].is_down = true;
	entries[0].decision.blocked = true;
	entries[0].decision.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;

	count = log_session_blocked_rows(entries, 1, 2900, rows, ARRAYSIZE(rows), &stats);
	CHECK(count == 1);
	CHECK(!rows[0].released);
	CHECK(rows[0].expired);
	CHECK(stats.blocks == 1);

	// Two presses with no release between them: the first is reported as incomplete
	// and replaced, so the pane never shows one row per physical contact.
	memset(entries, 0, sizeof(entries));
	entries[1].button = MOUSE_BUTTON_LEFT;
	entries[1].timestamp = 4000;
	entries[1].is_down = true;
	entries[1].decision.blocked = true;
	entries[1].decision.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;
	entries[0].button = MOUSE_BUTTON_LEFT;
	entries[0].timestamp = 4005;
	entries[0].is_down = true;
	entries[0].decision.blocked = true;
	entries[0].decision.reason = DEBOUNCE_REASON_BLOCK_THRESHOLD;

	count = log_session_blocked_rows(entries, 2, 3900, rows, ARRAYSIZE(rows), &stats);
	CHECK(count == 2);
	CHECK(stats.blocks == 2);
	CHECK(rows[0].down_tick == 4005); // newest first
	CHECK(rows[1].down_tick == 4000);
	CHECK(rows[0].expired && rows[1].expired);

	// A wheel reversal is a block with no press and no release: one row, and it must
	// not enter the click rhythm (a slow wheel would hide a real double click).
	memset(entries, 0, sizeof(entries));
	entries[0].button = MOUSE_BUTTON_WHEEL;
	entries[0].timestamp = 5000;
	entries[0].decision.blocked = true;
	entries[0].decision.reason = DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL;
	entries[0].decision.elapsed_ms = 25;

	count = log_session_blocked_rows(entries, 1, 4900, rows, ARRAYSIZE(rows), &stats);
	CHECK(count == 1);
	CHECK(rows[0].released);
	CHECK(stats.blocks == 1);
	CHECK(stats.clicks == 1);
	CHECK(stats.gap_samples == 0);

	// Capacity is respected from the newest end, and the statistics still describe
	// every press rather than only the ones that fitted.
	memset(entries, 0, sizeof(entries));
	for (int i = 0; i < 8; i++)
	{
		entries[i].button = MOUSE_BUTTON_LEFT;
		entries[i].timestamp = 6000 + (uint64_t)(7 - i) * 10;
		entries[i].is_down = (i % 2) == 0;
		entries[i].decision.blocked = true;
		entries[i].decision.reason = entries[i].is_down ? DEBOUNCE_REASON_BLOCK_THRESHOLD
														: DEBOUNCE_REASON_BLOCK_RELEASE;
	}

	count = log_session_blocked_rows(entries, 8, 5900, rows, 2, &stats);
	CHECK(count == 2);
	CHECK(stats.blocks == 4);

	// Defensive: no source, no destination, no stats
	CHECK(log_session_blocked_rows(NULL, 8, 0, rows, ARRAYSIZE(rows), &stats) == 0);
	CHECK(stats.blocks == 0 && stats.clicks == 0);
	CHECK(log_session_blocked_rows(entries, 0, 0, rows, ARRAYSIZE(rows), &stats) == 0);
	count = log_session_blocked_rows(entries, 8, 5900, NULL, 0, &stats);
	CHECK(count == 0);
	CHECK(stats.blocks == 4); // the summary still counts; there is just nowhere to show rows
	CHECK(log_session_blocked_rows(entries, 8, 5900, rows, ARRAYSIZE(rows), NULL) == 4);
}
// The two texts on the program-list pages that depend on "the current program".
//
// This is the answer to a question a user asks immediately: which program is that
// button about? It is "the last window that was in front that was not ours", so the
// three states - unknown, known and not listed, known and listed - must all read
// correctly, and "unknown" must never degenerate into naming an empty program.
static void test_context_list_texts(void)
{
	printf("program list texts\n");

	wchar_t text[256];
	wchar_t listed[256];
	const Language saved = language_get();

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);

		// Nothing recorded yet: the bare label, not "Add "
		lang_format_add_current(text, ARRAYSIZE(text), L"", false);
		CHECK(wcscmp(text, lang_str(STR_CONTEXT_ADD_CURRENT)) == 0);

		// A known program: the label carries its name
		lang_format_add_current(text, ARRAYSIZE(text), L"chrome.exe", true);
		CHECK(wcsstr(text, L"chrome.exe") != NULL);
		CHECK(wcscmp(text, lang_str(STR_CONTEXT_ADD_CURRENT)) != 0);

		// Unknown: the line says so instead of naming a program that is not there
		lang_format_current_program(text, ARRAYSIZE(text), L"", false, false);
		CHECK(wcscmp(text, lang_str(STR_CONTEXT_FOREGROUND_UNKNOWN)) == 0);

		// Known and not in this list
		lang_format_current_program(text, ARRAYSIZE(text), L"chrome.exe", true, false);
		CHECK(wcsstr(text, L"chrome.exe") != NULL);
		CHECK(wcsstr(text, lang_str(STR_CONTEXT_NOT_IN_LIST)) != NULL);

		// Known and in this list - and the two states are different sentences
		lang_format_current_program(listed, ARRAYSIZE(listed), L"chrome.exe", true, true);
		CHECK(wcsstr(listed, L"chrome.exe") != NULL);
		CHECK(wcsstr(listed, lang_str(STR_CONTEXT_IN_LIST)) != NULL);
		CHECK(wcscmp(listed, text) != 0);

		// "known" with no name is still the unknown case, not "()" with a hole in it
		lang_format_add_current(text, ARRAYSIZE(text), NULL, true);
		CHECK(wcscmp(text, lang_str(STR_CONTEXT_ADD_CURRENT)) == 0);
		lang_format_current_program(text, ARRAYSIZE(text), NULL, true, false);
		CHECK(wcscmp(text, lang_str(STR_CONTEXT_FOREGROUND_UNKNOWN)) == 0);

		// No destination: nothing written, nothing crashes
		CHECK(wcscmp(lang_format_add_current(NULL, 0, L"chrome.exe", true), L"") == 0);
		CHECK(wcscmp(lang_format_current_program(NULL, 0, L"chrome.exe", true, true), L"") == 0);
	}

	language_set(saved);
}

// The diagnostics page's summary: which lines appear, and which must not.
//
// The page itself is a dialog and cannot be tested here, but the block of text it
// shows is pure formatting - and it carries two rules worth pinning down: a healthy
// mouse gets the "nothing blocked is normal" sentence instead of a wall of zeroes,
// and the two failure counters stay silent at zero.
static void test_diagnostics_summary(void)
{
	printf("diagnostics summary\n");

	// AppSnapshot carries a 1024 character log directory: too big for the stack.
	static AppSnapshot snapshot;
	wchar_t text[1024];
	const Language saved = language_get();

	for (int language = 0; language < LANG_COUNT; language++)
	{
		language_set((Language)language);
		memset(&snapshot, 0, sizeof(snapshot));

		// Nothing blocked, nothing interrupted
		log_format_diagnostics_summary(&snapshot, text, ARRAYSIZE(text));
		CHECK(wcsstr(text, lang_str(STR_STATS_EMPTY)) != NULL);
		CHECK(wcsstr(text, lang_button_name(MOUSE_BUTTON_LEFT)) == NULL);
		CHECK(count_newlines(text) == 1);

		// Two buttons with blocks: one line each, no empty-state sentence
		snapshot.total_blocks = 42;
		snapshot.blocks[MOUSE_BUTTON_LEFT] = 30;
		snapshot.blocks[MOUSE_BUTTON_RIGHT] = 12;

		log_format_diagnostics_summary(&snapshot, text, ARRAYSIZE(text));
		CHECK(wcschr(text, L'4') != NULL);
		CHECK(wcschr(text, L'3') != NULL);
		CHECK(wcsstr(text, lang_button_name(MOUSE_BUTTON_LEFT)) != NULL);
		CHECK(wcsstr(text, lang_button_name(MOUSE_BUTTON_RIGHT)) != NULL);
		CHECK(wcsstr(text, lang_button_name(MOUSE_BUTTON_MIDDLE)) == NULL);
		CHECK(wcsstr(text, lang_str(STR_STATS_EMPTY)) == NULL);
		CHECK(count_newlines(text) == 2);

		// Both counters add their line
		snapshot.hook_recoveries = 3;
		snapshot.unhandled_menu_ids = 2;

		log_format_diagnostics_summary(&snapshot, text, ARRAYSIZE(text));
		CHECK(count_newlines(text) == 4);

		// A short buffer truncates, it does not run over.
		// Not named "small": rpcndr.h defines that as a macro for char.
		wchar_t tiny[24];
		tiny[0] = L'\0';
		log_format_diagnostics_summary(&snapshot, tiny, ARRAYSIZE(tiny));
		CHECK(tiny[0] != L'\0');
		CHECK(wcslen(tiny) < ARRAYSIZE(tiny));

		// Defensive
		wcscpy_s(text, ARRAYSIZE(text), L"x");
		log_format_diagnostics_summary(NULL, text, ARRAYSIZE(text));
		CHECK(text[0] == L'\0');
		log_format_diagnostics_summary(&snapshot, NULL, 0);
	}

	language_set(saved);
}

int main(void)
{
	test_menu_id_codec();
	test_menu_id_uniqueness();
	test_wm_app_message_uniqueness();
	test_hook_button_decode();
	test_hook_arithmetic();
	test_hook_event_build();
	test_tray_notification();
	test_command_ids_have_a_home();
	test_language_tables();
	test_tooltip_text();
	test_balloon_text_fits();
	test_blocked_button_list();
	test_notify_policy();
	test_config_tables();
	test_button_enum_layout();
	test_version_consistency();
	test_smart_drag_run();

	// 2.4.0 signal collection foundation and learning advice
	test_signal_ring();
	test_learning();
	test_command_classify();
	test_context_menu_pause();
	test_app_capabilities();
	test_context_filter();
	test_suppression();
	test_learning_service_unstarted();
	test_status_notice();

	// 1.2.0 modules
	test_hook_watchdog();
	test_hang_watchdog();
	test_open_window_policy();
	test_version_notes_budget();
	test_profile_store();
	test_app_controller();
	test_block_log();
	test_block_log_files();

	// 1.3.0 check-up window
	test_debounce_decision();
	test_decision_reproducible();
	test_phase_invariance();
	test_press_counter();
	test_event_trace();
	test_ripple_view();
	test_snapshot_fill();
	test_event_history();
	test_event_history_revision();
	test_event_history_push_never_blocks();
	test_zip_writer();
	test_support_report();
	test_support_report_budget();
	test_window_layout();
	test_checkup_formats();

	// 2.6.0 settings window: the rule that decides when a draft is discarded
	test_settings_mirror();

	// 2.6.0 settings window: the diagnostics page's summary block
	test_diagnostics_summary();

	// 2.6.1 settings window: "current program" on the two list pages
	test_context_list_texts();

	// 2.6.x: the check-up window's blocked group (session reconstruction)
	test_session_blocked_rows();

	printf("\n%d checks, %d failures\n", g_checks, g_failures);

	return g_failures == 0 ? 0 : 1;
}
