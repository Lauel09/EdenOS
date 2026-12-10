#!/bin/bash
# A7 export-gap gate: the next ranked public symbols are exported, the true
# ABI gap goes down from Z7's 4456, and the lazy symaudit allowlist is
# unchanged (load-time=0).  Host-side only; no bootslot needed.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYS=${1:-$ROOT/../build/sysroot}
cd "$ROOT" || exit 2
fail() { echo "A7-export: FAIL $*"; exit 1; }

XPC="$SYS/usr/lib/system/libxpc.dylib"
[ -f "$XPC" ] || fail "no $XPC"
for s in _xpc_type_get_name _xpc_dictionary_create_empty _xpc_array_create_empty \
         _xpc_dictionary_get_double _xpc_dictionary_set_double \
         _xpc_dictionary_get_uuid _xpc_dictionary_set_uuid; do
    nm -gU "$XPC" | awk '{print $NF}' | grep -qx "$s" || fail "$s missing from libxpc"
done
echo "A7-export: 7 public XPC symbols exported by libxpc"

python3 -I tools/tests/Y7-libsystem-audit.py "$SYS" --rank 0 > /tmp/A7-abidiff.txt 2>&1 || fail "abidiff audit"
now=$(grep -m1 'TRUE missing' /tmp/A7-abidiff.txt | grep -oE '[0-9]+')
[ -n "${now:-}" ] || fail "no true-missing count"
[ "$now" -le 4449 ] || fail "true missing $now !<= 4449 (Z7 baseline 4456)"
echo "A7-export: true missing libSystem exports 4456 -> $now"

bash tools/tests/Y7-symaudit-triage.sh "$SYS" > /tmp/A7-symaudit.txt 2>&1 || fail "symaudit triage"
grep -q 'load-time=0' /tmp/A7-symaudit.txt || fail "new load-time gap"
echo "A7-export: $(grep -m1 '^# load-time' /tmp/A7-symaudit.txt)"

echo "A7-export: PASS"
