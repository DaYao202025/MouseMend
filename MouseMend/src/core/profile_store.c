#include "profile_store.h"

#include "../utils/zip_writer.h"
#include <strsafe.h>
#include <string.h>

// Layout on disk
//
//   ProfileHeader (24 bytes)
//   uint32 counts[button][class][outcome][bucket]   - the histogram
//   uint32 samples[button][class]                    - the per class totals
//
// Plain little-endian uint32 through a byte buffer rather than fwrite of the
// struct: the struct has volatile members and compiler-chosen padding, and a file
// format that depends on either is a file format that breaks quietly when the
// compiler changes.
#pragma pack(push, 1)
typedef struct
{
	char magic[8];		   // "MMPROF\0\0"
	uint16_t version;	   // PROFILE_STORE_VERSION
	uint16_t header_bytes; // sizeof(ProfileHeader)
	uint32_t payload_bytes;
	uint32_t payload_crc; // zip_crc32 of the payload
	uint32_t reserved;
} ProfileHeader;
#pragma pack(pop)

#define PROFILE_MAGIC "MMPROF\0\0"

// About 28 KB: seven buttons, two classes, two outcomes, 256 buckets of uint32.
#define PROFILE_COUNT_WORDS (MOUSE_BUTTON_COUNT * SIGNAL_CLASS_COUNT * 2 * SIGNAL_RING_BUCKET_COUNT)
#define PROFILE_SAMPLE_WORDS (MOUSE_BUTTON_COUNT * SIGNAL_CLASS_COUNT)
#define PROFILE_PAYLOAD_BYTES ((PROFILE_COUNT_WORDS + PROFILE_SAMPLE_WORDS) * 4u)

// Static rather than on the stack: the caller is the UI thread, which also owns
// the settings window, and 28 KB of stack there is a needless risk. The save and
// load paths are never reentrant (both run on the UI thread).
static uint32_t g_payload[PROFILE_COUNT_WORDS + PROFILE_SAMPLE_WORDS];

static void put_u32(unsigned char *buffer, uint32_t value)
{
	buffer[0] = (unsigned char)(value & 0xFFu);
	buffer[1] = (unsigned char)((value >> 8) & 0xFFu);
	buffer[2] = (unsigned char)((value >> 16) & 0xFFu);
	buffer[3] = (unsigned char)((value >> 24) & 0xFFu);
}

static uint32_t get_u32(const unsigned char *buffer)
{
	return (uint32_t)buffer[0] | ((uint32_t)buffer[1] << 8) | ((uint32_t)buffer[2] << 16) |
		   ((uint32_t)buffer[3] << 24);
}

// Create one directory level, tolerating "already there"
static bool ensure_directory(const wchar_t *path)
{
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

bool profile_store_path(wchar_t *buffer, size_t buffer_count)
{
	if (!buffer || buffer_count == 0)
		return false;

	buffer[0] = L'\0';

	// Same source as the block log's fallback: LOCALAPPDATA, not SHGetFolderPath,
	// so both files agree on where "per user data" lives and neither pulls in a
	// shell dependency the program does not otherwise need.
	wchar_t local_app_data[512];
	DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app_data, ARRAYSIZE(local_app_data));
	if (length == 0 || length >= ARRAYSIZE(local_app_data))
		return false;

	wchar_t directory[512];
	if (FAILED(StringCchPrintfW(directory, ARRAYSIZE(directory), L"%s\\MouseMend", local_app_data)))
		return false;

	if (!ensure_directory(directory))
		return false;

	return SUCCEEDED(StringCchPrintfW(buffer, buffer_count, L"%s\\%s", directory, PROFILE_STORE_FILE_NAME));
}

bool profile_store_save_to(const SignalRing *ring, const wchar_t *path)
{
	if (!ring || !path || !path[0])
		return false;

	// Snapshot with the same readers the learning thread uses: an eventually
	// consistent copy is what the advice itself works from, so a save that
	// captures a click or two mid-flight changes nothing.
	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		for (int classification = 0; classification < SIGNAL_CLASS_COUNT; classification++)
		{
			for (int outcome = 0; outcome < 2; outcome++)
			{
				int base = ((button * SIGNAL_CLASS_COUNT + classification) * 2 + outcome) *
						   SIGNAL_RING_BUCKET_COUNT;

				for (uint32_t bucket = 1; bucket <= SIGNAL_RING_BUCKET_COUNT; bucket++)
				{
					g_payload[base + (int)bucket - 1] =
						signal_ring_bucket_value(ring, button, (SignalClass)classification,
												 outcome != 0, bucket);
				}
			}

			g_payload[PROFILE_COUNT_WORDS + button * SIGNAL_CLASS_COUNT + classification] =
				signal_ring_class_samples(ring, button, (SignalClass)classification);
		}
	}

	// Staged in the same folder as the target so the rename stays on one volume
	wchar_t temporary[512];
	if (FAILED(StringCchPrintfW(temporary, ARRAYSIZE(temporary), L"%s.tmp", path)))
		return false;

	HANDLE file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
							  FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;

	ProfileHeader header;
	memcpy(header.magic, PROFILE_MAGIC, sizeof(header.magic));
	header.version = (uint16_t)PROFILE_STORE_VERSION;
	header.header_bytes = (uint16_t)sizeof(ProfileHeader);
	header.payload_bytes = PROFILE_PAYLOAD_BYTES;
	header.payload_crc = zip_crc32(g_payload, PROFILE_PAYLOAD_BYTES);
	header.reserved = 0;

	bool ok = true;
	DWORD written = 0;

	if (!WriteFile(file, &header, sizeof(header), &written, NULL) || written != sizeof(header))
		ok = false;

	if (ok && (!WriteFile(file, g_payload, PROFILE_PAYLOAD_BYTES, &written, NULL) ||
			   written != PROFILE_PAYLOAD_BYTES))
		ok = false;

	// Flushed before the rename: a rename over a file whose contents are still in
	// the cache would leave the new name pointing at nothing after a power cut
	if (ok)
		ok = FlushFileBuffers(file) != FALSE;

	CloseHandle(file);

	if (!ok)
	{
		DeleteFileW(temporary);
		return false;
	}

	if (!MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING))
	{
		DeleteFileW(temporary);
		return false;
	}

	return true;
}

