#include "block_log.h"
#include <stdio.h>
#include <wchar.h>
#include <strsafe.h>

// Number of 100 ns units in one millisecond
#define LOG_FILETIME_UNITS_PER_MS 10000ULL

// MAX_PATH is not enough for a Chinese account name in a deep profile folder.
#define BLOCK_LOG_PATH_CHARS 1024

// Initialize the queue
bool block_log_init(BlockLogQueue *queue)
{
	if (!queue)
		return false;

	queue->head = 0;
	queue->count = 0;
	queue->dropped = 0;

	// Ready is set last: cleanup() keys off it, and a queue whose critical
	// section was never initialised must not be treated as usable.
	InitializeCriticalSection(&queue->cs);
	queue->ready = true;
	return true;
}

// Release the queue
void block_log_cleanup(BlockLogQueue *queue)
{
	if (!queue || !queue->ready)
		return;

	DeleteCriticalSection(&queue->cs);
	queue->ready = false;
}

// Queue one blocked event
bool block_log_push(BlockLogQueue *queue, MouseButton button, bool is_down,
					uint64_t elapsed_ms, const DebounceDecision *decision,
					uint64_t dwell_us, bool has_dwell, const wchar_t *process)
{
	if (!queue || !queue->ready || !decision)
		return false;

	if (button < 0 || button >= MOUSE_BUTTON_COUNT)
		return false;

	EnterCriticalSection(&queue->cs);

	// Full: drop the oldest entry, the newest information is the useful one
	if (queue->count == BLOCK_LOG_RING_SIZE)
	{
		queue->head = (queue->head + 1) % BLOCK_LOG_RING_SIZE;
		queue->count--;
		queue->dropped++;
	}

	BlockLogEntry *slot = &queue->entries[(queue->head + queue->count) % BLOCK_LOG_RING_SIZE];
	slot->elapsed_ms = elapsed_ms;
	slot->button = button;
	slot->is_down = is_down;
	slot->threshold_ms = decision->threshold_ms;
	slot->elapsed_us = decision->elapsed_us;
	slot->reason = decision->reason;
	slot->previous_was_chatter = decision->previous_was_chatter;
	slot->first_event = decision->first_event;
	slot->deferred = decision->deferred;
	slot->dwell_us = dwell_us;
	slot->has_dwell = has_dwell;

	// The name is copied, not stored as a pointer: the caller builds it on the
	// hook's stack and it is gone long before the UI thread drains this slot.
	// StringCchCopyNW is plain code, no API call, so it is safe on the hook.
	slot->process[0] = L'\0';

	if (process && process[0])
		StringCchCopyNW(slot->process, ARRAYSIZE(slot->process), process, ARRAYSIZE(slot->process) - 1);

	queue->count++;

	LeaveCriticalSection(&queue->cs);
	return true;
}

// Dequeue the oldest event
bool block_log_pop(BlockLogQueue *queue, BlockLogEntry *entry)
{
	if (!queue || !entry || !queue->ready)
		return false;

	bool available = false;

	EnterCriticalSection(&queue->cs);

	if (queue->count > 0)
	{
		*entry = queue->entries[queue->head];
		queue->head = (queue->head + 1) % BLOCK_LOG_RING_SIZE;
		queue->count--;
		available = true;
	}

	LeaveCriticalSection(&queue->cs);
	return available;
}

// Number of events dropped because the queue was full
uint32_t block_log_dropped(BlockLogQueue *queue)
{
	if (!queue || !queue->ready)
		return 0;

	EnterCriticalSection(&queue->cs);
	uint32_t dropped = queue->dropped;
	LeaveCriticalSection(&queue->cs);

	return dropped;
}

// Number of queued events
int block_log_count(BlockLogQueue *queue)
{
	if (!queue || !queue->ready)
		return 0;

	EnterCriticalSection(&queue->cs);
	int count = queue->count;
	LeaveCriticalSection(&queue->cs);

	return count;
}

