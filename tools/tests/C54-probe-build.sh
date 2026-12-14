#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C54 probe build: host-SDK arm64 probe twice (determinism + golden check)
# and guest-SDK arm64 probe, staged into $SYSROOT together with the golden
# and the gate script.
#   tools/tests/C54-probe-build.sh [--update-golden]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C54-probe-build: FAIL no build tree with Developer/" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C54}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/C54
SRC=tools/tests/C54-dispatch.c
GOLD=tools/tests/C54-dispatch.host.txt
UPDATE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    *) echo "C54-probe-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

mkdir -p "$OUT/host" || exit 2
cd "$ROOT" || exit 2

echo "C54-probe-build: host compile"
xcrun clang -arch arm64 -fblocks -O0 -g -Wall -Wextra -Wno-unused-parameter \
    -o "$OUT/host/C54probe" "$SRC" 2> "$OUT/host/build.log" || {
    cat "$OUT/host/build.log"; exit 1; }

echo "C54-probe-build: host run x2"
"$OUT/host/C54probe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/C54probe" > "$OUT/host/run2.txt" 2>&1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C54-probe-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "$GOLD"
    echo "C54-probe-build: golden updated ($(wc -l < "$GOLD" | tr -d ' ') lines)"
elif [ -f "$GOLD" ]; then
    if diff -q "$GOLD" "$OUT/host/run1.txt" >/dev/null; then
        echo "C54-probe-build: golden matches"
    else
        echo "C54-probe-build: golden DIFFERS from host output"
        diff "$GOLD" "$OUT/host/run1.txt" | head -20
        exit 1
    fi
fi

[ -d "$SDK" ] || { echo "C54-probe-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C54-probe-build: SKIP toolchain missing" >&2; exit 2; }
echo "C54-probe-build: guest compile"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$ROOT/tools/tests" \
    -O1 -g -fblocks -Wall -Wno-unused-parameter -mmacos-version-min=10.15 \
    -o "$OUT/C54-dispatch-guest" "$SRC" \
    -L"$SDK/usr/lib/system" -ldispatch -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup 2> "$OUT/guest-build.log" || {
    cat "$OUT/guest-build.log"; exit 1; }
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C54"
cp -f "$OUT/C54-dispatch-guest" "$SYSROOT/usr/local/bin/C54-dispatch"
cp -f "$GOLD" "$SYSROOT/usr/local/share/C54/C54-dispatch.host.txt"
cp -f tools/tests/C54-gate.sh "$SYSROOT/usr/local/bin/C54-gate"
chmod +x "$SYSROOT/usr/local/bin/C54-gate"
shasum -a 256 "$SYSROOT/usr/local/bin/C54-dispatch" \
    "$SYSROOT/usr/local/share/C54/C54-dispatch.host.txt" \
    "$SYSROOT/usr/local/bin/C54-gate"
echo "C54-probe-build: OK"
