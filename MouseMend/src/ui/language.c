#include "language.h"
#include "../../version.h"
#include <windows.h>
#include <strsafe.h>

// Buffer used by the formatting helpers below. Generous enough for a longer
// localized unit ("milliseconds") plus a 3 digit value, so a translation can
// never silently truncate a menu label.
#define LANG_FORMAT_BUFFER_SIZE 48

// English strings
static const wchar_t *const STRINGS_EN[STR_COUNT] = {
	[STR_APP_NAME] = L"MouseMend",
	[STR_STATS_FMT] = L"Blocked %I32u false clicks",
	[STR_BLOCKED_BUTTON_FMT] = L"%s: %I32u",
	[STR_STATUS_FMT] = L"Current status: %s",
	[STR_ENABLE] = L"Protect this button",
	[STR_ENABLE_ALL] = L"Turn protection on",
	[STR_DISABLE_ALL] = L"Turn protection off",
	[STR_SMART_DRAG] = L"Smart Drag Protection",
	[STR_AUTOSTART] = L"Start with Windows",
	[STR_OPEN_ON_START] = L"Open the window at start-up",
	[STR_RESET_STATS] = L"Clear blocked count",
	[STR_PRESETS] = L"Presets",
	[STR_PRESET_DEFAULT_FMT] = L"Default (%s)",
	[STR_PRESET_OFFICE_FMT] = L"Office (%s)",
	[STR_PRESET_STRICT_FMT] = L"Gaming (%s)",
	[STR_BUTTON_TITLE_FMT] = L"%s (%s)",
	[STR_ADVANCED] = L"Advanced",
	[STR_RELEASE_DELAY] = L"Release Delay",
	[STR_TUNING_OFF] = L"Off",
	[STR_DRAG_DISTANCE] = L"Drag Distance",
	[STR_NOTIFY_BLOCKS] = L"Show a balloon when a click is blocked",
	[STR_NOTIFY_ON_TITLE_FMT] = L"MouseMend %s",
	[STR_NOTIFY_ON_TEXT_FMT] = L"Sample. Notifications are on: when a false click is blocked you get a balloon like this one, at most once every %d seconds. Fixes double clicks, wheel jumps and dropped drags.",
	[STR_NOTIFY_BLOCKED_FMT] = L"%I32u more blocked since the last notice (top button this session: %s)",
	[STR_LOG_BLOCKS] = L"Save blocked clicks to a file",
	[STR_OPEN_LOG_FOLDER] = L"Open blocked clicks folder",
	[STR_OPEN_SETTINGS] = L"Check-up...",
	[STR_SETTINGS_TITLE] = L"MouseMend v%s \u2014 Mouse Check-up Repair Tool",
	[STR_GROUP_STATS] = L"Blocked this session",
	[STR_GROUP_TEST] = L"Click test",
	[STR_STATUS_OK] = L"Protection is on - your mouse is being watched",
	[STR_STATUS_BAD] = L"Protection is NOT running - please restart MouseMend",
	[STR_STATUS_RECOVERED_FMT] = L"%s (Windows paused it %u times, already restored)",
	[STR_TEST_HINT] = L"Click in this box a few times\nOne click is one row: gap is release to press",
	[STR_STATS_EMPTY] = L"Nothing blocked yet - which is normal for a mouse that does not double click.",
	[STR_CLOSE] = L"Close",
	[STR_HOOK_RECOVERED] = L"Windows briefly paused the protection a moment ago. It is running again - only a few seconds were affected.",
	[STR_LOG_DIR_UNAVAILABLE] = L"The folder where MouseMend lives is read-only, so blocked clicks cannot be saved there. Move MouseMend to another folder (for example D:\\ or your desktop) and try again.",
	[STR_RESTORE_DEFAULTS] = L"Restore Defaults",
	[STR_CONFIRM_RESTORE] = L"Reset thresholds, switches, lists and learning to defaults? This cannot be undone.",
	[STR_MS_FMT] = L"%d ms",
	[STR_PX_FMT] = L"%d px",
	[STR_LANGUAGE] = L"Language",
	[STR_MENU_CUSTOM] = L"Custom...",
	[STR_ABOUT] = L"About MouseMend",
	[STR_MENU_ABOUT_FMT] = L"About MouseMend %s...",
	[STR_EXIT] = L"Exit",
	[STR_TOOLTIP_ON] = L"Protection enabled",
	[STR_TOOLTIP_PARTIAL] = L"Partial protection",
	[STR_TOOLTIP_OFF] = L"Protection disabled",
	[STR_TOOLTIP_SUMMARY_FMT] = L"%s - %s",
	[STR_TOOLTIP_BLOCKED_FMT] = L"%I32u false clicks blocked",
	[STR_TOOLTIP_NO_BLOCKS] = L"nothing blocked yet",
	[STR_STATUS_UNAVAILABLE] = L"Not active (please restart MouseMend)",
	[STR_SAVE_FAILED] = L"Settings could not be saved and will reset when MouseMend closes.",
	[STR_SET_THRESHOLD_TITLE] = L"Set Blocking Time",
	[STR_THRESHOLD_PROMPT_FMT] = L"Enter the blocking time for %s (%d to %d ms):",
	[STR_INVALID_INPUT_FMT] = L"Out of range. Please enter a whole number between %d and %d.",
	[STR_OK] = L"OK",
	[STR_CANCEL] = L"Cancel",
	[STR_ERR_LOGGER] = L"MouseMend could not start. Please restart your computer and try again.",
	[STR_ERR_MUTEX_FMT] = L"MouseMend could not start. Error code: %lu",
	[STR_ERR_ALREADY_RUNNING] = L"MouseMend is already running. Look for its icon in the ^ area next to the clock.",
	[STR_ERR_WINDOW_CLASS_FMT] = L"MouseMend could not start. Error code: %lu",
	[STR_ERR_CREATE_WINDOW_FMT] = L"MouseMend could not start. Error code: %lu",
	[STR_ERR_UNEXPECTED_FMT] = L"MouseMend stopped unexpectedly. Error code: %lu",
	[STR_ERR_AUTOSTART_FMT] = L"The startup setting could not be changed. Error code: %lu",

	// Check-up window
	[STR_GROUP_LOG] = L"Click log",
	[STR_GROUP_LIVE] = L"Live log",
	[STR_LIVE_SECTION_FMT] = L"—— %s ——",
	[STR_LIVE_UNKNOWN] = L"unknown",
	[STR_FILTER_ALL] = L"All",
	[STR_ALWAYS_ON_TOP] = L"Always on top",
	[STR_EGG_HINT] = L"Right-click here",
	[STR_SETTINGS_BUTTON] = L"Settings",
	[STR_LOG_COL_TIME] = L"Time",
	[STR_LOG_COL_BUTTON] = L"Button",
	[STR_LOG_COL_GAP] = L"Gap ms",
	[STR_LOG_COL_HOLD] = L"Hold ms",
	[STR_LOG_COL_VERDICT] = L"Verdict",
	[STR_LOG_TIME_FMT] = L"%02u:%02u:%02u",
	[STR_EVIDENCE_TIME_FMT] = L"%02u:%02u:%02u.%03u",
	[STR_LOG_GAP_NONE] = L"-",
	[STR_VERDICT_PASS] = L"passed",
	[STR_VERDICT_BLOCK_FAST] = L"too fast",
	[STR_VERDICT_BLOCK_DEFER] = L"drag",
	[STR_VERDICT_BLOCK_RELEASE] = L"swallow",
	[STR_VERDICT_BLOCK_REVERSE] = L"reverse",
	[STR_VERDICT_DEFER_RELEASE] = L"hold",
	[STR_VERDICT_IGNORE_INJECTED] = L"simulated",
	[STR_VERDICT_IGNORE_UNMONITORED] = L"unprotected",
	[STR_VERDICT_IGNORE_WHEEL_ZERO] = L"no scroll",
	[STR_CLEAR] = L"Clear view",
	[STR_LOG_DIR_BUTTON] = L"Block log",
	[STR_TIP_CLEAR] = L"Empties this window only. The files in the log folder are kept.",
	[STR_TIP_LOG_DIR] = L"Blocked clicks only, and only while \"Save blocked clicks to a file\" is on in the tray menu (Advanced).",
	[STR_STATS_SUMMARY_FMT] = L"%I32u blocked - %I32u clicks - gap %I32u-%I32u avg %I32u",
	[STR_STATS_CLICKS_FMT] = L"%I32u blocked - %I32u clicks",
	[STR_GROUP_STATS_NEAR_FMT] = L"This window (%I32u near miss)",
	[STR_BLOCKED_NONE] = L"Nothing blocked yet - good news",
	[STR_EVIDENCE_HEADER] = L"--- suspected false clicks ---",
	[STR_EVIDENCE_NONE] = L"No suspicious click so far.",
	[STR_EVIDENCE_FMT] = L"%s: %I32u in total, previous %s, latest %s, gap %s, limit %s",
	[STR_EVIDENCE_ENGINE_FMT] = L" (engine judged by %I32u ms)",

	[STR_ABOUT_VERSION_FMT] = L"Version %s",
	[STR_ABOUT_DESC] = L"Fixes a worn mouse switch in software: a contact that bounces no longer turns one click into two, and a wheel that flips direction within the threshold no longer scrolls back. Nothing is installed and nothing is collected. It reads and filters input that has already happened - it never creates input of its own, apart from releasing a button it held back.",
	[STR_ABOUT_FEATURES] =
		L"What it does\n"
		L"  - Blocks the second half of a bounce, so one click stays one click\n"
		L"  - Ignores a wheel that reverses direction within the threshold\n"
		L"  - Holds a release back briefly when a press turned into a drag\n"
		L"  - Works on 7 buttons, each with its own threshold\n"
		L"  - Repairs itself if Windows drops the hook\n"
		L"\n"
		L"What it never does\n"
		L"  - No driver, no Windows service, no network access, no telemetry\n"
		L"  - No accessibility changes and no input outside the mouse buttons\n"
		L"  - The check-up window is read-only: it cannot change your settings",
	[STR_ABOUT_LIMITS] =
		L"Where the limits are\n"
		L"  - A suppressed click is gone: the system never sees it\n"
		L"  - A drag shorter than the hold time is not protected\n"
		L"  - Games that hide raw input may bypass the hook entirely",
	[STR_ABOUT_CLOSE_BUTTON] = L"Close",

	[STR_FILTER_HINT] = L"Clear All first, then pick one button on the right",
	[STR_TIP_FILTER_ALL] = L"Show every button. The five choices on the right stay disabled until this is cleared.",
	[STR_TIP_FILTER_LEFT] = L"Log the left button only.",
	[STR_TIP_FILTER_MIDDLE] = L"Log the middle button and its wheel only.",
	[STR_TIP_FILTER_RIGHT] = L"Log the right button only.",
	[STR_TIP_FILTER_X1] = L"Log the first side button only.",
	[STR_TIP_FILTER_X2] = L"Log the second side button only.",

	[STR_TRAY_BALLOON_TITLE] = L"Sent to the tray",
	[STR_TRAY_BALLOON_TEXT] = L"MouseMend keeps protecting your mouse in the background. Double-click the tray icon to open this window again.",
	[STR_SETTINGS_UNAVAILABLE] = L"The check-up window could not be opened. Right-click the tray icon and pick it from the menu; if that fails too, restart the program.",

	[STR_EXPORT_SUPPORT] = L"Export diagnostics...",
	[STR_EXPORT_SUPPORT_DONE_FMT] = L"Diagnostics saved to:\n%s\n\nSend this file to the author.",
	[STR_EXPORT_SUPPORT_FAILED] = L"Could not write the file: no folder was writable. Move MouseMend somewhere else (for example D:\\ or your desktop) and try again.",
	[STR_CRASH_REPORT_FOUND_FMT] = L"The program closed unexpectedly last time.\nA report was saved to:\n%s\n\nPlease send it to the author.",
	[STR_HANG_REPORT_FOUND_FMT] = L"The program stopped responding last time and had to be signed out.\nA report was saved to:\n%s\n\nPlease send it to the author.",
	[STR_INJECTION_FAILED] = L"A release could not be delivered to the focused window: it most likely runs as administrator. The mouse is fine - if a drag still clings to the pointer, click once and it lets go.",

	[STR_VERDICT_HELP_NAME] = L"Verdicts",
	[STR_VERDICT_HELP_TITLE] = L"The verdict column is the engine's conclusion about each mouse event.",
	[STR_VERDICT_HELP_TEXT] =
		L"Every value it can show:\n"
		L"\n"
		L"Pass\n"
		L"  A normal click, handed to the system untouched.\n"
		L"\n"
		L"Pass + release\n"
		L"  A release was being held back in front of it. That release goes out\n"
		L"  first, then the click passes as usual. To you it is one normal click.\n"
		L"\n"
		L"Simulated\n"
		L"  The event came from another program - a macro, a remote desktop\n"
		L"  session, an input method - not from your mouse. It is passed straight\n"
		L"  through on purpose: filtering injected input would fight those tools.\n"
		L"\n"
		L"Release held\n"
		L"  The end of a drag. The release is held back for a few tens of\n"
		L"  milliseconds so switch bounce cannot interrupt the drag, then it is\n"
		L"  delivered automatically.\n"
		L"\n"
		L"Blocked: too fast\n"
		L"  Too close to the previous event. Treated as the second half of a\n"
		L"  bounce and dropped.\n"
		L"\n"
		L"Blocked: drag\n"
		L"  A release was still being held back, so this press was taken for\n"
		L"  bounce.\n"
		L"\n"
		L"Blocked: release\n"
		L"  This release belonged to a click that was already blocked.\n"
		L"\n"
		L"Blocked: reverse\n"
		L"  The wheel reversed within the threshold. Taken for a bounce, ignored.\n"
		L"\n"
		L"Not protected\n"
		L"  This button is not monitored. The event passed through untouched.\n"
		L"\n"
		L"No scroll\n"
		L"  The wheel reported a zero delta, which means nothing. Ignored.",

	[STR_VERSION_NOTES] = L"Versions",
	[STR_VERSION_NOTES_TITLE] = L"What each release fixed.",

	// 发版时这里必须同步。version.h 改了而这段没改，exe 的「版本说明」里就会少
	// 一个版本，而单测只校验 version.h 内部自洽，不会发现这个问题。
	// （2026-11-27 发 2.4.2 时确实漏过，靠读 publish-runbook 才发现。）
	//
	// 行数上限（用户定的规矩）：**大版本 x.y.0 最多 5 行，小版本 x.y.z 最多 3 行**。
	// 理由不是排版好看：这个列表在主窗体里是一个只读文本框，用户是站着扫一眼，不是
	// 坐下来读。写满十行的版本等于没写。
	// 这条规矩由 test_version_notes_budget 守着，超了会红——所以别再手数。
	//
	// 写什么：用户能感觉到的结果，一个版本一条；内部重构、注释、测试数量不算。
	[STR_VERSION_NOTES_TEXT] = L"Only published versions are listed, newest first.\n"
		L"\n"
		L"2.9.2  The click log says why: the interval the verdict compared, the reason,\n"
		L"       and whether the previous press was a bounce. Files older than 30 days go.\n"
		L"\n"
		L"2.9.1  Quitting asks first instead of closing at once. A General option\n"
		L"       controls it, and the question says where: Settings - General.\n"
		L"\n"
		L"2.9.0  Thresholds now mean what they say: 40, 50 and 60 ms block different\n"
		L"       gaps, and the wheel's three settings differ too. A bounce near the line\n"
		L"       is judged on the real interval, not on where it fell on a 16 ms clock.\n"
		L"       Learning advice now offers times the filter can apply; old samples are\n"
		L"       kept aside and counting starts fresh.\n"
		L"\n"
		L"2.8.2  The learning page is a table now, not a chart: same numbers, in words.\n"
		L"       A full click history no longer drops the settings and health rows from\n"
		L"       the report. Two shutdown and locking faults were fixed.\n"
		L"\n"
		L"2.8.0  A display scale change rebuilds the window in place; a General option\n"
		L"       can ask first. Tray icon keeps working after scaling, the status bar and\n"
		L"       log text follow the scale, and Restore Defaults is readable again.\n"
		L"       The program lists and the learning chart fill their pages instead of\n"
		L"       leaving a gap.\n"
		L"\n"
		L"2.7.0  A settings window: everything the tray does, with buttons and feel, the\n"
		L"       program lists, self-learning with its histogram, and diagnostics.\n"
		L"       Fixed: a page could hide under the tab strip and the window looked washed out.\n"
		L"       Fixed: the protection box read on while every button was off.\n"
		L"       Crisp at 125 and 150 percent display scaling, not a stretched bitmap.\n"
		L"\n"
		L"2.5.2  Fixed: two presses in a row could slip past the filter.\n"
		L"       Fixed: a crash dump kept next to the log was never announced.\n"
		L"       Self-learning no longer forgets when the switch or an adoption happens.\n"
		L"\n"
		L"2.5.1  Self-learning survives a restart.\n"
		L"       A fast double click is no longer taken for chatter.\n"
		L"       Fixed: Windows 7 exited on wake from sleep. The blocked log names the program.\n"
		L"\n"
		L"2.5.0  Check-up window rebuilt: status lights open on click, the log filters by\n"
		L"       button, the self check pane is a live log with program names, filtering can\n"
		L"       be paused, and the window can stay on top.\n"
		L"       Fixed: the verdict said protected while filtering was paused.\n"
		L"\n"
		L"2.4.2  A status bar: is the program in front filtered, plus short notices.\n"
		L"       Fixed: duplicate rule names, and a stale verdict for unknown programs.\n"
		L"\n"
		L"2.4.1  Five square status lights, one per module, opened on hover.\n"
		L"       Fixed: a suggestion could eat a double click; rules were lost on restart.\n"
		L"\n"
		L"2.4.0  Self-learning with per button suggestions; whitelist and blacklist mode;\n"
		L"       one click to exclude the program you were just in.\n"
		L"       Fixed: the file dialog opened behind the window; adopting with no advice.\n"
		L"\n"
		L"2.3.0  Fixed the button sticking to the pointer: no replayed press, no lost\n"
		L"       release, and Release Delay off by default.\n"
		L"\n"
		L"2.2.2  Fixed the button feeling stuck: a release is held back only for a real\n"
		L"       drag, for 20 ms instead of 50.\n"
		L"\n"
		L"2.2.1  Smoother click ring: 60 fps, thinning, fading to the background colour.\n"
		L"\n"
		L"2.2.0  Two help panels: what each verdict means, and this list.\n"
		L"\n"
		L"2.1.4  A release Windows refuses is counted, reported, and announced once.\n"
		L"\n"
		L"2.1.3  Fixed a freeze: input is no longer injected from inside the mouse hook.\n"
		L"\n"
		L"2.1.2  Fixed a crash in the evidence line.\n"
		L"\n"
		L"2.0.0  First public build: double clicks, wheel bounce, broken drags.\n"
		L"2.1.0 and 2.1.1 were internal builds and never published.",

	[STR_HELP_CLOSE] = L"Close",
	[STR_LEARNING] = L"Self-learning thresholds",
	[STR_ADOPT_LEARNING] = L"Adopt all learning suggestions",
	// No duration in the label: this is the submenu title now, and the durations
	// are the entries under it.
	[STR_PAUSE_CONTEXT] = L"Pause filtering",
	[STR_RESUME_CONTEXT] = L"Resume filtering (paused)",
	[STR_PAUSE_5] = L"5 minutes",
	[STR_PAUSE_10] = L"10 minutes",
	[STR_PAUSE_30] = L"30 minutes",
	[STR_PAUSE_CUSTOM] = L"Custom...",
	[STR_PAUSE_PROMPT_FMT] = L"Pause filtering for %d to %d minutes:",

	[STR_WHITELIST_MODE] = L"Whitelist mode",
	[STR_BLACKLIST_MODE] = L"Blacklist mode",
	[STR_CONTEXT_MODE_ALL_WHITE] = L"Off - whitelist inactive",
	[STR_CONTEXT_MODE_ALL_BLACK] = L"Off - blacklist inactive",
	[STR_CONTEXT_MODE_WHITELIST] = L"Filter only these programs",
	[STR_CONTEXT_MODE_BLACKLIST] = L"Do not filter these programs",
	[STR_CONTEXT_ADD] = L"Add program...",
	[STR_CONTEXT_EXCLUDE_FMT] = L"Don't filter %s",
	[STR_CONTEXT_ONLY_FMT] = L"Filter only %s",
	[STR_CONTEXT_EMPTY] = L"No programs added",
	[STR_CONTEXT_WHITE_EMPTY_WARN] = L"Empty: no program is protected",
	[STR_CONTEXT_LEGACY_FMT] = L"%s (legacy rule)",
	[STR_CONTEXT_MIGRATED_FMT] = L"%u rule(s) migrated from an older version",
	[STR_CONTEXT_DELAY] = L"Takes effect immediately",
	[STR_CONTEXT_ADD_TITLE] = L"Select the program to add",
	[STR_CONTEXT_ADDED_FMT] = L"%s added to the %s.",
	[STR_CONTEXT_ERR_SELF] = L"MouseMend itself cannot be added.",
	[STR_CONTEXT_ERR_DUP] = L"That program is already on this list.",
	[STR_CONTEXT_ERR_OTHER] = L"That program is on the other list. Remove it there first.",
	[STR_CONTEXT_ERR_FULL] = L"The list is full (16 programs).",
	[STR_CONTEXT_ERR_INVALID] = L"This file cannot be added.",
	[STR_CONTEXT_ERR_RESERVED] = L"%s is a Windows system process. It never owns a foreground window, so this rule would do nothing.",
	[STR_CONTEXT_WARN_SHELL] = L"%s hosts the desktop, the taskbar or UWP apps.\n\nOne rule here covers that whole surface. Add it anyway?",
	[STR_CONFIRM_EMPTY_WHITELIST] =
		L"The whitelist is empty.\n\n"
		L"Switching to \"only these programs\" means every program is let through, "
		L"which turns filtering off entirely.\n\n"
		L"Switch anyway?",
	[STR_CONTEXT_REMOVE_FMT] = L"Remove this program?\n\n%s",
	[STR_CONTEXT_DISABLED_SUFFIX] = L" (inactive)",
	[STR_WHITELIST_NAME] = L"whitelist",
	[STR_BLACKLIST_NAME] = L"blacklist",
	[STR_LEARNING_ENABLE] = L"Enable self-learning",
	[STR_LEARNING_OFF_HINT] = L"Turn it on to start sampling",
	[STR_LEARNING_ROW_PENDING_FMT] = L"%s  —  %u",
	[STR_LEARNING_KEY_FMT] = L"%s  %u->%u  %u",
	[STR_CAP_HOOK] = L"Hook",
	[STR_CAP_LEARNING] = L"Learn",
	[STR_CAP_CONTEXT] = L"List",
	[STR_CAP_LOG] = L"Log",
	[STR_CAP_STATE_OK] = L"working",
	[STR_CAP_STATE_UNKNOWN] = L"no data",
	[STR_CAP_STATE_STALLED] = L"stopped",
	[STR_CAP_STATE_DISABLED] = L"off",
	[STR_CAP_LABEL_FMT] = L"%s %s",
	[STR_STATUS_STRIP_OK] = L"Mouse protection on",
	[STR_STATUS_STRIP_BAD] = L"Protection problem",
	[STR_STATUS_STRIP_PAUSED_FMT] = L"Paused - %d:%02d left",
	[STR_STRIP_TIP_EXPAND] = L"Click to expand",
	[STR_STRIP_TIP_COLLAPSE] = L"Click to collapse",
	[STR_STATUS_SHORT_STRIP] = L"P",
	[STR_CAP_SHORT_HOOK] = L"H",
	[STR_CAP_SHORT_LEARNING] = L"L",
	[STR_CAP_SHORT_CONTEXT] = L"R",
	[STR_CAP_SHORT_LOG] = L"G",
	[STR_SB_CONTEXT_NONE] = L"Waiting for a program",
	[STR_SB_CONTEXT_OURS] = L"This window",
	[STR_SB_CONTEXT_EXEMPT_FMT] = L"Exempt: %s",
	[STR_SB_CONTEXT_BLOCKED_FMT] = L"Blocking: %s",
	[STR_SB_HOOK_RECOVERED] = L"Mouse hook restored",
	[STR_SB_SAVE_FAILED] = L"Settings could not be saved and will be lost on restart",
	[STR_SB_ADVICE_FMT] = L"%u threshold suggestion(s) waiting in the tray menu",
	[STR_LEARNING_APPLIED_FMT] = L"Learning applied: %s",

	// Settings window (2.6.0)
	[STR_SETTINGS_WINDOW_TITLE] = L"MouseMend settings",
	[STR_SETTINGS_TAB_GENERAL] = L"General",
	[STR_SETTINGS_ABOUT] = L"About",
	[STR_SETTINGS_ENABLE] = L"Protect the mouse",
	[STR_SETTINGS_PAUSE] = L"Pause",
	[STR_SETTINGS_PAUSE_PAUSED] = L"Pause (paused now)",
	[STR_SETTINGS_PAUSE_OFF] = L"Do not pause",
	[STR_SETTINGS_PAUSE_5] = L"Pause for 5 minutes",
	[STR_SETTINGS_PAUSE_10] = L"Pause for 10 minutes",
	[STR_SETTINGS_PAUSE_30] = L"Pause for 30 minutes",
	[STR_SETTINGS_LANGUAGE] = L"Language",
	[STR_SETTINGS_AUTOSTART] = L"Start with Windows",
	[STR_SETTINGS_OPEN_ON_START] = L"Open this window at start-up",
	[STR_SETTINGS_NOTIFY] = L"Say something when a click is blocked",
	[STR_SETTINGS_LOG] = L"Save blocked clicks to a file",
	[STR_SETTINGS_AUTO_REBUILD] = L"Rebuild the window when the display scale changes",
	[STR_SETTINGS_CONFIRM_EXIT] = L"Ask before quitting (do not close at once)",
	[STR_SETTINGS_OPEN_LOG] = L"Open folder",
	[STR_SETTINGS_OK] = L"OK",
	[STR_SETTINGS_CANCEL] = L"Cancel",
	[STR_SETTINGS_IMMEDIATE] = L"(applies at once)",
	[STR_SETTINGS_STATUS_CLEAN] = L"No unsaved changes",
	[STR_SETTINGS_STATUS_DIRTY_FMT] = L"Unsaved: %u",
	[STR_SETTINGS_STATUS_HINT] = L"Press OK to apply, Cancel to discard",
	[STR_SETTINGS_STATUS_FAILED] = L"Not saved",
	[STR_SETTINGS_DISCARD_FMT] = L"Discard %u unsaved change(s)?",
	[STR_SETTINGS_APPLY_FAILED] = L"Some settings could not be saved and are still marked as unsaved.",
	[STR_SETTINGS_TRAY_WON] = L"The tray icon changed a setting.\n\nThis window has been closed and the changes made here were not saved.",
	[STR_DPI_RESTART_HINT] = L"Windows changed the display scaling.\n\nThis window was laid out for the old scale, so the controls no longer line up.\n\nOK - restart now and redraw at the new scale.\nCancel - keep working as it is.",
	// "and", not "&": in a tab caption the ampersand is an accelerator marker and
	// renders as an underline, so "Buttons & feel" came out as "Buttons  feel".
	[STR_SETTINGS_TAB_THRESHOLDS] = L"Buttons and feel",
	[STR_SETTINGS_THRESHOLD_HINT] = L"Presses closer together than this are blocked. Lower is stricter.",
	[STR_SETTINGS_TAB_DIAGNOSTICS] = L"Diagnostics",
	[STR_DIAGNOSTICS_HOOK_FMT] = L"Windows paused the hook %u time(s); all restored.",
	[STR_DIAGNOSTICS_UNHANDLED_FMT] = L"%u menu command(s) reached no handler.",
	[STR_SETTINGS_TAB_LEARNING] = L"Learning",
	[STR_SETTINGS_PAUSE_CUSTOM] = L"Custom...",
	[STR_SETTINGS_PAUSE_LEFT_FMT] = L"Pause (%u min left)",
	[STR_SETTINGS_PRESET_LABEL] = L"Presets",
	[STR_SETTINGS_PRESET_DEFAULT] = L"Default",
	[STR_SETTINGS_PRESET_OFFICE] = L"Office",
	[STR_SETTINGS_PRESET_STRICT] = L"Gaming",
	[STR_LEARNING_SAMPLES_FMT] = L"Samples %u (chatter %u / clicks %u)",
	[STR_LEARNING_VALUES_FMT] = L"Current %s, suggested %s",
	[STR_LEARNING_NO_ADVICE] = L"Not enough samples yet",
	[STR_LEARNING_CLEAR] = L"Clear learning data",
	[STR_CONFIRM_CLEAR_LEARNING] = L"Delete every self-learning sample?\n\nThey are the only evidence behind the suggestion, and this cannot be undone.",

	[STR_SETTINGS_TAB_WHITELIST] = L"White list",
	[STR_SETTINGS_TAB_BLACKLIST] = L"Black list",
	[STR_CONTEXT_MODE_ALL] = L"Filter every program",
	[STR_WHITELIST_HINT] = L"Only the programs below are filtered. Everything else is left alone.",
	[STR_BLACKLIST_HINT] = L"The programs below are never filtered.",
	[STR_CONTEXT_ADD_CURRENT] = L"Add current program",
	[STR_CONTEXT_ADD_CURRENT_FMT] = L"Add %s",
	[STR_CONTEXT_REMOVE] = L"Remove",
	[STR_CONTEXT_IN_LIST] = L"in this list",
	[STR_CONTEXT_NOT_IN_LIST] = L"not in this list",
	[STR_CONTEXT_FOREGROUND_FMT] = L"Current program: %s (%s)",
	[STR_CONTEXT_FOREGROUND_UNKNOWN] = L"Current program: unknown - switch to it once and come back.",

	// Hover hints. Written as answers to the question the caption raises, not as
	// restatements of it: a hint that repeats the label wastes the only place the
	// program has to explain itself without adding a paragraph to the page.
	[STR_TIP_ENABLE] = L"Master switch. It reads Protection on only while at least one button is filtered. Turning it off does not remove the hook.",
	[STR_TIP_PAUSE] = L"Pausing stops filtering only; the hook stays installed. The pause ends by itself when the time is up, and does not survive a restart.",
	[STR_TIP_LANGUAGE] = L"Changes every caption at once: tray menu, this window, reports and the version notes.",
	[STR_TIP_AUTOSTART] = L"Adds an entry under the current user's Run key. No administrator rights needed, nothing is installed. Independent of the option below.",
	[STR_TIP_OPEN_ON_START] = L"Whether the check-up window opens at logon. Only meaningful together with \"start with Windows\".",
	[STR_TIP_NOTIFY] = L"One notice per burst of blocks, with a count, instead of one per click.",
	[STR_TIP_LOG] = L"Writes every block to a text log: program, coordinates, the gap it measured, the verdict.",
	[STR_TIP_AUTO_REBUILD] = L"Rebuilds the windows when the display scale or resolution changes, instead of letting the text stretch.",
	[STR_TIP_CONFIRM_EXIT] = L"Asks before the exit entry closes the program. Protection stops while it is not running.",
	[STR_CONFIRM_EXIT_TITLE] = L"Quit MouseMend?",
	[STR_CONFIRM_EXIT_TEXT] = L"Protection stops while the program is not running.\n\nThis question can be turned off in Settings - General.",
	[STR_TIP_OPEN_LOG] = L"Opens the folder the log is written to. Works even when no log exists yet.",
	[STR_TIP_MONITOR] = L"Off means this button is not filtered at all. Presses are still counted, so the check-up window keeps its numbers.",
	[STR_TIP_THRESHOLD] = L"A gap shorter than this is treated as chatter and blocked (1-200 ms). A gap a hand could make should never be blocked.",
	[STR_TIP_PRESET] = L"A preset only fills the sliders below. Nothing is written until OK, and Cancel leaves everything as it was.",
	[STR_TIP_RELEASE] = L"After a drag, wait this long before delivering the release. 0 disables it. Off by default, because a held release changes what the system sees.",
	[STR_TIP_DRAG] = L"A press counts as a drag only after the pointer has moved this far.",
	[STR_TIP_HYBRID] = L"When on, a drag needs both a long hold and real movement. When off, the hold alone decides.",
	[STR_TIP_MODE] = L"Filter every program: nothing is exempt. Whitelist only: only the listed programs are filtered. Except blacklist: the listed ones are never filtered.",
	[STR_TIP_ADD_CURRENT] = L"Adds the program that was in front, and switches the mode when that is what makes the entry mean anything.",
	[STR_TIP_ADD_FILE] = L"Pick an executable on disk and add its full path. Entries are paths, not names.",
	[STR_TIP_REMOVE] = L"Removes the selected entry. Nothing on disk is touched.",
	[STR_TIP_LIST] = L"Entries are full paths. A program that moved, or was reinstalled elsewhere, has to be added again.",
	[STR_TIP_LEARN] = L"Records the gaps it sees. It never changes a threshold by itself - adopting a suggestion is a click you make.",
	[STR_TIP_CHART] = L"Upper row: gaps too short to be a hand. Lower row: normal clicks. The line is where your threshold sits.",
	[STR_TIP_ADOPT] = L"Writes the suggested value into this button's threshold and applies it at once.",
	[STR_TIP_LEARN_CLEAR] = L"Clears the samples and starts counting again. The block counters are not touched.",
	[STR_TIP_EXPORT] = L"One zip: the text report, the settings in force, health counters, and the dump when there was a crash.",
	[STR_TIP_LOG_PANE] = L"Newest events first: program, button, direction, position, gap, verdict.",

	// The learning chart. Read, not configured: the axis is what turns a shape into a
	// measurement, and the two dashed lines were previously told apart by colour.
	[STR_LEARNING_SCALE_FMT] = L"Scale %u clicks",
	[STR_LEARNING_CURRENT_FMT] = L"Current %s",
	[STR_LEARNING_SUGGESTED_FMT] = L"Suggested %s",
	[STR_LEARNING_EMPTY_CHART] = L"No samples yet. Use the mouse normally for a while, then come back.",
	[STR_LEARNING_AXIS_FMT] = L"Gap between two presses: left is too fast for a hand, right is normal clicks.",
	[STR_LEARNING_THRESHOLD_FMT] = L"threshold %s",
	[STR_LEARNING_IDLE_FMT] = L"Black line: current %s. Move the pointer over the chart to read a column.",
	[STR_LEARNING_TABLE_RANGE] = L"Gap (ms)",
	[STR_LEARNING_TABLE_CHATTER] = L"Chatter",
	[STR_LEARNING_TABLE_CLICKS] = L"Clicks",
	[STR_LEARNING_TABLE_MEANING] = L"What it means",
	[STR_LEARNING_MEANING_BLOCKED] = L"held back: no hand can make a gap this short",
	[STR_LEARNING_MEANING_OPEN] = L"let through, but %u bounces missed",
	[STR_LEARNING_MEANING_HIT] = L"held back, but %u real clicks eaten",
	[STR_LEARNING_MEANING_OK] = L"let through: normal clicks",
	[STR_LEARNING_MEANING_MIXED] = L"threshold sits in this band: short held, long passed",
	[STR_LEARNING_NO_SAFE_VALUE] = L"Enough samples, but bounces and real clicks overlap: no single threshold suits both.",
	[STR_LEARNING_PAGE_FMT] = L"Page %u of %u",
	[STR_LEARNING_SHOW_ALL] = L"Show all",
	[STR_LEARNING_SHOW_ONE] = L"One page",
	[STR_LEARNING_JUMP] = L"Go",
	[STR_LEARNING_PAGE_INVALID] = L"Type a page number between 1 and %u.",
	[STR_LEARNING_PAGE_BAD_TITLE] = L"Jump to page",
	[STR_LEARNING_ALL_SHOWN] = L"All rows shown",
	[STR_LEARNING_ADVICE_FMT] = L"Learned: move the threshold from %s to %s. Adopt all applies it.",
	[STR_LEARNING_ADVICE_NONE] = L"Learned: the current setting already fits the samples.",

	// The readout under the plot. The second line is the whole point of the chart:/n	// it answers "what would happen if I moved the threshold here" without the user
	// having to change anything and look.
	[STR_LEARNING_HOVER_IDLE] = L"Move the pointer to read a column; drag the black line to move the threshold; drag across the plot to zoom into that range; the wheel zooms; double-click resets.",
	[STR_LEARNING_HOVER_FMT] = L"%u ms: chatter %u, clicks %u",
	[STR_LEARNING_HOVER_WHATIF_FMT] = L"Threshold %s: %u more blocked, %u eaten",
	[STR_LEARNING_PANEL_COUNT_FMT] = L"one column = %u ms, %u total",
	[STR_LEARNING_PANEL_EMPTY] = L"no samples of this kind yet",
	[STR_LEARNING_BIN_FMT] = L"%u-%u ms",
	[STR_LEARNING_BIN_DETAIL_FMT] = L"%s: chatter %u, clicks %u",
};