// Stable, language independent name used in the log file
const char *block_log_button_slug(MouseButton button)
{
	switch (button)
	{
	case MOUSE_BUTTON_LEFT:
		return "left";
	case MOUSE_BUTTON_RIGHT:
		return "right";
	case MOUSE_BUTTON_MIDDLE:
		return "middle";
	case MOUSE_BUTTON_X1:
		return "x1";
	case MOUSE_BUTTON_X2:
		return "x2";
	case MOUSE_BUTTON_WHEEL:
		return "wheel";
	case MOUSE_BUTTON_HWHEEL:
		return "hwheel";
	default:
		return "unknown";
	}
}

// Convert "base + elapsed" into a broken down local time
static bool elapsed_to_systemtime(uint64_t elapsed_ms, const SYSTEMTIME *base, SYSTEMTIME *out)
{
	if (!base || !out)
		return false;

	FILETIME file_time;
	if (!SystemTimeToFileTime(base, &file_time))
		return false;

	ULARGE_INTEGER value;
	value.LowPart = file_time.dwLowDateTime;
	value.HighPart = file_time.dwHighDateTime;
	value.QuadPart += elapsed_ms * LOG_FILETIME_UNITS_PER_MS;

	file_time.dwLowDateTime = value.LowPart;
	file_time.dwHighDateTime = value.HighPart;

	return FileTimeToSystemTime(&file_time, out) != 0;
}

// Format the local date of an entry as YYYYMMDD
bool block_log_format_day(uint64_t elapsed_ms, const SYSTEMTIME *base,
						  wchar_t *buffer, size_t buffer_count)
{
	if (!buffer || buffer_count == 0)
		return false;

	buffer[0] = L'\0';

	SYSTEMTIME stamp;
	if (!elapsed_to_systemtime(elapsed_ms, base, &stamp))
		return false;

	return SUCCEEDED(StringCchPrintfW(buffer, buffer_count, L"%04u%02u%02u",
									  (unsigned)stamp.wYear, (unsigned)stamp.wMonth, (unsigned)stamp.wDay));
}

// Format a complete log line, including the trailing CRLF
bool block_log_format_line(const BlockLogEntry *entry, const SYSTEMTIME *base,
						   wchar_t *buffer, size_t buffer_count)
{
	if (!entry || !buffer || buffer_count == 0)
		return false;

	buffer[0] = L'\0';

	SYSTEMTIME stamp;
	if (!elapsed_to_systemtime(entry->elapsed_ms, base, &stamp))
		return false;

	// The dwell field is written as "dwell=-" when there is no press to measure, so
	// the column count stays the same on every line - a row that lost a column would
	// shift every value after it inside a spreadsheet.
	wchar_t dwell_field[32];

	if (entry->has_dwell)
		StringCchPrintfW(dwell_field, ARRAYSIZE(dwell_field), L"dwell_us=%I64u",
						 (unsigned long long)entry->dwell_us);
	else
		StringCchCopyW(dwell_field, ARRAYSIZE(dwell_field), L"dwell=-");

	// %s is the wide program name here (this is the wide printf; %S is the narrow
	// one, which is what the slug and the direction below use). "-" rather than an
	// empty field keeps the tab count identical on every line, which is what makes
	// the file readable in Excel and greppable from a script.
	//
	// The columns after the threshold were appended in 2.9.2, never inserted: a file
	// written by an older build stays readable, and the older five columns keep
	// their positions.
	return SUCCEEDED(StringCchPrintfW(
		buffer, buffer_count,
		L"%04u-%02u-%02u %02u:%02u:%02u.%03u\t%s\t%S\t%S\tthreshold=%ums\t"
		L"elapsed_us=%I64u\treason=%S\tchatter=%S\tfirst=%S\tdefer=%S\t%s\r\n",
		(unsigned)stamp.wYear, (unsigned)stamp.wMonth, (unsigned)stamp.wDay,
		(unsigned)stamp.wHour, (unsigned)stamp.wMinute, (unsigned)stamp.wSecond,
		(unsigned)stamp.wMilliseconds,
		entry->process[0] ? entry->process : L"-",
		block_log_button_slug(entry->button),
		entry->is_down ? "pressed" : "released",
		(unsigned)entry->threshold_ms,
		(unsigned long long)entry->elapsed_us,
		block_log_reason_slug(entry->reason),
		entry->previous_was_chatter ? "yes" : "no",
		entry->first_event ? "yes" : "no",
		entry->deferred ? "yes" : "no",
		dwell_field));
}