bool profile_store_load_from(SignalRing *ring, const wchar_t *path)
{
	if (!ring || !path || !path[0])
		return false;

	HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
							  FILE_ATTRIBUTE_NORMAL, NULL);

	if (file == INVALID_HANDLE_VALUE)
		return false; // First run, or the user deleted it: not an error

	ProfileHeader header;
	DWORD read = 0;

	// A read that fails is not a corrupt file.
	//
	// An anti-virus scanner, a backup tool or another copy of this program holding
	// the file open produces exactly the same error, and renaming the profile then
	// would destroy a perfectly good week of samples - the save ten minutes later
	// would write zeros over it. So a failed read leaves the file alone and just
	// means "try again next launch".
	if (!ReadFile(file, &header, sizeof(header), &read, NULL) || read != sizeof(header))
	{
		CloseHandle(file);
		return false;
	}

	bool known_format = memcmp(header.magic, PROFILE_MAGIC, sizeof(header.magic)) == 0 &&
						header.version == PROFILE_STORE_VERSION &&
						header.header_bytes == sizeof(ProfileHeader) &&
						header.payload_bytes == PROFILE_PAYLOAD_BYTES;

	bool ok = known_format;

	if (ok)
	{
		ok = ReadFile(file, g_payload, PROFILE_PAYLOAD_BYTES, &read, NULL) != FALSE &&
			 read == PROFILE_PAYLOAD_BYTES;
	}

	CloseHandle(file);

	if (!ok || zip_crc32(g_payload, PROFILE_PAYLOAD_BYTES) != header.payload_crc)
	{
		// Either the file does not validate (a short payload, a bad checksum - real
		// damage) or it was written by another version, whose buckets mean something
		// else. Both are handled the same way: keep the file, rename it. It is the
		// only evidence of what the switch did before, and deleting it would hide
		// both the damage and the older record from whoever looks next.
		wchar_t backup[512];
		if (SUCCEEDED(StringCchPrintfW(backup, ARRAYSIZE(backup), L"%s.bak", path)))
			MoveFileExW(path, backup, MOVEFILE_REPLACE_EXISTING);

		return false;
	}

	// Applied only after the whole payload validated, so a rejected file cannot
	// leave the ring half filled
	for (int button = 0; button < MOUSE_BUTTON_COUNT; button++)
	{
		for (int classification = 0; classification < SIGNAL_CLASS_COUNT; classification++)
		{
			for (int outcome = 0; outcome < 2; outcome++)
			{
				int base = ((button * SIGNAL_CLASS_COUNT + classification) * 2 + outcome) *
						   SIGNAL_RING_BUCKET_COUNT;

				for (uint32_t bucket = 1; bucket <= SIGNAL_RING_BUCKET_COUNT; bucket++)
				{
					InterlockedExchange(
						&ring->buckets[button][classification][outcome][bucket - 1],
						(LONG)g_payload[base + (int)bucket - 1]);
				}
			}

			InterlockedExchange(
				&ring->samples[button][classification],
				(LONG)g_payload[PROFILE_COUNT_WORDS + button * SIGNAL_CLASS_COUNT + classification]);
		}
	}

	return true;
}

bool profile_store_forget(void)
{
	wchar_t path[512];

	if (!profile_store_path(path, ARRAYSIZE(path)))
		return false;

	// A missing file is the desired end state, not a failure: the caller is
	// resetting, and "there was nothing to delete" is that outcome.
	if (DeleteFileW(path))
		return true;

	return GetLastError() == ERROR_FILE_NOT_FOUND;
}

bool profile_store_save(const SignalRing *ring)
{
	wchar_t path[512];

	if (!profile_store_path(path, ARRAYSIZE(path)))
		return false;

	return profile_store_save_to(ring, path);
}

bool profile_store_load(SignalRing *ring)
{
	wchar_t path[512];

	if (!profile_store_path(path, ARRAYSIZE(path)))
		return false;

	return profile_store_load_from(ring, path);
}
