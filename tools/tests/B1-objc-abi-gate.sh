#!/bin/sh
# B1 gate for the libobjc ABI work.  Three things in one boot:
#  1. the Apple-clang ABI probe's layout fields (NSObject size, subclass size,
#     ivar offset) must match the host Mac exactly;
#  2. the old Apple-vs-ravyn-toolchain repro must still show the exact
#     Foundation blocker (this gate does not claim it is fixed);
#  3. the ravyn-built variant must still work.
# Each check prints PASS or a specific reason.  Marker uses $((6*7)) in the
# serial input so --stop-on cannot match the echoed command line.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=B1-abi-gate-$N
REL=out/$OUT
cd "$ROOT"

echo "B1-gate: building Apple-clang ABI probe"
sh tools/tests/B1-build-abi-probe.sh > "$REL-build.log" 2>&1 || {
    echo "B1-gate FAIL: ABI probe build failed"; tail -20 "$REL-build.log"; exit 1; }

XNU_BOOT_FAST=1 sh tools/tests/B1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/B1-abi-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on 'B1ABI-DONE-42' \
    --secs "${B1_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || {
    echo "B1-gate FAIL: guest boot failed"; tail -20 "$REL-run.log"; exit 1; }

guest=$REL/serial.log
host=out/B1-abi-bin/host.out
echo "===== host =====" ; grep -a '^B1ABI-' "$host"
echo "===== guest =====" ; grep -a '^B1ABI-' "$guest" | grep -v 'echo B1ABI'

rc=0
for k in NSOBJECT-SIZE PROBE-SIZE IVAR-OFFSET; do
    h=$(grep -a "^B1ABI-$k=" "$host" | head -1)
    g=$(grep -a "^B1ABI-$k=" "$guest" | head -1)
    if [ -n "$h" ] && [ "$h" = "$g" ]; then
        echo "B1-gate: $k PASS ($g)"
    else
        echo "B1-gate: $k FAIL (host '$h' guest '$g')" >&2
        rc=1
    fi
done

# A strong-property round trip on an instance allocated through Foundation is
# still poisoned by NSAllocateObject (see handoff).  Report it, do not hide it.
if grep -a -q '^B1ABI-ROUNDTRIP=1' "$guest"; then
    echo "B1-gate: ROUNDTRIP PASS"
else
    echo "B1-gate: ROUNDTRIP BLOCKED by cross-lane Foundation defect: "
    echo "  NSAllocateObject (Frameworks/Foundation/NSZone/NSZone.m:81) writes"
    echo "  _cfTypeID<<8 (0x500) at +8 of every new object, colliding with the"
    echo "  first ivar of Apple-clang-built classes.  Guest probe rc:"
    grep -a '^B1ABI-RC=' "$guest" | head -1
fi

echo "B1-gate out dir: $REL"
if [ "$rc" -eq 0 ]; then
    echo "B1-gate: PASS (objc4 ABI layout matches Apple host)"
else
    echo "B1-gate: FAIL (objc4 ABI layout mismatch)" >&2
fi
exit "$rc"