// Stable name for the verdict's reason
//
// One word per enum value, in English and never translated: the file is opened by
// scripts as often as by a person, and a column whose vocabulary changes with the
// UI language is not a column. "unknown" is the fail-safe for a value this build
// does not know, which is what a forward-compatible reader needs anyway.
const char *block_log_reason_slug(DebounceReason reason)
{
	switch (reason)
	{
	case DEBOUNCE_REASON_PASS:
		return "pass";
	case DEBOUNCE_REASON_BLOCK_THRESHOLD:
		return "threshold";
	case DEBOUNCE_REASON_BLOCK_DEFERRING:
		return "deferring";
	case DEBOUNCE_REASON_BLOCK_RELEASE:
		return "release";
	case DEBOUNCE_REASON_BLOCK_WHEEL_REVERSAL:
		return "wheel";
	case DEBOUNCE_REASON_DEFER_RELEASE:
		return "defer";
	case DEBOUNCE_REASON_IGNORE_INJECTED:
		return "injected";
	case DEBOUNCE_REASON_IGNORE_UNMONITORED:
		return "unmonitored";
	case DEBOUNCE_REASON_IGNORE_WHEEL_ZERO:
		return "wheelzero";
	default:
		return "unknown";
	}
}

// Create a directory, treating "already exists" as success
static bool ensure_directory(const wchar_t *path)
{
	if (!path || !path[0])
		return false;

	if (CreateDirectoryW(path, NULL))
		return true;

	DWORD error = GetLastError();
	if (error == ERROR_ALREADY_EXISTS)
	{
		DWORD attributes = GetFileAttributesW(path);
		return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
	}

	return false;
}

// Resolve and create the log directory
//
// DEFERRED, written down here so it is not lost - see the design plan, item #6
// (live log, section 2.6):
//
// "Next to the executable, else %LOCALAPPDATA%" is right for a portable copy and
// wrong for one in Program Files. This program ships no manifest, so a 32 bit
// build that cannot write next to the exe is redirected by UAC virtualization
// into %LOCALAPPDATA%\VirtualStore\...: the write succeeds, the file exists, and
// the folder the user was pointed at stays empty. The 64 bit build never
// virtualizes (virtualization is a 32 bit feature), which is why testing on the
// usual build would not show it.
//
// When #6 adds an export for the live log, decide the default here: keep
// "portable first" but detect the redirect (compare where the file really landed
// with where it was asked to go), or move the default to %LOCALAPPDATA% and make
// the exe adjacent folder an explicit option. Until then, do not paper over it in
// the UI: a wrong path is better than a path that silently means something else.
bool block_log_resolve_directory(wchar_t *buffer, size_t buffer_count)
{
	if (!buffer || buffer_count == 0)
		return false;

	buffer[0] = L'\0';

	wchar_t candidate[BLOCK_LOG_PATH_CHARS];

	// Preferred location: next to the executable, so the user can find and delete it
	DWORD length = GetModuleFileNameW(NULL, candidate, ARRAYSIZE(candidate));
	if (length > 0 && length < ARRAYSIZE(candidate))
	{
		wchar_t *last_separator = wcsrchr(candidate, L'\\');
		if (last_separator)
		{
			*last_separator = L'\0';

			wchar_t directory[BLOCK_LOG_PATH_CHARS];
			if (SUCCEEDED(StringCchPrintfW(directory, ARRAYSIZE(directory), L"%s\\%s", candidate, BLOCK_LOG_DIR_NAME)) &&
				ensure_directory(directory))
			{
				return SUCCEEDED(StringCchCopyW(buffer, buffer_count, directory));
			}
		}
	}

	// Fallback: the executable folder is read-only (Program Files, locked USB stick)
	wchar_t local_app_data[BLOCK_LOG_PATH_CHARS];
	DWORD env_length = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app_data, ARRAYSIZE(local_app_data));
	if (env_length == 0 || env_length >= ARRAYSIZE(local_app_data))
		return false;

	wchar_t base[BLOCK_LOG_PATH_CHARS];
	if (FAILED(StringCchPrintfW(base, ARRAYSIZE(base), L"%s\\MouseMend", local_app_data)))
		return false;

	if (!ensure_directory(base))
		return false;

	wchar_t directory[BLOCK_LOG_PATH_CHARS];
	if (FAILED(StringCchPrintfW(directory, ARRAYSIZE(directory), L"%s\\%s", base, BLOCK_LOG_DIR_NAME)))
		return false;

	if (!ensure_directory(directory))
		return false;

	return SUCCEEDED(StringCchCopyW(buffer, buffer_count, directory));
}

