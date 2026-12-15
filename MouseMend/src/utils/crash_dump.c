#define _CRT_SECURE_NO_WARNINGS
#include "crash_dump.h"
#include "../core/block_log.h"
#include <windows.h>
#include <dbghelp.h>
#include <strsafe.h>

// dbghelp is resolved at run time instead of being linked. Linking it statically
// would turn a missing DLL into a start-up failure, and no diagnostic feature is
// allowed to be the reason the program refuses to start.
typedef BOOL(WINAPI *MiniDumpWriteDumpFn)(
	HANDLE process,
	DWORD process_id,
	HANDLE file,
	MINIDUMP_TYPE dump_type,
	PMINIDUMP_EXCEPTION_INFORMATION exception_param,
	PMINIDUMP_USER_STREAM_INFORMATION user_stream_param,
	PMINIDUMP_CALLBACK_INFORMATION callback_param);

static bool g_installed;
static CrashReportCollectFn g_collector;

// Guards against a fault inside the handler itself
//
// LoadLibraryW takes the loader lock, and a damaged heap can fault inside it.
// That second fault calls this filter again, which would try to load the DLL
// again, and the recursion ends where the stack does. The first thread in owns
// the handler; everyone else - including a re-entry from the same thread -
// declines. InterlockedExchange is safe without a CRT.
static volatile LONG g_handling = 0;

// Write the minidump into the given folder
//
// Producing the dump costs one file handle and no memory, so a process that is
// already damaged can still manage it. A zero byte file is deleted again: it
// would look like a usable dump and waste a round trip.
static bool write_dump_to_unguarded(const wchar_t *directory, const EXCEPTION_POINTERS *info,
									wchar_t *path, size_t path_count)
{
	if (!directory || !directory[0] || !path || path_count == 0)
		return false;

	SYSTEMTIME stamp;
	GetLocalTime(&stamp);

	// The crash may well be the first time anything is written here
	CreateDirectoryW(directory, NULL);

	if (FAILED(StringCchPrintfW(path, path_count,
								L"%s\\crash_%04u%02u%02u_%02u%02u%02u.dmp",
								directory,
								(unsigned)stamp.wYear, (unsigned)stamp.wMonth,
								(unsigned)stamp.wDay, (unsigned)stamp.wHour,
								(unsigned)stamp.wMinute, (unsigned)stamp.wSecond)))
		return false;

	HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
							  FILE_ATTRIBUTE_NORMAL, NULL);

	if (file == INVALID_HANDLE_VALUE)
		return false;

	// Loaded from System32 by absolute path.
	//
	// A plain LoadLibraryW("dbghelp.dll") respects the search order, and any
	// product that already pulled a copy into the process wins: a real dump from
	// the field listed the input method's bundled dbghelp.dll, and the file it
	// produced held a single thread. The system copy is the only one that
	// understands the running build.
	wchar_t system_directory[SUPPORT_PATH_CHARS];
	wchar_t library_path[SUPPORT_PATH_CHARS];
	HMODULE library = NULL;

	if (GetSystemDirectoryW(system_directory, ARRAYSIZE(system_directory)) > 0 &&
		SUCCEEDED(StringCchPrintfW(library_path, ARRAYSIZE(library_path),
								   L"%s\\dbghelp.dll", system_directory)))
	{
		library = LoadLibraryExW(library_path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	}

	bool written = false;

	if (library)
	{
		MiniDumpWriteDumpFn write_minidump =
			(MiniDumpWriteDumpFn)(void *)GetProcAddress(library, "MiniDumpWriteDump");

		if (write_minidump)
		{
			MINIDUMP_EXCEPTION_INFORMATION exception_info;
			exception_info.ThreadId = GetCurrentThreadId();
			exception_info.ExceptionPointers = (PEXCEPTION_POINTERS)info;
			exception_info.ClientPointers = FALSE;

			// MiniDumpNormal keeps the package small enough to attach to a forum
			// post. It still carries every thread's stack and the module list,
			// which is what identifies the faulting function; the heap contents
			// a larger dump would add are not worth a file nobody can upload.
			written = write_minidump(GetCurrentProcess(), GetCurrentProcessId(), file,
									 MiniDumpNormal, &exception_info, NULL, NULL) != FALSE;
		}

		// Not unloaded: the process is going away and the loader lock is a
		// hostile place to be during a crash
	}

	CloseHandle(file);

	if (!written)
	{
		DeleteFileW(path);
		return false;
	}

	return true;
}