// Simplified Chinese strings
static const wchar_t *const STRINGS_ZH_CN[STR_COUNT] = {
	[STR_APP_NAME] = L"MouseMend",
	[STR_STATS_FMT] = L"已拦截误触 %I32u 次",
	[STR_BLOCKED_BUTTON_FMT] = L"%s：%I32u 次",
	[STR_STATUS_FMT] = L"当前状态：%s",
	[STR_ENABLE] = L"保护这个按键",
	[STR_ENABLE_ALL] = L"开启全部防护",
	[STR_DISABLE_ALL] = L"关闭全部防护",
	[STR_SMART_DRAG] = L"智能拖拽保护",
	[STR_AUTOSTART] = L"开机自动启动",
	[STR_OPEN_ON_START] = L"开机时打开主窗体",
	[STR_RESET_STATS] = L"清零拦截次数",
	[STR_PRESETS] = L"预设方案",
	[STR_PRESET_DEFAULT_FMT] = L"默认（%s）",
	[STR_PRESET_OFFICE_FMT] = L"办公（%s）",
	[STR_PRESET_STRICT_FMT] = L"游戏（%s）",
	[STR_BUTTON_TITLE_FMT] = L"%s（%s）",
	[STR_ADVANCED] = L"高级设置",
	[STR_RELEASE_DELAY] = L"松手延迟",
	[STR_TUNING_OFF] = L"关闭",
	[STR_DRAG_DISTANCE] = L"拖拽距离",
	[STR_NOTIFY_BLOCKS] = L"拦截时弹气泡提示我",
	[STR_NOTIFY_ON_TITLE_FMT] = L"MouseMend %s",
	[STR_NOTIFY_ON_TEXT_FMT] = L"示例。拦截提示已开启：今后拦下误触时会弹一个这样的气泡，最快每 %d 秒一次。功能：修复双击、滚轮回跳、拖拽断触。",
	[STR_NOTIFY_BLOCKED_FMT] = L"此后又拦下 %I32u 次误触（本会话最多：%s）",
	[STR_LOG_BLOCKS] = L"把拦截记录保存成文件",
	[STR_OPEN_LOG_FOLDER] = L"打开拦截记录文件夹",
	[STR_OPEN_SETTINGS] = L"鼠标体检…",
	[STR_SETTINGS_TITLE] = L"MouseMend v%s —— 鼠标体检修复工具",
	[STR_GROUP_STATS] = L"本窗口的误触",
	[STR_GROUP_TEST] = L"测试区",
	[STR_STATUS_OK] = L"防护正常，正在保护你的鼠标",
	[STR_STATUS_BAD] = L"防护没有生效，请重启 MouseMend",
	[STR_STATUS_RECOVERED_FMT] = L"%s（被系统打断过 %u 次，已自动恢复）",
	[STR_TEST_HINT] = L"在这个方框里点几下，一次点击记 1 行\n间隔＝上次松开到这次按下，按住＝按下到松开",
	[STR_STATS_EMPTY] = L"还没有拦截到误触——鼠标不双击的话，这里是空的属于正常。",
	[STR_CLOSE] = L"关闭",
	[STR_HOOK_RECOVERED] = L"刚才系统忙了一下，防护停了不到几秒，现在已经自动恢复。",
	[STR_LOG_DIR_UNAVAILABLE] = L"MouseMend 所在的文件夹不能写入，拦截记录存不下来。请把程序挪到别的文件夹（比如 D 盘或桌面）再试一次。",
	[STR_RESTORE_DEFAULTS] = L"恢复默认设置",
	[STR_CONFIRM_RESTORE] = L"是否将阈值、开关、名单与学习数据恢复默认？此操作不可撤销。",
	[STR_MS_FMT] = L"%d 毫秒",
	[STR_PX_FMT] = L"%d 像素",
	[STR_LANGUAGE] = L"语言",
	[STR_MENU_CUSTOM] = L"自定义…",
	[STR_ABOUT] = L"关于 MouseMend",
	[STR_MENU_ABOUT_FMT] = L"关于 MouseMend %s…",
	[STR_EXIT] = L"退出",
	[STR_TOOLTIP_ON] = L"防护已启用",
	[STR_TOOLTIP_PARTIAL] = L"部分按键已启用",
	[STR_TOOLTIP_OFF] = L"防护已停用",
	[STR_TOOLTIP_SUMMARY_FMT] = L"%s · %s",
	[STR_TOOLTIP_BLOCKED_FMT] = L"已拦截误触 %I32u 次",
	[STR_TOOLTIP_NO_BLOCKS] = L"还没有拦截到误触",
	[STR_STATUS_UNAVAILABLE] = L"防护未生效（请重启程序）",
	[STR_SAVE_FAILED] = L"设置没能保存，关闭程序后会恢复原样。",
	[STR_SET_THRESHOLD_TITLE] = L"设置拦截时长",
	[STR_THRESHOLD_PROMPT_FMT] = L"请输入%s的拦截时长（%d 到 %d 毫秒）：",
	[STR_INVALID_INPUT_FMT] = L"数值超出范围，请输入 %d 到 %d 之间的整数。",
	[STR_OK] = L"确定",
	[STR_CANCEL] = L"取消",
	[STR_ERR_LOGGER] = L"程序启动失败，请重启电脑后再试。",
	[STR_ERR_MUTEX_FMT] = L"程序启动失败，错误码：%lu",
	[STR_ERR_ALREADY_RUNNING] = L"MouseMend 已经在运行，请查看任务栏右下角 ^ 折叠区里的图标。",
	[STR_ERR_WINDOW_CLASS_FMT] = L"程序启动失败，错误码：%lu",
	[STR_ERR_CREATE_WINDOW_FMT] = L"程序启动失败，错误码：%lu",
	[STR_ERR_UNEXPECTED_FMT] = L"程序意外退出，错误码：%lu",
	[STR_ERR_AUTOSTART_FMT] = L"无法修改开机启动设置，错误码：%lu",

	// Check-up window
	[STR_GROUP_LOG] = L"测试日志",
	[STR_GROUP_LIVE] = L"实时日志",
	[STR_LIVE_SECTION_FMT] = L"—— %s ——",
	[STR_LIVE_UNKNOWN] = L"未知程序",
	[STR_FILTER_ALL] = L"全部",
	[STR_ALWAYS_ON_TOP] = L"窗口置顶",
	[STR_EGG_HINT] = L"右键试试",
	[STR_SETTINGS_BUTTON] = L"设置",
	[STR_LOG_COL_TIME] = L"时间",
	[STR_LOG_COL_BUTTON] = L"按键",
	[STR_LOG_COL_GAP] = L"间隔ms",
	[STR_LOG_COL_HOLD] = L"按住ms",
	[STR_LOG_COL_VERDICT] = L"判定",
	[STR_LOG_TIME_FMT] = L"%02u:%02u:%02u",
	[STR_EVIDENCE_TIME_FMT] = L"%02u:%02u:%02u.%03u",
	[STR_LOG_GAP_NONE] = L"—",
	[STR_VERDICT_PASS] = L"通过",
	[STR_VERDICT_BLOCK_FAST] = L"拦截：太快",
	[STR_VERDICT_BLOCK_DEFER] = L"拦截：拖拽",
	[STR_VERDICT_BLOCK_RELEASE] = L"拦截：松手",
	[STR_VERDICT_BLOCK_REVERSE] = L"拦截：回跳",
	[STR_VERDICT_DEFER_RELEASE] = L"推迟松手",
	[STR_VERDICT_IGNORE_INJECTED] = L"程序模拟",
	[STR_VERDICT_IGNORE_UNMONITORED] = L"此键未防护",
	[STR_VERDICT_IGNORE_WHEEL_ZERO] = L"滚轮无位移",
	[STR_CLEAR] = L"清空显示",
	[STR_LOG_DIR_BUTTON] = L"拦截记录",
	[STR_TIP_CLEAR] = L"只清空这个窗口里显示的内容，磁盘上的拦截记录文件不会被删除。",
	[STR_TIP_LOG_DIR] = L"这里只保存被拦下的点击，并且要先在托盘菜单「高级」里打开「把拦截记录保存成文件」。",
	[STR_STATS_SUMMARY_FMT] = L"共拦截 %I32u 次 · 点击 %I32u 次 · 间隔 %I32u-%I32u 均 %I32u",
	[STR_STATS_CLICKS_FMT] = L"共拦截 %I32u 次 · 点击 %I32u 次",
	[STR_GROUP_STATS_NEAR_FMT] = L"本窗口（临界 %I32u 次）",
	[STR_BLOCKED_NONE] = L"还没有拦截到误触，这是好事",
	[STR_EVIDENCE_HEADER] = L"—— 疑似误触证据 ——",
	[STR_EVIDENCE_NONE] = L"目前没有发现疑似误触。",
	[STR_EVIDENCE_FMT] = L"%s：累计 %I32u 次，上次 %s，本次 %s，间隔 %s，阈值 %s",
	[STR_EVIDENCE_ENGINE_FMT] = L"（引擎按 %I32u 毫秒判定）",

	[STR_ABOUT_VERSION_FMT] = L"版本 %s",
	[STR_ABOUT_DESC] = L"用软件修好磨损的鼠标微动：触点弹跳不会再把一次点击变成两次，滚轮在阈值内反向也不会再往回跳。不装驱动、不收集任何数据。它只读取和过滤已经发生的输入，不会凭空造出按键——唯一会发给系统的，是它刚才拦下没放行的那次松手。",
	[STR_ABOUT_FEATURES] =
		L"它能做什么\n"
		L"  · 拦掉弹跳的后半截，一次点击就是一次点击\n"
		L"  · 滚轮在阈值内反向，判定为回跳并忽略\n"
		L"  · 按下变成拖拽时，把松手轻轻压后再放行\n"
		L"  · 7 个按键全部支持，每个键可以单独设阈值\n"
		L"  · 被系统摘掉钩子后会自动装回来\n"
		L"\n"
		L"它绝不会做什么\n"
		L"  · 不装驱动、不装系统服务、不联网、不收集数据\n"
		L"  · 不改辅助功能设置，也不碰鼠标按键以外的任何输入\n"
		L"  · 鼠标体检窗口是只读的，改不了你的设置",
	[STR_ABOUT_LIMITS] =
		L"它做不到什么\n"
		L"  · 被拦下的那次点击是真的没有了，系统从未收到\n"
		L"  · 短于按住时长的拖拽不会被保护\n"
		L"  · 部分游戏直接读原始输入，可能完全绕过钩子",
	[STR_ABOUT_CLOSE_BUTTON] = L"关闭",

	[STR_FILTER_HINT] = L"先取消勾选「全部」，才能只显示某一个按键",
	[STR_TIP_FILTER_ALL] = L"显示所有按键的点击。\n取消勾选后，右边的五个选项才能选。",
	[STR_TIP_FILTER_LEFT] = L"只记录左键的点击。",
	[STR_TIP_FILTER_MIDDLE] = L"只记录中键的点击和滚轮的滚动。",
	[STR_TIP_FILTER_RIGHT] = L"只记录右键的点击。",
	[STR_TIP_FILTER_X1] = L"只记录第一个侧键的点击。",
	[STR_TIP_FILTER_X2] = L"只记录第二个侧键的点击。",

	[STR_TRAY_BALLOON_TITLE] = L"已收进托盘图标",
	[STR_TRAY_BALLOON_TEXT] = L"MouseMend 仍在后台保护鼠标。双击托盘图标，可以再打开这个窗口。",
	[STR_SETTINGS_UNAVAILABLE] = L"体检窗口打不开。请右键托盘图标从菜单里选一次；如果还是打不开，请重启程序。",

	[STR_EXPORT_SUPPORT] = L"导出诊断报告…",
	[STR_EXPORT_SUPPORT_DONE_FMT] = L"诊断包已保存到：\n%s\n\n请把这个文件发给作者。",
	[STR_EXPORT_SUPPORT_FAILED] = L"导出失败：没有可写的文件夹。请把程序挪到别处（比如 D 盘或桌面）再试一次。",
	[STR_CRASH_REPORT_FOUND_FMT] = L"上次程序异常退出了。\n诊断包已保存到：\n%s\n\n请把它发给作者。",
	[STR_HANG_REPORT_FOUND_FMT] = L"上次程序卡住了（窗口不再响应），只能注销才能结束。\n诊断包已保存到：\n%s\n\n请把它发给作者。",
	[STR_INJECTION_FAILED] = L"有一次松手没能送进当前窗口，那个窗口大概是以管理员身份运行的。鼠标本身没有问题——如果还有什么东西被指针拖着，点一下鼠标就会松开。",

	[STR_VERDICT_HELP_NAME] = L"判定说明",
	[STR_VERDICT_HELP_TITLE] = L"判定列是引擎对每一次鼠标事件的结论。全部可能的取值如下。",
	[STR_VERDICT_HELP_TEXT] =
		L"通过\n"
		L"  一次正常点击，原样交给系统，没有任何干预。\n"
		L"\n"
		L"通过+补发\n"
		L"  它前面有一次被压住的松手。先把那次松手补发出去，这次点击照常通过，\n"
		L"  对你来说就是一次正常点击。\n"
		L"\n"
		L"程序模拟\n"
		L"  这次事件不是你的鼠标发出的，是别的程序（宏、远程桌面、输入法）注入的。\n"
		L"  这里刻意直接放行 —— 去过滤注入事件会和那些工具互相干扰。\n"
		L"\n"
		L"推迟松手\n"
		L"  一次拖拽的结束。为了不让触点弹跳打断拖拽，松手被压住几十毫秒，\n"
		L"  之后会自动补发。\n"
		L"\n"
		L"拦截：太快\n"
		L"  和上一次事件间隔太短，当作触点弹跳的后半截丢弃。\n"
		L"\n"
		L"拦截：拖拽\n"
		L"  上一次松手还压着没发出去，这次按下被判为弹跳。\n"
		L"\n"
		L"拦截：松手\n"
		L"  这次松开属于一个已经被拦下的点击。\n"
		L"\n"
		L"拦截：回跳\n"
		L"  滚轮在阈值内反向，判定为回跳，忽略。\n"
		L"\n"
		L"此键未防护\n"
		L"  这个按键没有开启防护，事件原样通过。\n"
		L"\n"
		L"滚轮无位移\n"
		L"  滚轮上报的位移是 0，没有意义，忽略。",

	[STR_VERSION_NOTES] = L"版本说明",
	[STR_VERSION_NOTES_TITLE] = L"每个版本修了什么。",
	[STR_VERSION_NOTES_TEXT] = L"只列公开发布过的版本，新的在上面。\n"
		L"\n"
		L"2.9.2  点击日志记下判定依据：判定比较的间隔、原因、上一次按下是否抖动；\n"
		L"       30 天前的日志文件自动删除。\n"
		L"\n"
		L"2.9.1  退出前先问一句，不再直接关闭；提示里写明可在「设置 - 常规」关掉它。\n"
		L"\n"
		L"2.9.0  阈值终于按字面生效：40、50、60 各拦不同的间隔，滚轮的三档也不再相同；\n"
		L"       靠近阈值的抖动按真实间隔判，不再看它落在 16 ms 时钟的哪个位置。\n"
		L"       学习建议给出的是过滤器真能实现的毫秒值；旧样本改名留存，计数从零开始。\n"
		L"\n"
		L"2.8.2  学习页由图表改成表格：同样的数字，说成人话。\n"
		L"       点击记录满时报告不再丢失设置与健康两节；另修两处关停与取锁的故障。\n"
		L"\n"
		L"2.8.0  显示缩放变化后窗口原地重建；常规页可改为先询问。切换缩放后托盘继续\n"
		L"       可用；状态栏与日志字号跟随缩放；「恢复默认」不再被压住。\n"
		L"       名单与学习图表改用页面的全部高度。\n"
		L"\n"
		L"2.7.0  新增设置窗体：托盘里能做的每一项这里都有 —— 阈值与手感、白/黑名单、\n"
		L"       自学习直方图、诊断，都带按钮与状态提示。\n"
		L"       修复：页面被页签遮住，整页看上去发白。\n"
		L"       修复：每个按键都关掉时仍显示「防护中」。\n"
		L"       显示缩放 125 与 150 两档下不再被位图拉伸，字是清的。\n"
		L"\n"
		L"2.5.2  修复：连续两次按下会漏拦，过滤器在最该生效时失效。\n"
		L"       修复：崩溃转储放在日志目录里时，没人告诉你它在。\n"
		L"       自学习不再因开关切换或采纳建议而被清空。\n"
		L"\n"
		L"2.5.1  自学习重启后还记得；快速双击不再被当成抖动。\n"
		L"       修复：Win7 睡眠唤醒后退出。拦截记录与诊断包带上程序名。\n"
		L"       托盘「开机自动启动」下新增「开机时打开主窗体」。\n"
		L"\n"
		L"2.5.0  体检窗口重做：状态灯单击展开、日志可按按键筛选、自检窗格换成\n"
		L"       带程序名的实时日志、过滤可暂停、窗口可置顶。\n"
		L"       修复：暂停过滤时判定块仍说「鼠标防护中」。\n"
		L"\n"
		L"2.4.2  底部状态栏：当前程序是否被过滤，以及短提示。\n"
		L"       修复：同名规则分不清；认不出前台程序时沿用了上一个程序的判定。\n"
		L"\n"
		L"2.4.1  状态行改成五盏方块状态灯，每个模块一种颜色。\n"
		L"       修复：建议可能吃掉正常双击；旧版规则在下次启动时丢失。\n"
		L"\n"
		L"2.4.0  自学习按按键给建议；黑白名单模式；一键排除当前程序。\n"
		L"       修复：文件对话框弹在窗口后面；无建议时「全部采用」仍可点。\n"
		L"\n"
		L"2.3.0  修复按键粘住鼠标：去掉重放按下，扣住的松手不会再丢，\n"
		L"       延迟松手默认关闭。\n"
		L"\n"
		L"2.2.2  修复左键粘连：只有「按得久且移动过」才扣松手，且 20ms 而非 50ms。\n"
		L"\n"
		L"2.2.1  点击光环更顺：60 帧、由粗变细、淡向背景色。\n"
		L"\n"
		L"2.2.0  新增两个说明窗口：判定列取值的含义，以及这份版本列表。\n"
		L"\n"
		L"2.1.4  送不出去的松手不再静默：计数、写进报告，并每次运行提示一次。\n"
		L"\n"
		L"2.1.3  修复卡死：注入不再在鼠标钩子回调里发送。\n"
		L"\n"
		L"2.1.2  修复闪退：拦截证据那行把毫秒数当成字符串指针去读。\n"
		L"\n"
		L"2.0.0  第一个公开版本：修双击、滚轮回跳、拖拽断触。\n"
		L"2.1.0 与 2.1.1 是内部版本，没有发布。",

	[STR_HELP_CLOSE] = L"关闭",
	[STR_LEARNING] = L"自学习阈值（需手动采用）",
	[STR_ADOPT_LEARNING] = L"采用全部学习建议",
	// 不带时长：这句现在是子菜单标题，时长是它下面的条目。
	[STR_PAUSE_CONTEXT] = L"暂停过滤",
	[STR_RESUME_CONTEXT] = L"恢复过滤（已暂停）",
	[STR_PAUSE_5] = L"5 分钟",
	[STR_PAUSE_10] = L"10 分钟",
	[STR_PAUSE_30] = L"30 分钟",
	[STR_PAUSE_CUSTOM] = L"自定义...",
	[STR_PAUSE_PROMPT_FMT] = L"暂停过滤 %d 到 %d 分钟：",

	[STR_WHITELIST_MODE] = L"白名单模式",
	[STR_BLACKLIST_MODE] = L"黑名单模式",
	[STR_CONTEXT_MODE_ALL_WHITE] = L"关闭 — 白名单不生效",
	[STR_CONTEXT_MODE_ALL_BLACK] = L"关闭 — 黑名单不生效",
	[STR_CONTEXT_MODE_WHITELIST] = L"只在白名单程序里拦截",
	[STR_CONTEXT_MODE_BLACKLIST] = L"黑名单程序不拦截",
	[STR_CONTEXT_ADD] = L"添加程序…",
	[STR_CONTEXT_EXCLUDE_FMT] = L"不拦截 %s",
	[STR_CONTEXT_ONLY_FMT] = L"只对 %s 生效",
	[STR_CONTEXT_EMPTY] = L"尚未添加程序",
	[STR_CONTEXT_WHITE_EMPTY_WARN] = L"名单为空：所有程序都不拦截",
	[STR_CONTEXT_LEGACY_FMT] = L"%s（旧版规则）",
	[STR_CONTEXT_MIGRATED_FMT] = L"已从旧版迁移 %u 条规则",
	[STR_CONTEXT_DELAY] = L"改动立即生效",
	[STR_CONTEXT_ADD_TITLE] = L"选择要添加的程序",
	[STR_CONTEXT_ADDED_FMT] = L"已把 %s 添加到%s。",
	[STR_CONTEXT_ERR_SELF] = L"不能添加本程序。",
	[STR_CONTEXT_ERR_DUP] = L"该程序已在这个名单中。",
	[STR_CONTEXT_ERR_OTHER] = L"该程序已在另一个名单中，请先在那里移除。",
	[STR_CONTEXT_ERR_FULL] = L"名单已满（16 个程序）。",
	[STR_CONTEXT_ERR_INVALID] = L"无法添加这个文件。",
	[STR_CONTEXT_ERR_RESERVED] = L"%s 是 Windows 系统进程，永远不会出现在前台，这条规则不会有任何效果。",
	[STR_CONTEXT_WARN_SHELL] = L"%s 承载桌面、任务栏或 UWP 应用。\n\n一条规则会影响这一整类场景，仍要添加吗？",
	[STR_CONFIRM_EMPTY_WHITELIST] =
		L"白名单里还没有程序。\n\n"
		L"切到「只在白名单程序里拦截」后，所有程序都会被放行，等于完全关闭过滤。\n\n"
		L"仍要切换吗？",
	[STR_CONTEXT_REMOVE_FMT] = L"要移除这个程序吗？\n\n%s",
	[STR_CONTEXT_DISABLED_SUFFIX] = L"（未启用）",
	[STR_WHITELIST_NAME] = L"白名单",
	[STR_BLACKLIST_NAME] = L"黑名单",
	[STR_LEARNING_ENABLE] = L"启用自学习",
	[STR_LEARNING_OFF_HINT] = L"开启后开始采样",
	[STR_LEARNING_ROW_PENDING_FMT] = L"%s  —  %u",
	[STR_LEARNING_KEY_FMT] = L"%s  %u→%u  %u",
	[STR_CAP_HOOK] = L"钩子",
	[STR_CAP_LEARNING] = L"学习",
	[STR_CAP_CONTEXT] = L"名单",
	[STR_CAP_LOG] = L"日志",
	[STR_CAP_STATE_OK] = L"正常",
	[STR_CAP_STATE_UNKNOWN] = L"待数据",
	[STR_CAP_STATE_STALLED] = L"未工作",
	[STR_CAP_STATE_DISABLED] = L"未启用",
	[STR_CAP_LABEL_FMT] = L"%s %s",
	[STR_STATUS_STRIP_OK] = L"鼠标防护中",
	[STR_STATUS_STRIP_BAD] = L"鼠标防护异常",
	[STR_STATUS_STRIP_PAUSED_FMT] = L"已暂停 · 剩余 %d:%02d",
	[STR_STRIP_TIP_EXPAND] = L"点击展开",
	[STR_STRIP_TIP_COLLAPSE] = L"点击收起",
	[STR_STATUS_SHORT_STRIP] = L"防",
	[STR_CAP_SHORT_HOOK] = L"钩",
	[STR_CAP_SHORT_LEARNING] = L"学",
	[STR_CAP_SHORT_CONTEXT] = L"名",
	[STR_CAP_SHORT_LOG] = L"志",
	[STR_SB_CONTEXT_NONE] = L"等待前台程序",
	[STR_SB_CONTEXT_OURS] = L"本程序窗口",
	[STR_SB_CONTEXT_EXEMPT_FMT] = L"已排除：%s",
	[STR_SB_CONTEXT_BLOCKED_FMT] = L"已拦截：%s",
	[STR_SB_HOOK_RECOVERED] = L"已自动恢复鼠标钩子",
	[STR_SB_SAVE_FAILED] = L"设置保存失败，重启后会丢失",
	[STR_SB_ADVICE_FMT] = L"有 %u 项阈值建议可在托盘菜单采纳",
	[STR_LEARNING_APPLIED_FMT] = L"已采用学习建议：%s",

	// 设置窗体（2.6.0）
	[STR_SETTINGS_WINDOW_TITLE] = L"MouseMend 设置",
	[STR_SETTINGS_TAB_GENERAL] = L"常规",
	[STR_SETTINGS_ABOUT] = L"关于",
	[STR_SETTINGS_ENABLE] = L"防护鼠标",
	[STR_SETTINGS_PAUSE] = L"暂停",
	[STR_SETTINGS_PAUSE_PAUSED] = L"暂停（正在暂停中）",
	[STR_SETTINGS_PAUSE_OFF] = L"不暂停",
	[STR_SETTINGS_PAUSE_5] = L"暂停 5 分钟",
	[STR_SETTINGS_PAUSE_10] = L"暂停 10 分钟",
	[STR_SETTINGS_PAUSE_30] = L"暂停 30 分钟",
	[STR_SETTINGS_LANGUAGE] = L"语言",
	[STR_SETTINGS_AUTOSTART] = L"开机自动启动",
	[STR_SETTINGS_OPEN_ON_START] = L"开机时打开这个窗口",
	[STR_SETTINGS_NOTIFY] = L"拦截时提示一下",
	[STR_SETTINGS_LOG] = L"把拦截记录保存成文件",
	[STR_SETTINGS_AUTO_REBUILD] = L"显示缩放变化时自动重建窗口",
	[STR_SETTINGS_CONFIRM_EXIT] = L"退出时询问（不再直接关闭）",
	[STR_SETTINGS_OPEN_LOG] = L"打开文件夹",
	[STR_SETTINGS_OK] = L"确定",
	[STR_SETTINGS_CANCEL] = L"取消",
	[STR_SETTINGS_IMMEDIATE] = L"（立即生效）",
	[STR_SETTINGS_STATUS_CLEAN] = L"没有未应用的更改",
	[STR_SETTINGS_STATUS_DIRTY_FMT] = L"未应用：%u 项",
	[STR_SETTINGS_STATUS_HINT] = L"按「确定」生效，按「取消」放弃",
	[STR_SETTINGS_STATUS_FAILED] = L"未保存成功",
	[STR_SETTINGS_DISCARD_FMT] = L"放弃 %u 项未应用的修改？",
	[STR_SETTINGS_APPLY_FAILED] = L"有设置没能保存成功，仍标记为未应用。",
	[STR_SETTINGS_TRAY_WON] = L"托盘图标里修改了设置。\n\n设置窗口已关闭，这里未保存的修改已丢弃。",
	[STR_DPI_RESTART_HINT] = L"Windows 的显示缩放已更改。\n\n窗口是按旧比例排版的，控件已经对不齐了。\n\n确定：立即重启，按新比例重绘。\n取消：暂不处理，先这样用。",
	[STR_SETTINGS_TAB_THRESHOLDS] = L"阈值与手感",
	[STR_SETTINGS_THRESHOLD_HINT] = L"两次按下的间隔小于这个值就会被挡下，数值越小越严格。",
	[STR_SETTINGS_TAB_DIAGNOSTICS] = L"诊断",
	[STR_DIAGNOSTICS_HOOK_FMT] = L"钩子被系统打断 %u 次，均已自动恢复。",
	[STR_DIAGNOSTICS_UNHANDLED_FMT] = L"有 %u 条菜单命令没有处理者。",
	[STR_SETTINGS_TAB_LEARNING] = L"自学习",
	[STR_SETTINGS_PAUSE_CUSTOM] = L"自定义…",
	[STR_SETTINGS_PAUSE_LEFT_FMT] = L"暂停（剩余 %u 分钟）",
	[STR_SETTINGS_PRESET_LABEL] = L"预设",
	[STR_SETTINGS_PRESET_DEFAULT] = L"默认",
	[STR_SETTINGS_PRESET_OFFICE] = L"办公",
	[STR_SETTINGS_PRESET_STRICT] = L"游戏",
	[STR_LEARNING_SAMPLES_FMT] = L"样本 %u（弹跳 %u / 人手 %u）",
	[STR_LEARNING_VALUES_FMT] = L"当前 %s，建议 %s",
	[STR_LEARNING_NO_ADVICE] = L"样本还不足以给出建议",
	[STR_LEARNING_CLEAR] = L"清空学习数据",
	[STR_CONFIRM_CLEAR_LEARNING] = L"要删除全部自学习样本吗？\n\n它们是这条建议的唯一依据，删除后无法恢复。",

	[STR_SETTINGS_TAB_WHITELIST] = L"白名单",
	[STR_SETTINGS_TAB_BLACKLIST] = L"黑名单",
	[STR_CONTEXT_MODE_ALL] = L"所有程序都拦截",
	[STR_WHITELIST_HINT] = L"只有下面这些程序会被拦截，其它程序一律不拦。",
	[STR_BLACKLIST_HINT] = L"下面这些程序不会被拦截。",
	[STR_CONTEXT_ADD_CURRENT] = L"添加当前程序",
	[STR_CONTEXT_ADD_CURRENT_FMT] = L"添加 %s",
	[STR_CONTEXT_REMOVE] = L"移除",
	[STR_CONTEXT_IN_LIST] = L"已在本名单",
	[STR_CONTEXT_NOT_IN_LIST] = L"不在本名单",
	[STR_CONTEXT_FOREGROUND_FMT] = L"当前程序：%s（%s）",
	[STR_CONTEXT_FOREGROUND_UNKNOWN] = L"当前程序：未知（先切到那个程序再回来）",

	// 悬浮提示。写的是"标题回答不了的那一句"，不是把标题换个说法重复一遍。
	[STR_TIP_ENABLE] = L"防护总开关。至少有一个按键被过滤时才显示「防护中」；关掉它不会卸载钩子。",
	[STR_TIP_PAUSE] = L"暂停只停过滤，钩子仍然装着。时间到会自动解除，重启程序也会解除。",
	[STR_TIP_LANGUAGE] = L"所有文字一起切换：托盘菜单、这个窗口、报告与版本说明。",
	[STR_TIP_AUTOSTART] = L"写当前用户的启动项，不请求管理员，也不安装任何东西。与下面「开机时打开窗体」彼此独立。",
	[STR_TIP_OPEN_ON_START] = L"开机后是否直接弹出体检窗体。只有开了「开机自启」才有意义。",
	[STR_TIP_NOTIFY] = L"一次连续拦截只提示一条并带上次数，不会一次一条地刷屏。",
	[STR_TIP_LOG] = L"把每次拦截写进文本日志：程序名、坐标、测到的间隔、判定结果。",
	[STR_TIP_AUTO_REBUILD] = L"显示缩放或分辨率变化后原地重建窗口，而不是让文字被拉伸。",
	[STR_TIP_CONFIRM_EXIT] = L"选「退出」时先问一句。程序不运行时，防护也停止。",
	[STR_CONFIRM_EXIT_TITLE] = L"要退出 MouseMend 吗？",
	[STR_CONFIRM_EXIT_TEXT] = L"程序不运行时，防护也停止。\n\n本提示可以在「设置 - 常规」里关闭。",
	[STR_TIP_OPEN_LOG] = L"打开日志所在的文件夹。还没有日志时也能打开。",
	[STR_TIP_MONITOR] = L"关掉后这个按键完全不过滤，但仍然会计数，体检窗体里的数字不会消失。",
	[STR_TIP_THRESHOLD] = L"间隔小于这个数就算抖动并挡掉（1–200 ms）。人手能做到的间隔不该被挡。",
	[STR_TIP_PRESET] = L"预设只填下面的滑块，按「确定」才写入；「取消」什么都不留。",
	[STR_TIP_RELEASE] = L"拖拽之后松手时，先扣住这么久再补发；0 表示不扣留。默认关闭，因为扣住会改变系统看到的时间。",
	[STR_TIP_DRAG] = L"光标移动超过这个距离才算拖拽。",
	[STR_TIP_HYBRID] = L"打开后需要「按住时长」和「移动距离」同时满足才算拖拽；关掉只按按住时长判断。",
	[STR_TIP_MODE] = L"所有程序都拦截：没有例外。只有白名单被拦截：只拦名单里的。不拦黑名单：名单里的一律不拦。",
	[STR_TIP_ADD_CURRENT] = L"把刚才在最前面的程序加进名单；需要时同时切到对应模式，否则这条规则不起作用。",
	[STR_TIP_ADD_FILE] = L"从磁盘选一个 exe 加进名单，存的是完整路径，不是文件名。",
	[STR_TIP_REMOVE] = L"把选中项从名单里移除，磁盘上的程序不受影响。",
	[STR_TIP_LIST] = L"名单里存的是完整路径：程序换了位置或重装到别处，需要重新添加。",
	[STR_TIP_LEARN] = L"只记录它看到的间隔，不会自动改你的阈值；采纳建议是你自己点的一下。",
	[STR_TIP_CHART] = L"上排是太短、不像人手的间隔，下排是正常点击；竖线是当前阈值的位置。",
	[STR_TIP_ADOPT] = L"把建议值写进这个按键的阈值，立即生效。",
	[STR_TIP_LEARN_CLEAR] = L"清空样本并重新开始统计，不影响已拦截的次数。",
	[STR_TIP_EXPORT] = L"只有一个 zip：文本报告、当时的设置、健康指标；崩溃过还带 dump。",
	[STR_TIP_LOG_PANE] = L"最近的事件，新的在上面：程序、按键、方向、坐标、间隔、判定。",

	// 学习页的图内文字。它们只是被读，不是被设置：没有刻度的图和没有名字的虚线，
	// 是这张图以前"怎么画都读不懂"的两个原因。
	[STR_LEARNING_SCALE_FMT] = L"刻度 %u 次",
	[STR_LEARNING_CURRENT_FMT] = L"当前 %s",
	[STR_LEARNING_SUGGESTED_FMT] = L"建议 %s",
	[STR_LEARNING_EMPTY_CHART] = L"还没有样本。正常用一会儿鼠标，再回来看。",
	[STR_LEARNING_AXIS_FMT] = L"两次按下之间的间隔：左边人手做不到，右边正常点击。",
	[STR_LEARNING_THRESHOLD_FMT] = L"阈值 %s",
	[STR_LEARNING_IDLE_FMT] = L"黑线：当前 %s。把鼠标移到图上读某一列。",
	[STR_LEARNING_TABLE_RANGE] = L"间隔（ms）",
	[STR_LEARNING_TABLE_CHATTER] = L"抖动",
	[STR_LEARNING_TABLE_CLICKS] = L"点击",
	[STR_LEARNING_TABLE_MEANING] = L"说明",
	[STR_LEARNING_MEANING_BLOCKED] = L"这档拦下：间隔太短，人手做不到",
	[STR_LEARNING_MEANING_OPEN] = L"这档放行，但 %u 次抖动漏拦",
	[STR_LEARNING_MEANING_HIT] = L"这档拦下，但 %u 次正常点击被误伤",
	[STR_LEARNING_MEANING_OK] = L"这档放行：都是正常点击",
	[STR_LEARNING_MEANING_MIXED] = L"阈值在这档：短的拦下，长的放行",
	[STR_LEARNING_NO_SAFE_VALUE] = L"样本够了，但抖动和正常点击的间隔重叠：没有一个阈值能同时照顾两边。",
	[STR_LEARNING_PAGE_FMT] = L"第 %u 页，共 %u 页",
	[STR_LEARNING_SHOW_ALL] = L"全部显示",
	[STR_LEARNING_SHOW_ONE] = L"分页显示",
	[STR_LEARNING_JUMP] = L"跳转",
	[STR_LEARNING_PAGE_INVALID] = L"请输入 1 到 %u 之间的页码。",
	[STR_LEARNING_PAGE_BAD_TITLE] = L"跳转页码",
	[STR_LEARNING_ALL_SHOWN] = L"已全部显示",
	[STR_LEARNING_ADVICE_FMT] = L"学习到的建议：阈值从 %s 调到 %s，点「采用全部学习建议」生效。",
	[STR_LEARNING_ADVICE_NONE] = L"学习到的建议：现有设置已经合适，不需要调整。",

	// 图下方的读数。第二行是这张图存在的理由：不用真的去改阈值再回来看，
	// 就能知道"把阈值挪到这里会发生什么"。
	[STR_LEARNING_HOVER_IDLE] = L"移动鼠标读某一列；拖黑线改阈值；拖空白处框选放大；滚轮缩放；双击复位。",
	[STR_LEARNING_HOVER_FMT] = L"%u ms 处：抖动 %u 次，点击 %u 次",
	[STR_LEARNING_HOVER_WHATIF_FMT] = L"阈值设成 %s：多挡 %u 次抖动，吃掉 %u 次点击",
	[STR_LEARNING_PANEL_COUNT_FMT] = L"每格 %u ms，共 %u 次",
	[STR_LEARNING_PANEL_EMPTY] = L"这一类还没有样本",
	[STR_LEARNING_BIN_FMT] = L"%u–%u ms",
	[STR_LEARNING_BIN_DETAIL_FMT] = L"%s：抖动 %u 次，点击 %u 次",
};

