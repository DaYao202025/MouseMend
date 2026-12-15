#!/usr/bin/env python3
"""Keep the clock count at one, and keep it where it belongs.

Why this exists
---------------
The 15.6 ms step of GetTickCount64 was consumed by six independent pieces of
code (threshold decision, deferral pump, learning histogram, settings animation,
dwell constant, table row width), each of which re-derived what "milliseconds"
mean here. Every one of those was a reasonable local choice; together they made
the user's threshold a number that the engine does not actually apply (setting 40
and 35 both block up to 31 ms, setting 50 and 60 both up to 46 ms).

A decision that lives in six places drifts back to six places as soon as nobody
is counting. This tool is the counting. It does not decide what is correct; it
reports where ticks and millisecond fields are still touched, and it fails when
one appears inside the decision area.

Usage
-----
    python tests/tools/audit_clock.py            # report only, exit 0
    python tests/tools/audit_clock.py --enforce  # exit 1 on a rule violation

Rules
-----
R1  The decision area (debouncer.c, learning.c, signal_ring.c) must not call
    GetTickCount64 at all: the decision reads microseconds only.
R2  Reported, not enforced: every remaining GetTickCount64 call site, as an
    inventory. When R2 is empty the clock has exactly one implementation.
R3  Reported: every `_ms` / `Ms` field that appears next to a comparison. These
    are the places that have to survive the migration unchanged (timeouts,
    deferral delay, display), and the list is how a new one gets noticed.

Exemptions
----------
A line may carry the marker `audit-clock: allow` to be exempted from R1. Every
exempt line is printed under its own heading on every run, so an exemption is a
visible decision rather than a silently deleted rule. The only current one is the
deferral delay, which is a millisecond quantity by definition (it is compared
against a value the user picked from a millisecond list).
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# Directories that are not the code being built. `backup` is a physical copy of a
# released version kept by the maintainer: scanning it doubles every count and
# reports files that no compiler ever sees.
SKIP_DIRS = ("bin", "obj", ".vs", ".codebuddy", "Log", "backup", "__pycache__")

# R1: files where the decision is made. A tick in any of these is a regression.
DECISION_FILES = (
    "src/core/debouncer.c",
    "src/core/learning.c",
    "src/core/signal_ring.c",
)

TICK = "GetTickCount64"
ALLOW = "audit-clock: allow"

# R3: a millisecond-named field used in a comparison. Deliberately broad; the
# output is read by a person, not asserted on.
MS_COMPARE = re.compile(r"(?:\b\w*[Mm]s\b).{0,40}?(?:<=|>=|<|>)")


def collect_sources():
    files = []
    for base, dirs, names in os.walk(ROOT):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for name in names:
            if name.endswith(".c"):
                files.append(os.path.join(base, name))
    return sorted(files)


def strip_comments(text):
    """Remove // and /* */ comments so a mention in prose is not a call site.

    The line count is preserved (a multi-line block comment becomes its newlines),
    so a line number means the same thing in the raw file and in the stripped one -
    which is what lets an exemption marker on the line above a call be matched.
    """
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def main():
    enforce = "--enforce" in sys.argv
    decision_files = {os.path.join(ROOT, p.replace("/", os.sep)) for p in DECISION_FILES}

    files = collect_sources()
    violations = []
    exempt = []
    tick_sites = []
    ms_compares = []

    for path in files:
        raw = open(path, encoding="utf-8", errors="replace").read()
        text = strip_comments(raw)
        rel = os.path.relpath(path, ROOT).replace("\\", "/")

        # Exemptions are read from the raw file: strip_comments removes the marker
        # along with the comment that carries it. The marker may sit on the call's
        # own line or on the line above it, which is where a long argument list
        # usually leaves room for it.
        raw_lines = raw.splitlines()
        exempt_lines = set()

        for index, line in enumerate(raw_lines):
            if ALLOW in line:
                exempt_lines.add(index + 1)
                exempt_lines.add(index + 2)

        for number, line in enumerate(text.splitlines(), 1):
            if TICK in line:
                if number in exempt_lines:
                    exempt.append((rel, number))
                    continue

                tick_sites.append((rel, number))
                if path in decision_files:
                    violations.append((rel, number, "R1 " + TICK + " in the decision area"))
            if MS_COMPARE.search(line):
                ms_compares.append((rel, number, line.strip()[:100]))

    print("files scanned      : %d" % len(files))
    print("tick call sites    : %d" % len(tick_sites))
    print("ms comparisons     : %d" % len(ms_compares))
    print("exemptions         : %d" % len(exempt))
    print()

    if violations:
        print("=== R1 PROBLEMS (%d) ===" % len(violations))
        for rel, number, why in violations:
            print("  %s:%d  %s" % (rel, number, why))
    else:
        print("=== PROBLEMS: none ===")

    print()
    print("=== tick exemptions (R1, must stay a short and deliberate list) ===")
    for rel, number in exempt:
        print("  %s:%d" % (rel, number))

    print()
    print("=== tick inventory (R2, informational) ===")
    for rel, number in tick_sites:
        print("  %s:%d" % (rel, number))

    print()
    print("=== ms fields next to a comparison (R3, informational) ===")
    for rel, number, snippet in ms_compares:
        print("  %s:%d  %s" % (rel, number, snippet))

    if enforce and violations:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
