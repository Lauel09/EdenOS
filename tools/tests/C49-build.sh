#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C49 host/guest build for the libresolv differential probe.
#   tools/tests/C49-build.sh [--update-golden] [--stage]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C49-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C49}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TOOLCHAIN=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$BASE/../coord
OUT=$ROOT/out/C49
SRC=tools/tests/C49-probe.c
GOLD=tools/tests/C49-probe.host.txt
VARIANTS=tools/tests/C49-probe.variants.txt
CCACHE=$(command -v ccache || echo /opt/homebrew/bin/ccache)
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

UPDATE=0
STAGE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    --stage) STAGE=1 ;;
    *) echo "C49-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

xcrun clang -O1 -Wall -o "$OUT/host/C49probe" "$SRC" -lresolv
"$OUT/host/C49probe" > "$OUT/C49-probe.host.out.txt"
if [ "$UPDATE" = 1 ]; then
    cp "$OUT/C49-probe.host.out.txt" "$GOLD"
fi

"$CCACHE" "$TOOLCHAIN/usr/bin/clang" --target=aarch64-apple-darwin \
    --sysroot="$SDK" -mmacos-version-min=10.15 -O1 -Wall \
    -I"$SDK/usr/include/arpa" \
    -o "$OUT/guest/C49probe" "$SRC" -L"$SDK/usr/lib" -lresolv

if [ "$STAGE" = 1 ]; then
    deadline=$(( $(date +%s) + 600 ))
    while ! mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "C49-build: FAIL buildlock busy >600s" >&2; exit 3; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf '%s %s C49-build\n' "$$" C49 > "$COORD/buildlock/owner"
    mkdir -p "$SYSROOT/usr/local/share/C49"
    cp "$OUT/guest/C49probe" "$SYSROOT/usr/local/share/C49/C49probe"
    cp "$GOLD" "$SYSROOT/usr/local/share/C49/C49-golden.txt"
    cp "$VARIANTS" "$SYSROOT/usr/local/share/C49/C49-variants.txt"
    rm -rf "$COORD/buildlock"
    trap - EXIT INT TERM
fi
echo "C49-build: OK host=$OUT/host/C49probe guest=$OUT/guest/C49probe"
