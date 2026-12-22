#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F127}
SDK=$(xcrun --show-sdk-path)
SRC=$ROOT/tools/tests/F127
OUT=${OUT:-$ROOT/out/F127}
STAGE=${1:-}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host" "$SRC/golden"

clang -O1 -mmacosx-version-min=11.0 -isysroot "$SDK" -Wno-deprecated-declarations \
    -o "$OUT/host/f127-transprobe" "$SRC/F127-transprobe.m" \
    -framework CoreGraphics -framework CoreFoundation

"$OUT/host/f127-transprobe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/f127-transprobe" > "$OUT/host/run2.txt" 2>&1
if ! cmp -s "$OUT/host/run1.txt" "$OUT/host/run2.txt"; then
    echo "F127-probes: FAIL two host runs differ" >&2
    diff -u "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20 >&2
    exit 1
fi
cp "$OUT/host/run1.txt" "$SRC/golden/f127-transprobe.host.txt"
echo "F127-probes: host golden lines=$(wc -l < "$SRC/golden/f127-transprobe.host.txt" | tr -d ' ')"

[ "$STAGE" = "--stage" ] || exit 0
[ -d "$SYSROOT" ] || { echo "F127-probes: FAIL missing $SYSROOT" >&2; exit 1; }

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F127-probes: buildlock busy" >&2; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f127"
cp "$OUT/host/f127-transprobe" "$SYSROOT/usr/local/bin/f127-transprobe"
cp "$SRC/golden/f127-transprobe.host.txt" "$SYSROOT/usr/local/share/f127/f127-transprobe.host.txt"
cp "$SRC/F127-gate.sh" "$SYSROOT/usr/local/bin/F127-gate"
chmod +x "$SYSROOT/usr/local/bin/F127-gate" "$SYSROOT/usr/local/bin/f127-transprobe"
rm -rf "$COORD/buildlock"
trap - EXIT INT TERM
shasum -a 256 "$SYSROOT/usr/local/bin/f127-transprobe" "$SYSROOT/usr/local/share/f127/f127-transprobe.host.txt" "$SYSROOT/usr/local/bin/F127-gate"
