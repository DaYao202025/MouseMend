//{{NO_DEPENDENCIES}}
// Microsoft Visual C++ generated include file.
// Used by MouseMend.rc
//
#define IDI_MAINICON                    101
#define IDI_NOTIFYICON                  102

// Check-up window
#define IDD_SETTINGS                    103
#define IDD_ABOUT                       104
#define IDD_HELP                        105
#define IDC_STATS                       1001
#define IDC_DIAG                        1003
#define IDC_REFRESH                     1004
#define IDC_OPEN_LOG                    1005
#define IDC_CLOSE                       1006
#define IDC_GROUP_STATS                 1007
#define IDC_GROUP_TEST                  1008
#define IDC_GROUP_DIAG                  1009
#define IDC_STATUS                      1011
#define IDC_CAP_HOOK                    1044
#define IDC_CAP_LEARN                   1045
#define IDC_CAP_LIST                    1046
#define IDC_CAP_LOG                     1047
#define IDC_DIAGHINT                    1012
#define IDC_RIPPLE                      1013
#define IDC_FILTER_AUTO                 1014
#define IDC_FILTER_LEFT                 1015
#define IDC_FILTER_MIDDLE               1016
#define IDC_FILTER_RIGHT                1017
#define IDC_FILTER_X1                   1025
#define IDC_FILTER_X2                   1026
#define IDC_ALWAYS_ON_TOP               1027
#define IDC_GROUP_LIVE                  1028
#define IDC_LIVE_HDR                    1029
#define IDC_LIVELOG                     1048
#define IDC_EGG_ZONE                    1049
#define IDC_SETTINGS                    1050
#define IDC_GROUP_LOG                   1018
#define IDC_TESTLOG                     1019
#define IDC_BLOCKLOG                    1020
#define IDC_CLEAR                       1021
#define IDC_TESTLOG_HDR                 1022
#define IDC_BLOCKLOG_HDR                1023
#define IDC_FILTER_HINT                 1024

// About window
#define IDC_ABOUT_ICON                  1030
#define IDC_ABOUT_TITLE                 1031
#define IDC_ABOUT_VERSION               1032
#define IDC_ABOUT_DESC                  1033
#define IDC_ABOUT_FEATURES              1034
#define IDC_ABOUT_WEBSITE               1035
#define IDC_ABOUT_CLOSE                 1036
#define IDC_ABOUT_LIMITS                1037
#define IDC_ABOUT_ORIGIN                1038

// Settings window (2.6.0). Numbered above the check-up window's range so a
// future control can be added to either without a collision.
//
// Control ids and menu command ids share one namespace in WM_COMMAND, and the
// command ids are WM_USER + n (1024 + n), so the two ranges DO overlap:
// IDM_RESTORE_DEFAULTS is 1104, exactly IDC_SETTINGS_CANCEL. That collision cost
// a silent "the window closed when I pressed restore defaults". The shell
// therefore takes immediate commands through WM_SETTINGS_APPLY_COMMAND instead of
// WM_COMMAND, and any new page must do the same - never post a raw IDM_* id to a
// window that has controls.
#define IDD_SETTINGS_MAIN               110
#define IDD_PAGE_GENERAL                111
#define IDD_PAGE_THRESHOLDS             112
#define IDD_PAGE_DIAGNOSTICS            113
// One template, two pages: the white list and the black list differ in which
// ContextMode they show and in one line of text, so they share a dialog rather
// than two files that would drift apart.
#define IDD_PAGE_CONTEXT                114
#define IDD_PAGE_LEARNING               115

#define IDC_SETTINGS_TAB                1100
#define IDC_SETTINGS_ABOUT              1101
#define IDC_SETTINGS_CLOSE              1102
#define IDC_SETTINGS_OK                 1103
#define IDC_SETTINGS_CANCEL             1104
#define IDC_SETTINGS_STATUS             1105

#define IDC_G_ENABLE                    1120
#define IDC_G_PAUSE_LABEL               1121
#define IDC_G_PAUSE                     1122
#define IDC_G_LANG_LABEL                1123
#define IDC_G_LANG                      1124
#define IDC_G_AUTOSTART                 1125
#define IDC_G_OPEN_ON_START             1126
#define IDC_G_NOTIFY                    1127
#define IDC_G_LOG                       1128
#define IDC_G_OPEN_LOG                  1129