// Button names, indexed by MouseButton
static const wchar_t *const BUTTON_NAMES_EN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"Left",
	[MOUSE_BUTTON_RIGHT] = L"Right",
	[MOUSE_BUTTON_MIDDLE] = L"Middle",
	[MOUSE_BUTTON_X1] = L"X1",
	[MOUSE_BUTTON_X2] = L"X2",
	[MOUSE_BUTTON_WHEEL] = L"Wheel",
	[MOUSE_BUTTON_HWHEEL] = L"H-Wheel",
};

static const wchar_t *const BUTTON_NAMES_ZH_CN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"左键",
	[MOUSE_BUTTON_RIGHT] = L"右键",
	[MOUSE_BUTTON_MIDDLE] = L"中键",
	[MOUSE_BUTTON_X1] = L"侧键 1",
	[MOUSE_BUTTON_X2] = L"侧键 2",
	[MOUSE_BUTTON_WHEEL] = L"滚轮",
	[MOUSE_BUTTON_HWHEEL] = L"横向滚轮",
};

// Compact names for the log panes.
// The name column is eight cells wide and a double width glyph costs two, so
// the spaced out menu names do not fit: "Side 1" is seven cells but that leaves
// no room for a wider label, and every cell here is spaces that a row wastes.
static const wchar_t *const BUTTON_SHORT_NAMES_EN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"Left",
	[MOUSE_BUTTON_RIGHT] = L"Right",
	[MOUSE_BUTTON_MIDDLE] = L"Middle",
	[MOUSE_BUTTON_X1] = L"X1",
	[MOUSE_BUTTON_X2] = L"X2",
	[MOUSE_BUTTON_WHEEL] = L"Wheel",
	[MOUSE_BUTTON_HWHEEL] = L"H-Wheel",
};

