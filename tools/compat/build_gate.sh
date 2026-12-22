#!/bin/sh
# build_gate.sh -- build the A15 compatibility-gate binaries with the REAL
# macOS SDK (arm64) and optionally stage them into the arm64 sysroot.
#
# These are host-built binaries on purpose: the gate proves unmodified
# macOS arm64 binaries run in the guest. They are built here, never copied
# from Apple.
#
# Usage: tools/compat/build_gate.sh [--stage-sysroot DIR] [--out DIR]
#   --stage-sysroot DIR  copy the four binaries to DIR/usr/local/bin after
#                        taking ../coord/buildlock (bounded wait)
#   --out DIR            build directory (default out/A15/stage)
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
OUT="${A15_STAGE_OUT:-$ROOT/out/A15/stage}"
SYSROOT=
while [ $# -gt 0 ]; do
    case "$1" in
        --stage-sysroot) SYSROOT=$2; shift 2 ;;
        --out) OUT=$2; shift 2 ;;
        *) echo "build_gate: unknown argument $1" >&2; exit 2 ;;
    esac
done
mkdir -p "$OUT"

SDK=$(xcrun --show-sdk-path)
CC=${CC:-xcrun clang}
MIN=${A15_MINOS:-26.0}
COMMON="-arch arm64 -isysroot $SDK -mmacosx-version-min=$MIN -O1 -g0 \
    -Wl,-adhoc_codesign"

note() { echo "A15-build: $*"; }

# 1. plain C
# shellcheck disable=SC2086
$CC $COMMON -o "$OUT/compat-c" tools/compat/gate/compat_c.c -lm
note "compat-c built"

# 2. C++ (libc++)
# shellcheck disable=SC2086
$CC $COMMON -o "$OUT/compat-cxx" tools/compat/gate/compat_cxx.cpp -lc++
note "compat-cxx built"

# 3. Foundation CLI (ARC, blocks off)
# shellcheck disable=SC2086
$CC $COMMON -fobjc-arc -o "$OUT/compat-foundation" \
    tools/compat/gate/compat_foundation.m -framework Foundation
note "compat-foundation built"

# 4. Cocoa app (window gate shared with A14)
# shellcheck disable=SC2086
$CC $COMMON -fobjc-arc -o "$OUT/compat-cocoa" \
    tools/compat/gate/compat_cocoa.m -framework AppKit -framework Foundation
note "compat-cocoa built"

note "binaries in $OUT:"
for f in compat-c compat-cxx compat-foundation compat-cocoa; do
    printf '  %s %s %s\n' "$f" "$(wc -c < "$OUT/$f" | tr -d ' ')" \
        "$(shasum -a 256 "$OUT/$f" | cut -c1-16)"
done
file "$OUT"/compat-* | sed 's/^/  /'

if [ -n "$SYSROOT" ]; then
    LOCK="$ROOT/../coord/buildlock"
    n=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        n=$((n + 1))
        [ "$n" -lt 300 ] || { echo "build_gate: buildlock wait timeout" >&2; exit 1; }
        sleep 1
    done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT INT TERM
    mkdir -p "$SYSROOT/usr/local/bin"
    for f in compat-c compat-cxx compat-foundation compat-cocoa; do
        cp -f "$OUT/$f" "$SYSROOT/usr/local/bin/$f"
        chmod 0755 "$SYSROOT/usr/local/bin/$f"
    done
    rmdir "$LOCK" 2>/dev/null || true
    trap - EXIT INT TERM
    note "staged into $SYSROOT/usr/local/bin"
fi
