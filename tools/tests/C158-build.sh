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
[ -n "$BASE" ] || { echo "C158-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C158
COORD=$BASE/../coord
OUT=$ROOT/../../out/C158
[ -d "$ROOT/../../out" ] || OUT=$ROOT/out/C158
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

CFLAGS="-O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-unused-function"

build()
{
    xcrun clang $CFLAGS -o "$OUT/host/C158csrprobe" tools/tests/C158-csrprobe.c
    xcrun clang $CFLAGS -arch arm64 -mmacosx-version-min=26.0 \
        -o "$OUT/guest/C158csrprobe" tools/tests/C158-csrprobe.c
}

case "${1:-}" in
--build)
    build
    ;;
--golden)
    build
    "$OUT/host/C158csrprobe" > "$OUT/g1.txt"
    "$OUT/host/C158csrprobe" > "$OUT/g2.txt"
    diff -u "$OUT/g1.txt" "$OUT/g2.txt" >/dev/null || {
        echo "C158-build: FAIL host output not deterministic" >&2
        diff -u "$OUT/g1.txt" "$OUT/g2.txt" | head -20 >&2
        exit 1
    }
    cp -f "$OUT/g1.txt" tools/tests/C158-csrprobe.host.txt
    shasum -a 256 tools/tests/C158-csrprobe.host.txt
    ;;
--check-host)
    build
    "$OUT/host/C158csrprobe" --check tools/tests/C158-csrprobe.host.txt \
        ${C158_VARIANTS:+tools/tests/C158-csrprobe.variants.txt}
    ;;
--stage)
    build
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C158-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C158 %s C158-build\n' "$$" > "$COORD/buildlock/owner"
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C158"
    cp -f "$OUT/guest/C158csrprobe" "$SYSROOT/usr/local/bin/C158-csrprobe"
    cp -f tools/tests/C158-csrprobe.host.txt "$SYSROOT/usr/local/share/C158/C158-csrprobe.host.txt"
    if [ -f tools/tests/C158-csrprobe.variants.txt ]; then
        cp -f tools/tests/C158-csrprobe.variants.txt "$SYSROOT/usr/local/share/C158/C158-csrprobe.variants.txt"
    fi
    shasum -a 256 "$SYSROOT/usr/local/bin/C158-csrprobe" \
        "$SYSROOT/usr/local/share/C158/C158-csrprobe.host.txt" \
        "$SYSROOT/usr/local/share/C158/C158-csrprobe.variants.txt" 2>/dev/null || true
    ;;
*)
    echo "usage: C158-build.sh --build|--golden|--check-host|--stage" >&2
    exit 2
    ;;
esac
