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
[ -n "$BASE" ] || { echo "C35-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C35
COORD=$BASE/../coord
OUT=$ROOT/out/C35
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C35-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C35 %s C35-build\n' "$$" > "$COORD/buildlock/owner"

xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
    -o "$OUT/host/C35probe" tools/tests/C35-probe.c
xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
    -arch arm64 -mmacosx-version-min=26.0 \
    -o "$OUT/guest/C35probe" tools/tests/C35-probe.c
if [ "${1:-}" = "--stage" ]; then
    mkdir -p "$SYSROOT/usr/local/share/C35"
    cp -f "$OUT/guest/C35probe" "$SYSROOT/usr/local/share/C35/C35probe"
    cp -f tools/tests/C35-probe.host.txt "$SYSROOT/usr/local/share/C35/C35-golden.txt"
    cp -f tools/tests/C35-probe.variants.txt "$SYSROOT/usr/local/share/C35/C35-variants.txt"
    shasum -a 256 "$SYSROOT/usr/local/share/C35/C35probe" \
        "$SYSROOT/usr/local/share/C35/C35-golden.txt" \
        "$SYSROOT/usr/local/share/C35/C35-variants.txt"
fi
echo "C35-build: PASS"