// Describe where the history would be written, without creating anything
// Diagnostics and support must be able to report the path without leaving a
// stray folder behind on a machine that never enabled the feature.
bool block_log_describe_directory(wchar_t *buffer, size_t buffer_count)
{
	if (!buffer || buffer_count == 0)
		return false;

	buffer[0] = L'\0';

	wchar_t candidate[BLOCK_LOG_PATH_CHARS];
	DWORD length = GetModuleFileNameW(NULL, candidate, ARRAYSIZE(candidate));

	if (length > 0 && length < ARRAYSIZE(candidate))
	{
		wchar_t *last_separator = wcsrchr(candidate, L'\\');
		if (last_separator)
		{
			*last_separator = L'\0';
			return SUCCEEDED(StringCchPrintfW(buffer, buffer_count, L"%s\\%s", candidate, BLOCK_LOG_DIR_NAME));
		}
	}

	wchar_t local_app_data[BLOCK_LOG_PATH_CHARS];
	DWORD env_length = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app_data, ARRAYSIZE(local_app_data));
	if (env_length == 0 || env_length >= ARRAYSIZE(local_app_data))
		return false;

	return SUCCEEDED(StringCchPrintfW(buffer, buffer_count, L"%s\\MouseMend\\%s", local_app_data, BLOCK_LOG_DIR_NAME));
}

// Append entries to today's file, one open for the whole batch
size_t block_log_write_many(const wchar_t *directory, const SYSTEMTIME *base,
							const BlockLogEntry *entries, size_t count)
{
	if (!directory || !directory[0] || !base || !entries || count == 0)
		return 0;

	// Recreate the directory once per batch: the user is allowed to delete the
	// folder at any time and the option must keep working afterwards.
	if (!ensure_directory(directory))
		return 0;

	FILE *file = NULL;
	wchar_t open_day[16] = {0};
	size_t written = 0;

	for (size_t i = 0; i < count; i++)
	{
		wchar_t day[16];

		if (!block_log_format_day(entries[i].elapsed_ms, base, day, ARRAYSIZE(day)))
			continue;

		// A batch that straddles midnight writes to two files, so the day is
		// compared per entry rather than assumed constant
		if (!file || wcscmp(open_day, day) != 0)
		{
			if (file)
				fclose(file);

			file = NULL;

			wchar_t path[BLOCK_LOG_PATH_CHARS];

			if (FAILED(StringCchPrintfW(path, ARRAYSIZE(path), L"%s\\%s.log", directory, day)))
				continue;

			// A header makes the file readable for a non-technical user without
			// breaking the stable column layout that scripts and Excel rely on
			bool new_file = (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES);

			if (_wfopen_s(&file, path, L"ab") != 0)
			{
				file = NULL;
				continue;
			}

			if (new_file)
			{
				// The byte order mark is what makes Excel read the file as UTF-8
				// instead of the ANSI code page. It only became necessary when the
				// program column was added: a Chinese exe name (微信.exe) is the
				// first non-ASCII thing this file has ever contained. It sits before
				// the header line, so a script that skips "# " lines is unaffected.
				static const char BOM[] = "\xEF\xBB\xBF";
				fwrite(BOM, 1, sizeof(BOM) - 1, file);

				static const char HEADER[] =
					"# time\tprogram\tbutton\tevent\tthreshold\telapsed_us\treason\tchatter\tfirst\tdefer\tdwell_us\r\n";
				fwrite(HEADER, 1, sizeof(HEADER) - 1, file);
			}

			StringCchCopyW(open_day, ARRAYSIZE(open_day), day);
		}

		wchar_t line[256];

		if (!block_log_format_line(&entries[i], base, line, ARRAYSIZE(line)))
			continue;

		// Written as UTF-8 with a byte order mark (added above when the file is
		// created): the program name may be Chinese, and the BOM is what tells
		// Notepad and Excel which of the two it is. The columns themselves stay
		// tab separated ASCII, so a script can still split on tabs.
		char utf8[512];
		int bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8) - 1, NULL, NULL);

		if (bytes <= 1)
			continue;

		if (fwrite(utf8, 1, (size_t)(bytes - 1), file) != (size_t)(bytes - 1))
			continue;

		written++;
	}

	if (file && fclose(file) != 0)
	{
		// stdio holds the last block in a buffer until close, so a full disk shows
		// up here and not at fwrite. Claiming success would make the counter in
		// the interface disagree with the file the user opens.
		return 0;
	}

	return written;
}

