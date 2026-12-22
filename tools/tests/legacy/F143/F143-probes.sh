#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
BUILD=${BUILD:-$BASE/build}
COORD=${COORD:-$BASE/coord}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F143}
SDK=$(xcrun --show-sdk-path)
SRC=$ROOT/tools/tests/F143
OUT=${OUT:-$BASE/out/F143}
STAGE=${1:-}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$SRC/golden"

clang -O1 -mmacosx-version-min=11.0 -isysroot "$SDK" -Wno-deprecated-declarations \
    -Wno-unguarded-availability-new \
    -o "$OUT/host/f143-probe" "$SRC/F143-probe.m" \
    -framework CoreGraphics -framework CoreFoundation

"$OUT/host/f143-probe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/f143-probe" > "$OUT/host/run2.txt" 2>&1
if ! cmp -s "$OUT/host/run1.txt" "$OUT/host/run2.txt"; then
    echo "F143-probes: FAIL two host runs differ" >&2
    diff -u "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20 >&2
    exit 1
fi
cp "$OUT/host/run1.txt" "$SRC/golden/f143-probe.host.txt"
echo "F143-probes: host golden lines=$(wc -l < "$SRC/golden/f143-probe.host.txt" | tr -d ' ')"

[ "$STAGE" = "--stage" ] || exit 0
[ -d "$SYSROOT" ] || { echo "F143-probes: FAIL missing $SYSROOT" >&2; exit 1; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F143-probes: buildlock busy" >&2; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f143"
cp "$OUT/host/f143-probe" "$SYSROOT/usr/local/bin/f143-probe"
cp "$SRC/golden/f143-probe.host.txt" "$SYSROOT/usr/local/share/f143/f143-probe.host.txt"
cp "$SRC/F143-gate.sh" "$SYSROOT/usr/local/bin/F143-gate"
chmod +x "$SYSROOT/usr/local/bin/F143-gate" "$SYSROOT/usr/local/bin/f143-probe"
rm -rf "$COORD/buildlock"
trap - EXIT INT TERM
shasum -a 256 "$SYSROOT/usr/local/bin/f143-probe" "$SYSROOT/usr/local/share/f143/f143-probe.host.txt" "$SYSROOT/usr/local/bin/F143-gate"