static const wchar_t *const BUTTON_SHORT_NAMES_ZH_CN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"左键",
	[MOUSE_BUTTON_RIGHT] = L"右键",
	[MOUSE_BUTTON_MIDDLE] = L"中键",
	[MOUSE_BUTTON_X1] = L"侧键1",
	[MOUSE_BUTTON_X2] = L"侧键2",
	[MOUSE_BUTTON_WHEEL] = L"滚轮",
	[MOUSE_BUTTON_HWHEEL] = L"横滚",
};

// One short mark per button, drawn inside the ring of the test area.
//
// A single glyph is square, so it centres exactly in a circle; the two character
// marks (side buttons, wheel direction) are centred by the same DrawTextW call in
// a box that is wider than the ring, so they stay put too. The mark says which
// button was pressed without the user having to learn the colour code, which is
// the only cue left to someone who cannot tell red from green.
//
// The vertical wheel has no mark here on purpose: which way the notch went lives
// in the event (see lang_scroll_mark), not in the button. The horizontal wheel is
// one rare device whose direction is not worth a fourth arrow, so it gets a fixed
// "横" - a tilt wheel that says "horizontal" is clearer than 左/右, which a reader
// would take for the left and right buttons.
static const wchar_t *const BUTTON_MARKS_EN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"L",
	[MOUSE_BUTTON_RIGHT] = L"R",
	[MOUSE_BUTTON_MIDDLE] = L"M",
	[MOUSE_BUTTON_X1] = L"X1",
	[MOUSE_BUTTON_X2] = L"X2",
	[MOUSE_BUTTON_HWHEEL] = L"H",
};

