#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
BUILD=${BUILD:-$BASE/build}
COORD=${COORD:-$BASE/coord}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F133}
SDK=$(xcrun --show-sdk-path)
SRC=$ROOT/tools/tests/F133
OUT=${OUT:-$BASE/out/F133}
STAGE=${1:-}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$SRC/golden"

clang -O1 -mmacosx-version-min=11.0 -isysroot "$SDK" -Wno-deprecated-declarations \
    -o "$OUT/host/f133-clipprobe" "$SRC/F133-clipprobe.m" \
    -framework CoreGraphics -framework CoreFoundation

"$OUT/host/f133-clipprobe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/f133-clipprobe" > "$OUT/host/run2.txt" 2>&1
if ! cmp -s "$OUT/host/run1.txt" "$OUT/host/run2.txt"; then
    echo "F133-probes: FAIL two host runs differ" >&2
    diff -u "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20 >&2
    exit 1
fi
cp "$OUT/host/run1.txt" "$SRC/golden/f133-clipprobe.host.txt"
echo "F133-probes: host golden lines=$(wc -l < "$SRC/golden/f133-clipprobe.host.txt" | tr -d ' ')"

[ "$STAGE" = "--stage" ] || exit 0
[ -d "$SYSROOT" ] || { echo "F133-probes: FAIL missing $SYSROOT" >&2; exit 1; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F133-probes: buildlock busy" >&2; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f133"
cp "$OUT/host/f133-clipprobe" "$SYSROOT/usr/local/bin/f133-clipprobe"
cp "$SRC/golden/f133-clipprobe.host.txt" "$SYSROOT/usr/local/share/f133/f133-clipprobe.host.txt"
cp "$SRC/F133-gate.sh" "$SYSROOT/usr/local/bin/F133-gate"
chmod +x "$SYSROOT/usr/local/bin/F133-gate" "$SYSROOT/usr/local/bin/f133-clipprobe"
rm -rf "$COORD/buildlock"
trap - EXIT INT TERM
shasum -a 256 "$SYSROOT/usr/local/bin/f133-clipprobe" "$SYSROOT/usr/local/share/f133/f133-clipprobe.host.txt" "$SYSROOT/usr/local/bin/F133-gate"
