#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Build C82-netprobe, pin the host golden (twice, must be identical), stage
# the probe/golden/gate into $SYSROOT (buildlock held for the sysroot write).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
COORD=$RT/coord
REALBASE=$RT/build
WORKBASE=$(CDPATH= cd -- "$ROOT/../build" 2>/dev/null && pwd -P || echo "$REALBASE")
SYSROOT=${SYSROOT:-$REALBASE/sysroot-C82}
OUT=$ROOT/out/C82
GOLDEN=$ROOT/tools/tests/C82-netprobe.host.txt
UPDATE=${C82_UPDATE_GOLDEN:-0}
LOCK=$COORD/buildlock
mkdir -p "$OUT"

clang -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=11.0 \
    "$ROOT/tools/tests/C82-netprobe.c" -o "$OUT/C82-netprobe"
"$OUT/C82-netprobe" > "$OUT/host1.txt" 2> "$OUT/host1.err" || {
    echo "C82-build: FAIL probe rc=$? on host"; cat "$OUT/host1.err"; exit 1; }
"$OUT/C82-netprobe" > "$OUT/host2.txt" 2> "$OUT/host2.err" || exit 1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
    echo "C82-build: FAIL host output not deterministic"; cat "$OUT/host.diff"; exit 1
fi
if [ "$UPDATE" = 1 ] || [ ! -f "$GOLDEN" ]; then
    cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
    echo "C82-build: FAIL host output differs from committed golden"
    cat "$OUT/golden.diff"; exit 1
fi

deadline=$(( $(date +%s) + 600 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C82-build: FAIL buildlock busy >600s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'C82 %s probe staging\n' "$$" > "$LOCK/owner"

if [ ! -d "$SYSROOT" ]; then
    cp -cR "$RT/build/sysroot-arm64-good" "$SYSROOT"
fi
if [ "$WORKBASE" != "$REALBASE" ] && [ ! -e "$WORKBASE/sysroot-C82" ]; then
    ln -s "$SYSROOT" "$WORKBASE/sysroot-C82"
fi
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C82"
cp -f "$OUT/C82-netprobe" "$SYSROOT/usr/local/bin/C82-netprobe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/C82/C82-netprobe.host.txt"
cp -f "$ROOT/tools/tests/C82-gate.sh" "$SYSROOT/usr/local/bin/C82-gate"
chmod +x "$SYSROOT/usr/local/bin/C82-netprobe" "$SYSROOT/usr/local/bin/C82-gate"
rm -rf "$LOCK"
trap - EXIT INT TERM

echo "C82-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/local/bin/C82-netprobe usr/local/share/C82/C82-netprobe.host.txt usr/local/bin/C82-gate; do
    echo "  $f $(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