static const wchar_t *const BUTTON_MARKS_ZH_CN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"左",
	[MOUSE_BUTTON_RIGHT] = L"右",
	[MOUSE_BUTTON_MIDDLE] = L"中",
	// 侧一/侧二 rather than 侧1/侧2: a digit next to a mouse button reads as a
	// count ("the second click"), a numeral reads as the name of the button.
	[MOUSE_BUTTON_X1] = L"侧一",
	[MOUSE_BUTTON_X2] = L"侧二",
	[MOUSE_BUTTON_HWHEEL] = L"横",
};

// Table lookup per language, so adding a language is a one-line change here
static const wchar_t *const *const STRING_TABLES[LANG_COUNT] = {
	[LANG_EN] = STRINGS_EN,
	[LANG_ZH_CN] = STRINGS_ZH_CN,
};

static const wchar_t *const *const BUTTON_NAME_TABLES[LANG_COUNT] = {
	[LANG_EN] = BUTTON_NAMES_EN,
	[LANG_ZH_CN] = BUTTON_NAMES_ZH_CN,
};

static const wchar_t *const *const BUTTON_SHORT_NAME_TABLES[LANG_COUNT] = {
	[LANG_EN] = BUTTON_SHORT_NAMES_EN,
	[LANG_ZH_CN] = BUTTON_SHORT_NAMES_ZH_CN,
};

