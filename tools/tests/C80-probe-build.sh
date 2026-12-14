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
[ -n "$BASE" ] || { echo "C80-probe-build: FAIL no build tree with Developer/" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C80}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/C80
SRC=tools/tests/C80-probe.c
GOLD=tools/tests/C80-probe.host.txt
UPDATE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    *) echo "C80-probe-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

mkdir -p "$OUT/host" || exit 2
cd "$ROOT" || exit 2

echo "C80-probe-build: host compile"
xcrun clang -arch arm64 -O0 -g -Wall -Wextra -Wno-unused-parameter \
    -o "$OUT/host/C80probe" "$SRC" 2> "$OUT/host/build.log" || {
    cat "$OUT/host/build.log"; exit 1; }

echo "C80-probe-build: host run x2"
"$OUT/host/C80probe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/C80probe" > "$OUT/host/run2.txt" 2>&1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C80-probe-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "$GOLD"
    echo "C80-probe-build: golden updated ($(wc -l < "$GOLD" | tr -d ' ') lines)"
elif [ -f "$GOLD" ]; then
    if diff -q "$GOLD" "$OUT/host/run1.txt" >/dev/null; then
        echo "C80-probe-build: golden matches"
    else
        echo "C80-probe-build: golden DIFFERS from host output"
        diff "$GOLD" "$OUT/host/run1.txt" | head -20
        exit 1
    fi
fi

[ -d "$SDK" ] || { echo "C80-probe-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C80-probe-build: SKIP toolchain missing" >&2; exit 2; }
LOCK=$BASE/../coord/buildlock
deadline=$(( $(date +%s) + 600 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C80-probe-build: FAIL buildlock busy >600s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1
    }
    sleep 5
done
printf 'C80 %s C80-probe-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
echo "C80-probe-build: guest compile"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -O1 -g -Wall -Wno-unused-parameter -mmacos-version-min=10.15 \
    -o "$OUT/C80-probe" "$SRC" \
    -L"$SDK/usr/lib/system" -lsystem_info -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup 2> "$OUT/guest-build.log" || {
    cat "$OUT/guest-build.log"; exit 1; }

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C80"
cp -f "$OUT/C80-probe" "$SYSROOT/usr/local/bin/C80-probe"
cp -f "$GOLD" "$SYSROOT/usr/local/share/C80/C80-probe.host.txt"
cp -f tools/tests/C80-gate.sh "$SYSROOT/usr/local/bin/C80-gate"
chmod +x "$SYSROOT/usr/local/bin/C80-gate"
shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_info.dylib" \
    "$SYSROOT/usr/local/bin/C80-probe" \
    "$SYSROOT/usr/local/share/C80/C80-probe.host.txt" \
    "$SYSROOT/usr/local/bin/C80-gate" | tee "$OUT/artifacts.txt"
echo "C80-probe-build: OK"
