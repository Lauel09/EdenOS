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
[ -n "$BASE" ] || { echo "C45-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C45
COORD=$BASE/../coord
OUT=$ROOT/out/C45
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
    -o "$OUT/host/C45probe" tools/tests/C45-probe.c
xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
    -arch arm64 -mmacosx-version-min=26.0 \
    -o "$OUT/guest/C45probe" tools/tests/C45-probe.c

case "${1:-}" in
--golden)
    "$OUT/host/C45probe" > tools/tests/C45-probe.host.txt
    shasum -a 256 tools/tests/C45-probe.host.txt
    ;;
--stage)
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C45-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C45 %s C45-build\n' "$$" > "$COORD/buildlock/owner"
    mkdir -p "$SYSROOT/usr/local/share/C45"
    cp -f "$OUT/guest/C45probe" "$SYSROOT/usr/local/share/C45/C45probe"
    cp -f tools/tests/C45-probe.host.txt "$SYSROOT/usr/local/share/C45/C45-golden.txt"
    cp -f tools/tests/C45-probe.variants.txt "$SYSROOT/usr/local/share/C45/C45-variants.txt"
    shasum -a 256 "$SYSROOT/usr/local/share/C45/C45probe" \
        "$SYSROOT/usr/local/share/C45/C45-golden.txt" \
        "$SYSROOT/usr/local/share/C45/C45-variants.txt"
    ;;
esac
echo "C45-build: PASS"