static const wchar_t *const *const BUTTON_MARK_TABLES[LANG_COUNT] = {
	[LANG_EN] = BUTTON_MARKS_EN,
	[LANG_ZH_CN] = BUTTON_MARKS_ZH_CN,
};

// Currently active language
static Language g_language = LANG_EN;

// Formatting buffers, one per language so a cached pointer never changes meaning.
// Only the UI thread calls these helpers.
static wchar_t g_ms_buffers[LANG_COUNT][LANG_FORMAT_BUFFER_SIZE];
static wchar_t g_px_buffers[LANG_COUNT][LANG_FORMAT_BUFFER_SIZE];

// Detect the language matching the current Windows display language
Language language_detect_system(void)
{
	LANGID lang_id = GetUserDefaultUILanguage();

	if (PRIMARYLANGID(lang_id) == LANG_CHINESE)
		return LANG_ZH_CN;

	return LANG_EN;
}

// Get the active language
Language language_get(void)
{
	return g_language;
}

// Set the active language
void language_set(Language language)
{
	if (language < 0 || language >= LANG_COUNT)
		return;

	g_language = language;
}

// Get the string table of the active language
static const wchar_t *const *active_string_table(void)
{
	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;
	return STRING_TABLES[language];
}

// Get the button name table of the active language
static const wchar_t *const *active_button_name_table(void)
{
	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;
	return BUTTON_NAME_TABLES[language];
}