// Thresholds page: one block of five controls per button.
//
// The rows are BASE + (int)MouseButton, and the .rc spells the resulting numbers
// out as literals because a dialog resource cannot do arithmetic. Keep the two in
// step: the enum order is never reordered (mouse_hook.h), so 1210..1216 is
// left, right, middle, side 1, side 2, wheel, horizontal wheel.
#define IDC_T_MON_BASE                  1210 // checkbox: filter this button
#define IDC_T_SLIDER_BASE               1230 // trackbar: 1..200 ms
#define IDC_T_VALUE_BASE                1250 // read-only text: "50 ms"
#define IDC_T_MINUS_BASE                1270 // -5 ms
#define IDC_T_PLUS_BASE                 1290 // +5 ms

#define IDC_T_HINT                      1200 // one line: what the number means
// The three presets the tray offers, as buttons under the seven rows. They fill the
// draft (the sliders) instead of applying at once: in a window with an OK button, a
// preset is an edit, and a half-applied preset mixed with a pending draft is exactly
// the state this window exists to avoid.
#define IDC_T_PRESET_LABEL              1300
#define IDC_T_PRESET_DEFAULT            1301
#define IDC_T_PRESET_OFFICE             1302
#define IDC_T_PRESET_STRICT             1303
#define IDC_T_RELEASE_LABEL             1310
#define IDC_T_RELEASE                   1311
#define IDC_T_DRAG_LABEL                1312
#define IDC_T_DRAG                      1313
#define IDC_T_HYBRID                    1314

// Program list page (white list / black list): the shared mode group, the list and
// the three actions. The same ids live on both pages on purpose - the page reads
// one ContextMode from its window data, so a single dialog procedure serves both.
#define IDC_CX_HINT                     1340
#define IDC_CX_MODE_ALL                 1341
#define IDC_CX_MODE_WHITE               1342
#define IDC_CX_MODE_BLACK               1343
#define IDC_CX_LIST                     1344
#define IDC_CX_ADD_CURRENT              1345
#define IDC_CX_ADD_FILE                 1346
#define IDC_CX_REMOVE                   1347
#define IDC_CX_FOREGROUND               1348

// Learning page: the switch, the button picker, the chart and its two actions.
#define IDC_L_ENABLE                    1360
#define IDC_L_BUTTON_LABEL              1361 // "button" -- the combo's label
#define IDC_L_BUTTON                    1362 // which button's histogram is shown
#define IDC_L_SAMPLES                   1363 // "Samples 214 (chatter 12 / clicks 202)"
#define IDC_L_VALUES                    1364 // "Current 50 ms, suggested 58 ms"
#define IDC_L_CHART                     1365 // owner-draw: the two histograms
#define IDC_L_CHATTER                   1366 // legend line for the upper row
#define IDC_L_CLICKS                    1367 // legend line for the lower row
#define IDC_L_SHADOW                    1368 // "With 58 ms: 2 more blocked, 0 kept"
#define IDC_L_ADOPT                     1369
#define IDC_L_CLEAR                     1370

// Diagnostics page: the summary block, the live log and its two buttons.
#define IDC_D_STATS                     1320
#define IDC_D_LOG_HDR                   1321
#define IDC_D_LOG                       1322
#define IDC_D_EXPORT                    1323
#define IDC_D_RESTORE                   1324
#define IDC_D_RESET_STATS               1325

// Help windows
#define IDC_VERSION_NOTES               1039
#define IDC_LOG_HELP                    1040
#define IDC_HELP_TITLE                  1041
#define IDC_HELP_TEXT                   1042
#define IDC_HELP_CLOSE                  1043

// Status bar at the bottom of the check-up window
#define IDC_STATUSBAR                   1044

// Next default values for new objects
// 
#ifdef APSTUDIO_INVOKED
#ifndef APSTUDIO_READONLY_SYMBOLS
#define _APS_NEXT_RESOURCE_VALUE        105
#define _APS_NEXT_COMMAND_VALUE         40001
#define _APS_NEXT_CONTROL_VALUE         1039
#define _APS_NEXT_SYMED_VALUE           101
#endif
#endif
