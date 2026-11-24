#!/bin/sh
# B4 backlog item 3 gate: fail if `BSD root:` (phase row KERNEL-ROOT) or
# `login:` (phase row LOGIN-PROMPT) regress more than 20% vs the recorded
# baseline in B4-phase-baseline.txt.  Host-side only: reads phase.table files
# left by foreground boots; no QEMU, no bootslot.
#
# Usage: tools/tests/B4-phase-gate.sh OUT_DIR [OUT_DIR ...]
#   Each OUT_DIR is an xnu-boot.sh --out containing phase.table (kept as a log
#   next to serial.log; xnu-boot.sh wipes it on the next boot in the same dir).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
# Y4-regfloor sets B4_PHASE_LOAD_BASELINE=1 when the host is busy (loadavg >= 6):
# ten sprint workers starve QEMU, so the quiet-host 24s/29s numbers would flag
# host contention as a code regression.  The +20% rule is identical either way.
if [ "${B4_PHASE_LOAD_BASELINE:-0}" = 1 ]; then
    BASE="$HERE/B4-phase-baseline-loaded.txt"
else
    BASE="$HERE/B4-phase-baseline.txt"
fi
[ -f "$BASE" ] || { echo "B4-phase: baseline $BASE missing" >&2; exit 2; }
echo "B4-phase: baseline $BASE"
[ $# -gt 0 ] || { echo "usage: $0 OUT_DIR [OUT_DIR ...]" >&2; exit 2; }

# Build the list of phase-table paths to check.
tables=""
for d in "$@"; do tables="$tables
$d/phase.table"; done

python3 - "$BASE" $tables <<'PY'
import sys
base_file, paths = sys.argv[1], sys.argv[2:]
baseline = {}
for line in open(base_file, encoding="utf-8"):
    line = line.strip()
    if not line or line.startswith("#"):
        continue
    cols = line.split()
    if len(cols) == 2:
        baseline[cols[0]] = int(cols[1])
if set(baseline) != {"KERNEL-ROOT", "LOGIN-PROMPT"}:
    print("B4-phase: malformed baseline %r" % baseline)
    sys.exit(2)

n = f = 0
def check(name, cond, detail=""):
    global n, f
    if cond: print("  PASS", name); n += 1
    else: print("  FAIL %s: %s" % (name, detail)); f += 1

def d_qemu(path, row):
    try:
        lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
    except OSError as e:
        return None, "cannot read %s (%s)" % (path, e.strerror)
    for line in lines:
        cols = line.split()
        if len(cols) >= 4 and cols[0] == row:
            v = cols[3]
            if not v.lstrip("-").isdigit():
                return None, "%s d-qemu=%r in %s" % (row, v, path)
            return int(v), None
    return None, "%s row missing from %s" % (row, path)

for path in paths:
    if not path.strip():
        continue
    for row, limit_base in baseline.items():
        v, err = d_qemu(path, row)
        if v is None:
            check("%s %s present" % (path, row), False, err)
            continue
        ceiling = limit_base * 120 // 100
        ok = v >= 0 and v <= ceiling
        check("%s %s=%ds <= +20%% (%ds)" % (path, row, v, ceiling), ok,
              "measured %ds, baseline %ds, ceiling %ds" % (v, limit_base, ceiling))
print("B4-phase gate: %d/%d PASS" % (n, n + f))
sys.exit(1 if f else 0)
PY