// Get the compact button name table of the active language
static const wchar_t *const *active_button_short_name_table(void)
{
	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;
	return BUTTON_SHORT_NAME_TABLES[language];
}

// Get a localized string
const wchar_t *lang_str(LangStringId id)
{
	if (id < 0 || id >= STR_COUNT)
		return L"";

	const wchar_t *text = active_string_table()[id];

	// Fall back to English when a translation is missing
	if (!text)
		text = STRINGS_EN[id];

	return text ? text : L"";
}

// Get the localized name of a mouse button
const wchar_t *lang_button_name(MouseButton button)
{
	if (button < 0 || button >= MOUSE_BUTTON_COUNT)
		return L"";

	const wchar_t *name = active_button_name_table()[button];

	if (!name)
		name = BUTTON_NAMES_EN[button];

	return name ? name : L"";
}

// Get the compact name used by the log panes
const wchar_t *lang_button_short_name(MouseButton button)
{
	if (button < 0 || button >= MOUSE_BUTTON_COUNT)
		return L"";

	const wchar_t *name = active_button_short_name_table()[button];

	if (!name)
		name = BUTTON_SHORT_NAMES_EN[button];

	return name ? name : L"";
}

// Get the single glyph drawn inside the test area ring
// Empty for buttons that never draw a ring, so the caller can skip the text
const wchar_t *lang_button_mark(MouseButton button)
{
	if (button < 0 || button >= MOUSE_BUTTON_COUNT)
		return L"";

	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;
	const wchar_t *mark = BUTTON_MARK_TABLES[language][button];

	if (!mark)
		mark = BUTTON_MARKS_EN[button];

	return mark ? mark : L"";
}

