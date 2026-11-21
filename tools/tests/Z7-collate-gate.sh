#!/bin/bash
# Z7 gate: ___collate_lookup_l must be an external export of libsystem_c
# (Apple exports it; 3 host /bin+/usr/bin binaries import it).  Host-side:
# checks symbol visibility, the true ABI gap and symaudit.  PASS or a
# specific reason; no bootslot needed.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYS=${1:-$ROOT/../build/sysroot}
cd "$ROOT" || exit 2
fail() { echo "Z7-collate: FAIL $*"; exit 1; }

LIBC="$SYS/usr/lib/system/libsystem_c.dylib"
[ -f "$LIBC" ] || fail "no $LIBC"
nm -m "$LIBC" 2>/dev/null | grep -q ' external ___collate_lookup_l$' \
    || fail "___collate_lookup_l is not external in libsystem_c"
echo "Z7-collate: ___collate_lookup_l external in libsystem_c"

python3 -I tools/tests/Y7-libsystem-audit.py "$SYS" --rank 0 > /tmp/Z7-cabidiff.txt 2>&1 || fail "abidiff"
now=$(grep -m1 'TRUE missing' /tmp/Z7-cabidiff.txt | grep -oE '[0-9]+')
[ -n "${now:-}" ] || fail "no true-missing count"
[ "$now" -le 4458 ] || fail "true missing $now !<= 4458"
echo "Z7-collate: true missing libSystem exports 4472 -> $now"

bash tools/tests/Y7-symaudit-triage.sh "$SYS" > /tmp/Z7-csymaudit.txt 2>&1 || fail "symaudit"
grep -q 'load-time=0' /tmp/Z7-csymaudit.txt || fail "new load-time gap"
echo "Z7-collate: $(grep -m1 '^# load-time' /tmp/Z7-csymaudit.txt)"
echo "Z7-collate: PASS"