// Write the dump, and survive dbghelp failing at it.
//
// Field evidence (issue #4, Windows 7 SP1 x64): the hang watchdog decided a
// sleeping machine was wedged, called the dump writer, and dbghelp faulted
// inside itself with 0xC0000005. Nothing caught it, so the fault became the
// process's death - a diagnostic feature turned into the crash it was supposed
// to document. The text report never got written because it came after the dump.
//
// A dump is a bonus. The text is the part that says what happened, so a dump
// that cannot be produced must cost nothing but the dump.
static bool write_dump_to(const wchar_t *directory, const EXCEPTION_POINTERS *info,
						  wchar_t *path, size_t path_count)
{
	__try
	{
		return write_dump_to_unguarded(directory, info, path, path_count);
	}
	// C6320: the catch-all IS the point. dbghelp faulting inside itself is the
	// failure issue #4 recorded; a narrower filter would let that fault through
	// and turn a diagnostic into the crash. The analyser cannot tell deliberate
	// containment from masking, so the suppression is local and carries this note.
#pragma warning(suppress : 6320)
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		// A half written file looks like a usable dump in a folder listing, and
		// the user cannot tell it apart from a good one
		if (path && path_count > 0)
		{
			if (path[0])
				DeleteFileW(path);

			path[0] = L'\0';
		}

		return false;
	}
}

// Last resort: keep the dump where the previous versions put it, which is worse
// than a bundle but better than nothing.
static void move_dump_next_to_log(const wchar_t *dump)
{
	wchar_t directory[MAX_PATH];
	if (!block_log_describe_directory(directory, ARRAYSIZE(directory)))
		return;

	CreateDirectoryW(directory, NULL);

	const wchar_t *name = wcsrchr(dump, L'\\');
	name = (name && name[1]) ? name + 1 : dump;

	wchar_t target[SUPPORT_PATH_CHARS];
	if (FAILED(StringCchPrintfW(target, ARRAYSIZE(target), L"%s\\%s", directory, name)))
		return;

	MoveFileExW(dump, target, MOVEFILE_REPLACE_EXISTING);
}

static LONG WINAPI crash_dump_filter(EXCEPTION_POINTERS *info)
{
	// Only the first entry writes. A fault raised inside the handler (a damaged
	// heap during LoadLibrary, say) arrives here again and is passed straight on.
	if (InterlockedExchange(&g_handling, 1) != 0)
		return EXCEPTION_CONTINUE_SEARCH;

	// The dump is staged in %TEMP% and only survives when the bundle cannot be
	// written: the user asked for one file, and an empty Log folder appearing
	// next to a program that never logs anything is just confusing.
	// Static: the exception filter may be running on a stack that is itself the
	// reason for the crash. The re-entry guard makes these exclusive.
	static wchar_t temp[SUPPORT_PATH_CHARS];
	DWORD temp_length = GetTempPathW(ARRAYSIZE(temp), temp);

	static wchar_t dump[SUPPORT_PATH_CHARS];
	dump[0] = L'\0';

	bool have_dump = temp_length > 0 && temp_length < ARRAYSIZE(temp) &&
					 write_dump_to(temp, info, dump, ARRAYSIZE(dump));

	// A text report is worth producing even when the dump failed: it is the part
	// that says what the program was doing.
	if (g_collector)
	{
		static SupportReport report;
		g_collector(&report);

		report.crashed = true;

		if (info && info->ExceptionRecord)
		{
			report.exception_code = info->ExceptionRecord->ExceptionCode;
			report.exception_address =
				(uint64_t)(uintptr_t)info->ExceptionRecord->ExceptionAddress;

			support_bundle_describe_address(report.exception_address,
											report.faulting_module,
											ARRAYSIZE(report.faulting_module),
											&report.faulting_offset);
		}

		static wchar_t bundle[SUPPORT_PATH_CHARS];

		if (support_bundle_write(&report, have_dump ? dump : NULL,
								 bundle, ARRAYSIZE(bundle)))
		{
			if (have_dump)
				DeleteFileW(dump);
		}
		else if (have_dump)
		{
			move_dump_next_to_log(dump);
		}
	}
	else if (have_dump)
	{
		move_dump_next_to_log(dump);
	}

	// Let Windows handle the crash as it always did: the report is a bonus, not a
	// change in what the user sees.
	return EXCEPTION_CONTINUE_SEARCH;
}

void crash_dump_set_report_collector(CrashReportCollectFn collector)
{
	g_collector = collector;
}

void crash_dump_install(void)
{
	if (g_installed)
		return;

	g_installed = true;
	SetUnhandledExceptionFilter(crash_dump_filter);
}

bool crash_dump_write_current(wchar_t *path, size_t path_count)
{
	if (!path || path_count == 0)
		return false;

	path[0] = L'\0';

	wchar_t temp[SUPPORT_PATH_CHARS];
	DWORD length = GetTempPathW(ARRAYSIZE(temp), temp);

	if (length == 0 || length >= ARRAYSIZE(temp))
		return false;

	// No exception record: this is a hang, not a fault. The dump still carries
	// every thread's stack, which is the only thing that says where a hang is.
	return write_dump_to(temp, NULL, path, path_count);
}