// Append one entry to today's file
bool block_log_write(const wchar_t *directory, const SYSTEMTIME *base, const BlockLogEntry *entry)
{
	return block_log_write_many(directory, base, entry, 1) == 1;
}

// Whether a file name is one of ours: exactly eight digits and .log
static bool is_day_file(const wchar_t *name)
{
	if (!name || wcslen(name) != 12)
		return false;

	for (int i = 0; i < 8; i++)
	{
		if (name[i] < L'0' || name[i] > L'9')
			return false;
	}

	return _wcsicmp(name + 8, L".log") == 0;
}

// Delete day files older than keep_days
bool block_log_prune(const wchar_t *directory, uint32_t keep_days)
{
	if (!directory || !directory[0] || keep_days == 0)
		return false;

	wchar_t pattern[512];
	if (FAILED(StringCchPrintfW(pattern, ARRAYSIZE(pattern), L"%s\\????????.log", directory)))
		return false;

	// The cutoff is built from the file name, not from the file's timestamp: a
	// folder copied to another machine keeps its names and loses its times, and a
	// retention rule that then keeps files forever is worse than no rule.
	SYSTEMTIME now;
	GetLocalTime(&now);

	FILETIME now_file_time;
	if (!SystemTimeToFileTime(&now, &now_file_time))
		return false;

	ULONGLONG cutoff = ((ULONGLONG)now_file_time.dwHighDateTime << 32) | now_file_time.dwLowDateTime;
	const ULONGLONG day = 24ull * 60ull * 60ull * 10000000ull;

	cutoff = (cutoff > day * keep_days) ? cutoff - day * keep_days : 0;

	WIN32_FIND_DATAW data;
	HANDLE find = FindFirstFileW(pattern, &data);

	if (find == INVALID_HANDLE_VALUE)
		return GetLastError() == ERROR_FILE_NOT_FOUND;

	bool ok = true;

	do
	{
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;

		if (!is_day_file(data.cFileName))
			continue;

		SYSTEMTIME file_day;
		ZeroMemory(&file_day, sizeof(file_day));
		file_day.wYear = (WORD)((data.cFileName[0] - L'0') * 1000 + (data.cFileName[1] - L'0') * 100 +
								(data.cFileName[2] - L'0') * 10 + (data.cFileName[3] - L'0'));
		file_day.wMonth = (WORD)((data.cFileName[4] - L'0') * 10 + (data.cFileName[5] - L'0'));
		file_day.wDay = (WORD)((data.cFileName[6] - L'0') * 10 + (data.cFileName[7] - L'0'));

		FILETIME file_time;
		ULONGLONG stamp = 0;

		if (SystemTimeToFileTime(&file_day, &file_time))
			stamp = ((ULONGLONG)file_time.dwHighDateTime << 32) | file_time.dwLowDateTime;

		// A name that does not parse as a date is left alone: it is not ours to
		// delete, and guessing is how a retention rule eats something important.
		if (stamp != 0 && stamp < cutoff)
		{
			wchar_t path[512];

			if (SUCCEEDED(StringCchPrintfW(path, ARRAYSIZE(path), L"%s\\%s", directory, data.cFileName)))
			{
				if (!DeleteFileW(path))
					ok = false;
			}
		}
	} while (FindNextFileW(find, &data));

	FindClose(find);
	return ok;
}

