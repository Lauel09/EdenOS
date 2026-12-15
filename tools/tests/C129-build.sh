#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C129 probe build: build tools/tests/C129-dispatch.c against the guest SDK,
# install it and its host golden into $SYSROOT (default <build>/sysroot-C129)
# under the coord build lock, then report artifact shas.
#   tools/tests/C129-build.sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C129-build: FAIL no build tree with Developer/" >&2; exit 2; }
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BASE/sysroot-C129}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=${C129_OUT:-$ROOT/out/C129}
LOG=$OUT/build.log

mkdir -p "$OUT/bin" || exit 2
[ -d "$SDK" ] || { echo "C129-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C129-build: SKIP toolchain missing" >&2; exit 2; }

deadline=$(( $(date +%s) + 1200 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C129-build: FAIL buildlock busy >1200s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1
    }
    sleep 5
done
printf 'C129 %s C129-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

: > "$LOG"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
    -fblocks -O1 -g -Wno-incompatible-sysroot -Wno-deprecated-declarations \
    --sysroot="$SDK" -Wl,-no_uuid \
    -o "$OUT/bin/C129-dispatch" "$ROOT/tools/tests/C129-dispatch.c" \
    -L"$SYSROOT/usr/lib/system" -ldispatch -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "C129-build: FAIL probe build (log $LOG)" >&2
    exit 1
}
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C129"
cp -f "$OUT/bin/C129-dispatch" "$SYSROOT/usr/local/bin/C129-dispatch"
cp -f "$ROOT/tools/tests/C129-dispatch.host.txt" "$SYSROOT/usr/local/share/C129/C129-dispatch.host.txt"

for f in usr/local/bin/C129-dispatch usr/local/share/C129/C129-dispatch.host.txt; do
    [ -f "$SYSROOT/$f" ] && printf 'C129-artifact %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done | tee "$OUT/artifacts.txt"
echo "C129-build: OK (lock released)"
