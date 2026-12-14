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
[ -n "$BASE" ] || { echo "C57-probe-build: FAIL no build tree with Developer/" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C57}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/C57
SRC=tools/tests/C57-crt.c
GOLD=tools/tests/C57-crt.host.txt
UPDATE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    *) echo "C57-probe-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

mkdir -p "$OUT/host" || exit 2
cd "$ROOT" || exit 2

build_probe() {
    name=$1
    inc=$2
    echo "C57-probe-build: host compile $name"
    xcrun clang -arch arm64 -O1 -Wall -Wextra -Wno-unused-parameter $inc \
        -o "$OUT/host/$name" "tools/tests/$name.c" 2> "$OUT/host/$name.build.log" || {
        cat "$OUT/host/$name.build.log"; return 1; }
    echo "C57-probe-build: host run x2 $name"
    "$OUT/host/$name" > "$OUT/host/$name.run1.txt" 2>&1
    "$OUT/host/$name" > "$OUT/host/$name.run2.txt" 2>&1
    if ! diff -q "$OUT/host/$name.run1.txt" "$OUT/host/$name.run2.txt" >/dev/null; then
        echo "C57-probe-build: FAIL nondeterministic host output ($name)"
        diff "$OUT/host/$name.run1.txt" "$OUT/host/$name.run2.txt" | head -20
        return 1
    fi
    if [ "$UPDATE" = 1 ]; then
        cp -f "$OUT/host/$name.run1.txt" "tools/tests/$name.host.txt"
        echo "C57-probe-build: golden updated $name ($(wc -l < "tools/tests/$name.host.txt" | tr -d ' ') lines)"
    elif [ -f "tools/tests/$name.host.txt" ]; then
        if diff -q "tools/tests/$name.host.txt" "$OUT/host/$name.run1.txt" >/dev/null; then
            echo "C57-probe-build: golden matches $name"
        else
            echo "C57-probe-build: golden DIFFERS from host output ($name)"
            diff "tools/tests/$name.host.txt" "$OUT/host/$name.run1.txt" | head -20
            return 1
        fi
    fi
    return 0
}

build_probe C57-crt "" || exit 1
build_probe C57-config "-I BSD/usr.sbin/configd/dnsinfo -I BSD/usr.sbin/configd/nwi" || exit 1

[ -d "$SDK" ] || { echo "C57-probe-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C57-probe-build: SKIP toolchain missing" >&2; exit 2; }
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C57"
for name in C57-crt C57-config; do
    echo "C57-probe-build: guest compile $name"
    inc=""
    [ "$name" = C57-config ] && inc="-I $ROOT/BSD/usr.sbin/configd/dnsinfo -I $ROOT/BSD/usr.sbin/configd/nwi"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
        $inc -O1 -Wall -Wno-unused-parameter -mmacos-version-min=10.15 \
        -o "$OUT/$name-guest" "tools/tests/$name.c" \
        -L"$SDK/usr/lib/system" -lSystem \
        -Wl,-flat_namespace -undefined dynamic_lookup 2> "$OUT/$name.guest-build.log" || {
        cat "$OUT/$name.guest-build.log"; exit 1; }
    cp -f "$OUT/$name-guest" "$SYSROOT/usr/local/bin/$name"
    cp -f "tools/tests/$name.host.txt" "$SYSROOT/usr/local/share/C57/$name.host.txt"
done
cp -f tools/tests/C57-gate.sh "$SYSROOT/usr/local/bin/C57-gate"
chmod +x "$SYSROOT/usr/local/bin/C57-gate"
shasum -a 256 "$SYSROOT/usr/local/bin/C57-crt" "$SYSROOT/usr/local/bin/C57-config" \
    "$SYSROOT/usr/local/share/C57/C57-crt.host.txt" "$SYSROOT/usr/local/share/C57/C57-config.host.txt" \
    "$SYSROOT/usr/local/bin/C57-gate"
echo "C57-probe-build: OK"