// The label under the six filter switches.
//
// A word of its own rather than lang_button_name, because the two disagree in
// English: the menu says "X1", and "X1" in a row of six filters next to "Left"
// reads as a code. The Chinese happens to match the menu name, and it keeps the
// 键 on purpose - the first version dropped it to save width, and the row turned
// out to have room for it after all (design 2.5.1). Widths in the rc were
// measured against these exact words, so they cannot be shortened casually.
static const wchar_t *const FILTER_LABELS_EN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"Left",
	[MOUSE_BUTTON_RIGHT] = L"Right",
	[MOUSE_BUTTON_MIDDLE] = L"Middle",
	[MOUSE_BUTTON_X1] = L"Side 1",
	[MOUSE_BUTTON_X2] = L"Side 2",
};

static const wchar_t *const FILTER_LABELS_ZH_CN[MOUSE_BUTTON_COUNT] = {
	[MOUSE_BUTTON_LEFT] = L"左键",
	[MOUSE_BUTTON_RIGHT] = L"右键",
	[MOUSE_BUTTON_MIDDLE] = L"中键",
	// 侧一/侧二, the same words the test area writes inside its rings: the two
	// places describe the same buttons and a user reads them a few centimetres
	// apart, so they must not disagree. No 键 here - the 键 on the three main
	// buttons is what tells them apart from the words 左/右/中 elsewhere; the
	// side buttons are unambiguous without it, and it costs 3 DLU each.
	[MOUSE_BUTTON_X1] = L"侧一",
	[MOUSE_BUTTON_X2] = L"侧二",
};

const wchar_t *lang_filter_label(MouseButton button)
{
	if (button < 0 || button >= MOUSE_BUTTON_COUNT)
		return L"";

	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;
	const wchar_t *label = (language == LANG_ZH_CN ? FILTER_LABELS_ZH_CN : FILTER_LABELS_EN)[button];

	return label ? label : L"";
}

// Which way a wheel notch went, for the ring's centre mark.
//
// The sign is Windows' own: positive is away from the user (scroll up). Zero
// means the event carried no delta, so there is nothing to say.
static const wchar_t *const SCROLL_MARKS_EN[2] = {L"↑", L"↓"};
static const wchar_t *const SCROLL_MARKS_ZH_CN[2] = {L"上", L"下"};

const wchar_t *lang_scroll_mark(int32_t delta)
{
	if (delta == 0)
		return L"";

	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;
	const wchar_t *const *marks = (language == LANG_ZH_CN) ? SCROLL_MARKS_ZH_CN : SCROLL_MARKS_EN;

	return marks[delta > 0 ? 0 : 1];
}

// Get the endonym of a language
const wchar_t *lang_language_name(Language language)
{
	switch (language)
	{
	case LANG_ZH_CN:
		return L"中文（简体）";
	case LANG_EN:
	default:
		return L"English";
	}
}

// Compose one "left button: 9" line for the blocked-statistics submenu
const wchar_t *lang_format_blocked_button(wchar_t *buffer, size_t buffer_count,
										  MouseButton button, uint32_t blocks)
{
	if (!buffer || buffer_count == 0)
		return L"";

	buffer[0] = L'\0';
	StringCchPrintfW(buffer, buffer_count, lang_str(STR_BLOCKED_BUTTON_FMT),
					 lang_button_name(button), blocks);

	return buffer;
}

// "Add chrome.exe", or the bare label when there is no program to name
const wchar_t *lang_format_add_current(wchar_t *buffer, size_t buffer_count,
									   const wchar_t *name, bool known)
{
	if (!buffer || buffer_count == 0)
		return L"";

	buffer[0] = L'\0';

	if (!known || !name || !name[0])
		StringCchCopyW(buffer, buffer_count, lang_str(STR_CONTEXT_ADD_CURRENT));
	else
		StringCchPrintfW(buffer, buffer_count, lang_str(STR_CONTEXT_ADD_CURRENT_FMT), name);

	return buffer;
}

// "Current program: chrome.exe (not in this list)", or the unknown sentence
const wchar_t *lang_format_current_program(wchar_t *buffer, size_t buffer_count,
										   const wchar_t *name, bool known, bool listed)
{
	if (!buffer || buffer_count == 0)
		return L"";

	buffer[0] = L'\0';

	if (!known || !name || !name[0])
	{
		StringCchCopyW(buffer, buffer_count, lang_str(STR_CONTEXT_FOREGROUND_UNKNOWN));
		return buffer;
	}

	StringCchPrintfW(buffer, buffer_count, lang_str(STR_CONTEXT_FOREGROUND_FMT), name,
					 lang_str(listed ? STR_CONTEXT_IN_LIST : STR_CONTEXT_NOT_IN_LIST));

	return buffer;
}

// Compose the check-up window caption
void lang_format_settings_title(wchar_t *buffer, size_t buffer_count)
{
	if (!buffer || buffer_count == 0)
		return;

	buffer[0] = L'\0';
	StringCchPrintfW(buffer, buffer_count, lang_str(STR_SETTINGS_TITLE), APP_VERSION_STRING_W);
}

// Compose the tray hover text
void lang_format_tooltip(wchar_t *buffer, size_t buffer_count,
						 int monitored, int total, uint32_t blocked, bool hook_active)
{
	if (!buffer || buffer_count == 0)
		return;

	buffer[0] = L'\0';

	if (total <= 0)
		total = 0;

	if (monitored < 0)
		monitored = 0;

	if (monitored > total)
		monitored = total;

	// When the hook is not installed a blocked count is meaningless, so the hover
	// text degrades to a single explanatory line instead of contradicting itself.
	if (!hook_active)
	{
		StringCchPrintfW(buffer, buffer_count, L"%s %s\n%s",
						 lang_str(STR_APP_NAME), APP_VERSION_STRING_W, lang_str(STR_STATUS_UNAVAILABLE));
		return;
	}

	const wchar_t *state_text;
	if (monitored == 0)
		state_text = lang_str(STR_TOOLTIP_OFF);
	else if (monitored >= total)
		state_text = lang_str(STR_TOOLTIP_ON);
	else
		state_text = lang_str(STR_TOOLTIP_PARTIAL);

	// "12" reads as "it is doing something", "0" would read as "it never works",
	// so the zero case gets its own wording instead of a bare number.
	wchar_t blocked_line[96];
	if (blocked == 0)
		StringCchCopyW(blocked_line, ARRAYSIZE(blocked_line), lang_str(STR_TOOLTIP_NO_BLOCKS));
	else
		StringCchPrintfW(blocked_line, ARRAYSIZE(blocked_line), lang_str(STR_TOOLTIP_BLOCKED_FMT), blocked);

	// Two lines: the shell renders short tooltips reliably, and the version on
	// line one lets support read it straight off a screenshot.
	wchar_t summary[160];
	StringCchPrintfW(summary, ARRAYSIZE(summary), lang_str(STR_TOOLTIP_SUMMARY_FMT), state_text, blocked_line);

	StringCchPrintfW(buffer, buffer_count, L"%s %s\n%s",
					 lang_str(STR_APP_NAME), APP_VERSION_STRING_W, summary);
}

// Format a millisecond value with its localized unit
const wchar_t *lang_format_ms(int value)
{
	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;

	wchar_t *buffer = g_ms_buffers[language];
	StringCchPrintfW(buffer, LANG_FORMAT_BUFFER_SIZE, lang_str(STR_MS_FMT), value);

	return buffer;
}

// Format a pixel value with its localized unit
const wchar_t *lang_format_px(int value)
{
	Language language = (g_language >= 0 && g_language < LANG_COUNT) ? g_language : LANG_EN;

	wchar_t *buffer = g_px_buffers[language];
	StringCchPrintfW(buffer, LANG_FORMAT_BUFFER_SIZE, lang_str(STR_PX_FMT), value);

	return buffer;
}

// Column widths of the log panes, in cells of the monospaced font
// Every width must be at least as wide as its own header label, otherwise the
// padding would stop working and the columns would drift apart.
// Measured, not guessed: the log font renders one cell every 7.3 px, and the
// pane is 330 px wide once its scrollbar is accounted for, so a row has about
// 45 cells. The header and every verdict must fit in that budget or the rows
// wrap and the table falls apart.
//
// The four fixed columns add up to 33 cells, one more than the three columns
// and the press counter used to take. Dropping the counter paid for the hold
// time column, and the extra cell is what keeps a full "23:18:45" away from the
// button name that follows it.
#define LOG_COL_TIME 9
#define LOG_COL_BUTTON 8
#define LOG_COL_GAP 8
#define LOG_COL_HOLD 8

// Width of a string in fixed pitch cells
// A CJK glyph occupies exactly two cells in a monospaced font, which is what
// makes padding work in both languages.
size_t lang_display_width(const wchar_t *text)
{
	size_t width = 0;

	for (const wchar_t *p = text; p && *p; p++)
	{
		unsigned int code = (unsigned int)*p;

		bool wide = (code >= 0x1100 && code <= 0x115F) ||
					(code >= 0x2E80 && code <= 0xA4CF) ||
					(code >= 0xAC00 && code <= 0xD7A3) ||
					(code >= 0xF900 && code <= 0xFAFF) ||
					(code >= 0xFE30 && code <= 0xFE6F) ||
					(code >= 0xFF00 && code <= 0xFF60) ||
					(code >= 0xFFE0 && code <= 0xFFE6);

		width += wide ? 2 : 1;
	}

	return width;
}

// Append one cell and pad it with spaces to a fixed width
static void append_cell(wchar_t *buffer, size_t buffer_count, const wchar_t *text, size_t width)
{
	if (!text)
		text = L"";

	StringCchCatW(buffer, buffer_count, text);

	size_t used = lang_display_width(text);
	while (used < width)
	{
		if (FAILED(StringCchCatW(buffer, buffer_count, L" ")))
			return;

		used++;
	}
}

// Build the column header of the log panes
const wchar_t *lang_format_log_header(wchar_t *buffer, size_t buffer_count)
{
	if (!buffer || buffer_count == 0)
		return L"";

	buffer[0] = L'\0';

	append_cell(buffer, buffer_count, lang_str(STR_LOG_COL_TIME), LOG_COL_TIME);
	append_cell(buffer, buffer_count, lang_str(STR_LOG_COL_BUTTON), LOG_COL_BUTTON);
	append_cell(buffer, buffer_count, lang_str(STR_LOG_COL_GAP), LOG_COL_GAP);
	append_cell(buffer, buffer_count, lang_str(STR_LOG_COL_HOLD), LOG_COL_HOLD);
	StringCchCatW(buffer, buffer_count, lang_str(STR_LOG_COL_VERDICT));

	return buffer;
}

// Build one log row
const wchar_t *lang_format_log_row(wchar_t *buffer, size_t buffer_count,
								   const wchar_t *time_text, const wchar_t *button,
								   const wchar_t *gap, const wchar_t *hold,
								   const wchar_t *verdict)
{
	if (!buffer || buffer_count == 0)
		return L"";

	buffer[0] = L'\0';

	append_cell(buffer, buffer_count, time_text, LOG_COL_TIME);
	append_cell(buffer, buffer_count, button, LOG_COL_BUTTON);
	append_cell(buffer, buffer_count, gap, LOG_COL_GAP);
	append_cell(buffer, buffer_count, hold, LOG_COL_HOLD);
	StringCchCatW(buffer, buffer_count, verdict ? verdict : L"");

	return buffer;
}

// Build the label that introduces one program's rows
const wchar_t *lang_format_live_section(wchar_t *buffer, size_t buffer_count, const wchar_t *name)
{
	if (!buffer || buffer_count == 0)
		return L"";

	buffer[0] = L'\0';

	StringCchPrintfW(buffer, buffer_count, lang_str(STR_LIVE_SECTION_FMT),
					 (name && name[0]) ? name : lang_str(STR_LIVE_UNKNOWN));

	return buffer;
}
