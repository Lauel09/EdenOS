#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C42-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C42
COORD=$BASE/../coord
OUT=$ROOT/out/C42
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C42-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C42 %s C42-build\n' "$$" > "$COORD/buildlock/owner"

xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -fblocks \
    -o "$OUT/host/C42probe" tools/tests/C42-probe.c
xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -fblocks \
    -arch arm64 -mmacosx-version-min=26.0 \
    -o "$OUT/guest/C42probe" tools/tests/C42-probe.c
"$OUT/host/C42probe" > "$OUT/host/run1.txt"
"$OUT/host/C42probe" > "$OUT/host/run2.txt"
if ! cmp -s "$OUT/host/run1.txt" "$OUT/host/run2.txt"; then
    echo "C42-build: FAIL host output not deterministic" >&2
    diff -u "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -40 >&2 || true
    exit 1
fi
VARIANTS=tools/tests/C42-probe.variants.txt
if [ -f "$VARIANTS" ]; then
    "$OUT/host/C42probe" --check "$OUT/host/run1.txt" "$VARIANTS" | tail -1
else
    "$OUT/host/C42probe" --check "$OUT/host/run1.txt" | tail -1
fi
if [ "${1:-}" = "--golden" ]; then
    cp -f "$OUT/host/run1.txt" tools/tests/C42-probe.host.txt
fi
if [ "${1:-}" = "--stage" ]; then
    mkdir -p "$SYSROOT/usr/local/share/C42"
    cp -f "$OUT/guest/C42probe" "$SYSROOT/usr/local/share/C42/C42probe"
    cp -f tools/tests/C42-probe.host.txt "$SYSROOT/usr/local/share/C42/C42-golden.txt"
    set -- "$SYSROOT/usr/local/share/C42/C42probe" \
        "$SYSROOT/usr/local/share/C42/C42-golden.txt"
    if [ -f "$VARIANTS" ]; then
        cp -f "$VARIANTS" "$SYSROOT/usr/local/share/C42/C42-variants.txt"
        set -- "$@" "$SYSROOT/usr/local/share/C42/C42-variants.txt"
    fi
    shasum -a 256 "$@"
fi
