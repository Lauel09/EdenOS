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
[ -n "$BASE" ] || { echo "C146-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C146
COORD=$BASE/../coord
OUT=$ROOT/../../out/C146
[ -d "$ROOT/../../out" ] || OUT=$ROOT/out/C146
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

CFLAGS="-O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-unused-function"

build()
{
    xcrun clang $CFLAGS -o "$OUT/host/C146probe" tools/tests/C146-kprobe.c
    xcrun clang $CFLAGS -arch arm64 -mmacosx-version-min=26.0 \
        -o "$OUT/guest/C146probe" tools/tests/C146-kprobe.c
}

case "${1:-}" in
--build)
    build
    ;;
--golden)
    build
    "$OUT/host/C146probe" > "$OUT/g1.txt"
    "$OUT/host/C146probe" > "$OUT/g2.txt"
    diff -u "$OUT/g1.txt" "$OUT/g2.txt" >/dev/null || {
        echo "C146-build: FAIL host output not deterministic" >&2
        diff -u "$OUT/g1.txt" "$OUT/g2.txt" | head -20 >&2
        exit 1
    }
    cp -f "$OUT/g1.txt" tools/tests/C146-kprobe.host.txt
    shasum -a 256 tools/tests/C146-kprobe.host.txt
    ;;
--check-host)
    build
    "$OUT/host/C146probe" --check tools/tests/C146-kprobe.host.txt \
        ${C146_VARIANTS:+tools/tests/C146-kprobe.variants.txt}
    ;;
--stage)
    build
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C146-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C146 %s C146-build\n' "$$" > "$COORD/buildlock/owner"
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C146"
    cp -f "$OUT/guest/C146probe" "$SYSROOT/usr/local/bin/C146-kprobe"
    cp -f tools/tests/C146-kprobe.host.txt "$SYSROOT/usr/local/share/C146/C146-kprobe.host.txt"
    if [ -f tools/tests/C146-kprobe.variants.txt ]; then
        cp -f tools/tests/C146-kprobe.variants.txt "$SYSROOT/usr/local/share/C146/C146-kprobe.variants.txt"
    fi
    shasum -a 256 "$SYSROOT/usr/local/bin/C146-kprobe" \
        "$SYSROOT/usr/local/share/C146/C146-kprobe.host.txt" \
        "$SYSROOT/usr/local/share/C146/C146-kprobe.variants.txt" 2>/dev/null || true
    ;;
*)
    echo "usage: C146-build.sh --build|--golden|--check-host|--stage" >&2
    exit 2
    ;;
esac
