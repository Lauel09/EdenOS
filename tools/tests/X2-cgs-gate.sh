#!/bin/sh
# X2 item 2 gate: hold one shared boot slot and run the extended CGS probe.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
COORD=$ROOT/../coord
[ -d "$COORD" ] || COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
       elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2; fi
       [ -n "$slot" ]; } do sleep 20; done
echo X2 > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "X2 CGS gate: holding boot slot $slot"
sh tools/tests/w4-cgs-probe.sh out/X2-probe
rc=$?
rm -rf out/X2-probe/root.img out/X2-probe/vars.fd out/X2-probe/fat out/X2-probe/root 2>/dev/null || true
exit $rc
