#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer" ] || [ -d "$cand/sysroot-arm64-good" ]; then
        BUILD=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BUILD" ] || { echo "C199-host-diff: FAIL no build dir" >&2; exit 1; }
SYSROOT=${SYSROOT:-$BUILD/sysroot-C199}
GOLDEN=$ROOT/tools/tests/C199-probe.host.txt
W="${TMPDIR:-/tmp}/c193diff.$$"
PROBE="$W/C199-probe-host"
LIBS="$W/libs"
mkdir -p "$W" "$LIBS"
ln -s "$SYSROOT/usr/lib/system/libxpc.dylib" "$LIBS/libxpc.dylib"
trap 'rm -rf "$W"' EXIT INT TERM
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations -Wno-nonnull \
    -o "$PROBE" "$ROOT/tools/tests/C199-probe.c"
TZ=UTC0 DYLD_LIBRARY_PATH="$LIBS" "$PROBE" > "$W/run.txt" 2> "$W/run.err"
if cmp -s "$GOLDEN" "$W/run.txt"; then
    echo "C199 host-diff: PASS $(grep -cE '^C1[0-9][0-9] ' "$W/run.txt") lines identical"
    exit 0
fi
echo "C199 host-diff: FAIL"
diff "$GOLDEN" "$W/run.txt" | head -60
exit 1
