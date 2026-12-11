#!/bin/sh
# A13-gate (lane A13): minimal-desktop screenshot gate on arm64.
#
# One HVF boot (A64-gate-boot.sh mode `desktop`): virtio-gpu GOP device
# + virtio-keyboard/tablet + QMP socket. The serial driver
# (A64-interactive.py `desktop`) launches ravyndesk via launchd and
# expects DESK-READY/DESK-CLICK/TERM-OPEN/TERM>> hi markers; in
# parallel a13-qmp.py takes screendumps, clicks the button and the
# Terminal menu item, and types `echo hi` at the shell over QMP;
# a13-checkshots.py asserts the PPM pixels. Gate PASS requires all
# three (driver done-file, qmp rc=0, checkshots PASS). See
# Docs/arm64/A13.md.
#
# Preconditions (host): tools/tests/A13-build-desktop.sh has staged
# ravyndesk/d16fbprobe/plist into ../build/sysroot-arm64, and the
# loader GOP handoff (A2h diff, Docs/arm64/A13.md "Cross-lane diffs")
# has landed — without it the gate fails fast as BLOCKED-VIDEO.
#
# Usage: tools/tests/A13-gate.sh [OUTDIR]
#   A13_DRAW_ONLY=1 stops after the first screendump and checks only the
#   desktop frame (partial evidence for kernels without an input
#   producer); the full gate is the default.
# Exit: 0 = PASS, 2 = FAIL (incl. BLOCKED-VIDEO), 1 = infrastructure.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
OUT=${1:-$ROOT/out/A13/desktop-gate-$(date +%Y%m%d%H%M%S)}
cd "$ROOT" || exit 1
mkdir -p "$OUT"

for p in usr/local/bin/ravyndesk usr/local/bin/d16fbprobe \
         System/Library/LaunchDaemons/org.ravyn.desktop.plist \
         System/Library/Kernels/kernel; do
    [ -e "$SYSROOT/$p" ] || {
        echo "A13-gate: SKIP missing $SYSROOT/$p (run tools/tests/A13-build-desktop.sh first)" >&2
        exit 2
    }
done

GATE_MODE=desktop GATE_OUT="$OUT" exec sh "$ROOT/tools/tests/A64-gate-boot.sh"