// Describe the columns next to the data, once
bool block_log_write_schema_note(const wchar_t *directory)
{
	if (!directory || !directory[0])
		return false;

	wchar_t path[512];
	if (FAILED(StringCchPrintfW(path, ARRAYSIZE(path), L"%s\\%s", directory, BLOCK_LOG_SCHEMA_NAME)))
		return false;

	if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
		return true;

	FILE *file = NULL;
	if (_wfopen_s(&file, path, L"wb") != 0 || !file)
		return false;

	// Plain text, tab-free, one paragraph per question. The column *names* live in
	// the header line of every data file, so this note only explains what the
	// interesting ones mean - a second list of names would be a second thing to keep
	// in sync.
	static const char NOTE[] =
		"MouseMend click log\r\n"
		"\r\n"
		"One file per local day, named YYYYMMDD.log, UTF-8 with a byte order mark,\r\n"
		"tab separated, one event per line. Files older than 30 days are deleted at\r\n"
		"start-up. The first line of every file names the columns.\r\n"
		"\r\n"
		"elapsed_us  the interval the verdict compared, in microseconds. This is the\r\n"
		"            measurement the decision used, so it is the number to look at when\r\n"
		"            asking whether a threshold was the right one.\r\n"
		"\r\n"
		"reason      why the event was blocked, or why it was held back:\r\n"
		"            threshold  the press came too soon after the previous event\r\n"
		"            release    the release belongs to a press that was already blocked\r\n"
		"            deferring   a press arrived while a drag release was still held\r\n"
		"            wheel      a wheel reversal inside the threshold\r\n"
		"            defer      a release held back on purpose (Smart Drag)\r\n"
		"\r\n"
		"chatter     yes when the press before this one lasted under 12 ms, i.e. was\r\n"
		"            classified as a bounce. A row that looks wrong is often explained by\r\n"
		"            this column, not by the threshold.\r\n"
		"\r\n"
		"first       yes when there was no earlier event of this button to compare\r\n"
		"            against. Such a row can never be a bounce.\r\n"
		"\r\n"
		"defer       yes when this release was held back and re-injected later.\r\n"
		"\r\n"
		"dwell_us    how long the press behind this row lasted, in microseconds - the\r\n"
		"            number the 12 ms chatter rule reads. On a press row it belongs to\r\n"
		"            the press before this one; on a release row it is this press.\r\n"
		"            '-' means there was no press to measure.\r\n"
		"\r\n"
		"列含义：时间 / 程序 / 按键 / 按下或抬起 / 当时的阈值(ms) / 判定实际比较的间隔(微秒) /\r\n"
		"判定原因 / 上一次按下是否被判为抖动 / 是否为该按键的第一个事件 / 抬起是否被有意暂扣。\r\n"
		"reason 取值：threshold 太快 / release 属于被拦下的按下 / deferring 拖拽释放未交还 /\r\n"
		"wheel 滚轮反向 / defer 有意暂扣。超过 30 天的文件在启动时删除。\r\n";

	fwrite(NOTE, 1, sizeof(NOTE) - 1, file);
	fclose(file);
	return true;
}
