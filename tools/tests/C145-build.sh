#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C145-build: FAIL no build tree with Developer/" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C145}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=${C145_OUT:-$(dirname "$BASE")/out/C145}
LOG=$OUT/build.log

mkdir -p "$OUT" "$OUT/bin" || exit 2
[ -d "$SDK" ] || { echo "C145-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C145-build: SKIP toolchain missing" >&2; exit 2; }

: > "$LOG"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 \
    -fblocks -O1 -g -Wno-incompatible-sysroot -Wno-deprecated-declarations \
    --sysroot="$SDK" -Wl,-no_uuid \
    -o "$OUT/bin/C145-dispatch" "$ROOT/tools/tests/C145-dispatch.c" \
    -L"$SYSROOT/usr/lib/system" -ldispatch -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "C145-build: FAIL probe build (log $LOG)" >&2
    exit 1
}
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C145"
cp -f "$OUT/bin/C145-dispatch" "$SYSROOT/usr/local/bin/C145-dispatch"
if [ -f "$ROOT/tools/tests/C145-dispatch.host.txt" ]; then
    cp -f "$ROOT/tools/tests/C145-dispatch.host.txt" "$SYSROOT/usr/local/share/C145/C145-dispatch.host.txt"
fi

{
    for f in usr/local/bin/C145-dispatch usr/local/share/C145/C145-dispatch.host.txt; do
        [ -f "$SYSROOT/$f" ] && printf 'C145-artifact %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
    done
} | tee "$OUT/artifacts.txt"
echo "C145-build: OK"
