#!/bin/bash
# Z7 gate for Y7 leftover 1 (task_read/inspect_for_pid) and backlog item 4:
# the Apple-named exports must exist in libsystem_kernel (hence the libSystem.B
# re-export closure) and the true ABI gap must go down with no new load-time
# symaudit gap.  Host-side only: no bootslot needed.  PASS or a specific reason.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYS=${1:-$ROOT/../build/sysroot}
cd "$ROOT" || exit 2

fail() { echo "Z7-export: FAIL $*"; exit 1; }

KERN="$SYS/usr/lib/system/libsystem_kernel.dylib"
[ -f "$KERN" ] || fail "no $KERN"
for s in _task_read_for_pid _task_inspect_for_pid; do
    nm -gU "$KERN" | awk '{print $NF}' | grep -qx "$s" || fail "$s missing from libsystem_kernel"
done
echo "Z7-export: task_read_for_pid + task_inspect_for_pid exported by libsystem_kernel"

python3 -I tools/tests/Y7-libsystem-audit.py "$SYS" --rank 0 > /tmp/Z7-abidiff.txt 2>&1 || fail "abidiff audit"
now=$(grep -m1 'TRUE missing' /tmp/Z7-abidiff.txt | grep -oE '[0-9]+')
[ -n "${now:-}" ] || fail "no true-missing count"
[ "$now" -le 4470 ] || fail "true missing $now !<= 4470 (baseline 4472)"
echo "Z7-export: true missing libSystem exports 4472 -> $now"

bash tools/tests/Y7-symaudit-triage.sh "$SYS" > /tmp/Z7-symaudit.txt 2>&1 || fail "symaudit triage"
grep -q 'load-time=0' /tmp/Z7-symaudit.txt || fail "new load-time gap"
echo "Z7-export: $(grep -m1 '^# load-time' /tmp/Z7-symaudit.txt)"

echo "Z7-export: PASS"
