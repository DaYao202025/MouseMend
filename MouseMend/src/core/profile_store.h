#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>

#include "signal_ring.h"

// Persisted learning state: the histograms the advice and the shadow evaluation
// are computed from, so "it learned" survives a restart.
//
// ---------------------------------------------------------------------------
// What is stored, and why not what the plan first described
//
// The plan sketched hourly aggregates (clicks / bounces / retries / near misses
// per hour, 1 KB per button). That is the right shape for a *trend* (CUSUM: "is
// this microswitch getting worse"), and the wrong shape for the thing that
// already exists: the advice reads the gap histogram, and an hourly counter
// cannot reproduce a histogram. Storing both would mean two representations of
// the same clicks that have to be kept consistent, for a feature (trend) that has
// not been designed yet.
//
// So this stores the histogram itself - 256 buckets x 2 classes x 2 outcomes x
// 7 buttons x 4 bytes, plus the per class sample counts: about 28 KB. The trend
// rows can be added later as *more file versions*, which is why the header
// carries a version and the payload is length-prefixed.
//
// ---------------------------------------------------------------------------
// Crash safety by rename, not by double buffering
//
// The plan suggested two header slots with sequence numbers, which is the right
// answer for a file that is appended to in place: the newest slot survives a
// torn write. This file is never edited in place - it is written to a temporary
// name and then renamed over the old one, and MoveFileExW with REPLACE_EXISTING
// is atomic on NTFS. A crash leaves either the old file or the new one, never a
// mixture, so the second slot would only be a second way to be wrong.
//
// The CRC still matters: it catches a truncated or bit-rotted file, and it is
// what makes "reject and start over" a decision rather than a guess.
//
// ---------------------------------------------------------------------------
// Privacy, and why this lives in %LOCALAPPDATA%
//
// The payload holds no coordinates, no program names, no timestamps - only how
// many gaps fell into which bucket, per button. It cannot reconstruct what the
// user did. It is still per-user data, so it goes to
// %LOCALAPPDATA%\MouseMend\profile.dat rather than next to the executable: the
// executable folder is subject to UAC virtualization (see the deferred note in
// block_log.c), and a read-only install folder would silently lose the file.
//
// Nothing is written while self-learning is off. Turning the switch off stops new
// data from being collected and saved; what is already on disk stays until the
// user deletes the file. Deleting it on the user's behalf would be worse: it is
// the only evidence of a failing switch they have, and it is theirs.

// Version 2: the buckets became real milliseconds. Version 1 was written while the
// interval came from the 15.6 ms tick, so its buckets 15/16/31 all stood for "one
// clock step" rather than for the width printed beside them. Mixing the two would
// make an old file look like a switch that bounces at 15 ms, which is exactly the
// number the advice reads. A version bump renames the old file to .bak (see the
// load path) and leaves the user with a fresh count.
#define PROFILE_STORE_VERSION 2u
#define PROFILE_STORE_FILE_NAME L"profile.dat"

// Load saved histograms into ring. A missing file is not an error (first run).
// A file that does not validate is renamed to .bak and ignored, never silently
// deleted: a corrupt file is evidence of something, and losing it teaches nobody.
bool profile_store_load(SignalRing *ring);

// Save ring. Writes to a temporary file and renames it into place, so a crash
// during the save cannot destroy the previous one.
bool profile_store_save(const SignalRing *ring);

// Resolve the full path (for the diagnostics report and for tests).
bool profile_store_path(wchar_t *buffer, size_t buffer_count);

// Delete the saved state. For an explicit reset only.
//
// It exists because the opposite of saving is not "stop saving": once the samples
// outlive the process, every in-memory clear has a question attached - does the
// user mean "start collecting again" or "forget what you learned"? Restore
// defaults answers "forget", so it has to remove the file too; otherwise the old
// data comes back on the next launch and the button looks broken.
bool profile_store_forget(void);

// Same two operations with an explicit path, so tests never touch the profile of
// whoever is running them.
bool profile_store_load_from(SignalRing *ring, const wchar_t *path);
bool profile_store_save_to(const SignalRing *ring, const wchar_t *path);
