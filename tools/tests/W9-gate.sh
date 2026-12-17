#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=${EDEN_BUILD_DIR:-$ROOT/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-W9}
EXPECT=$ROOT/tools/tests/W9-conn-probe.expect.txt
LOG=${1:-}
FW=$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight
PROBE=$SYSROOT/usr/local/bin/W9-conn-probe
for a in "$FW" "$PROBE"; do
    [ -f "$a" ] || { echo "W9-gate: FAIL missing artifact $a (run tools/tests/W9-build.sh)"; exit 1; }
    file "$a" | grep -q arm64 || { echo "W9-gate: FAIL not arm64: $(file -b "$a")"; exit 1; }
done
if [ -z "$LOG" ]; then
    echo "W9-gate: PENDING guest run (no log given; file ../fleet/test-requests/W9.md)"
    exit 2
fi
[ -f "$LOG" ] || { echo "W9-gate: FAIL no log at $LOG"; exit 1; }
GOT=$(grep -E '^(W9CHK|W9-DONE)' "$LOG" || true)
WANT=$(cat "$EXPECT")
if [ "$GOT" = "$WANT" ]; then
    echo "W9-gate: PASS $(printf '%s\n' "$GOT" | grep -c '^W9CHK') checks match $EXPECT"
    exit 0
fi
echo "W9-gate: FAIL guest output differs from $EXPECT"
diff -u "$EXPECT" /dev/stdin <<EOF | sed -n 1,40p
$GOT
EOF
exit 1
