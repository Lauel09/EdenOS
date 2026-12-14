#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C78 probe build: host-SDK arm64 probe twice (determinism + golden check),
# guest-SDK arm64 probe, staged into $SYSROOT together with the golden and
# the gate script. The header check compiles against the edited dispatch
# headers through the private overlay.
#   tools/tests/C78-probe-build.sh [--update-golden]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C78-probe-build: FAIL no build tree with Developer/" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C78}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/C78
OVERLAY=$OUT/sdk-overlay
SRC=tools/tests/C78-probe.c
GOLD=tools/tests/C78-probe.host.txt
UPDATE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    *) echo "C78-probe-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

mkdir -p "$OUT/host" "$OVERLAY/dispatch" || exit 2
cp -f "$ROOT/Developer/ravynOS.sdk/usr/include/dispatch/object.h" "$OVERLAY/dispatch/object.h"
cp -f "$ROOT/Developer/ravynOS.sdk/usr/include/dispatch/queue.h" "$OVERLAY/dispatch/queue.h"
cp -f "$ROOT/Developer/ravynOS.sdk/usr/include/dispatch/workloop.h" "$OVERLAY/dispatch/workloop.h"
cd "$ROOT" || exit 2

echo "C78-probe-build: host compile"
xcrun clang -arch arm64 -fblocks -O0 -g -Wall -Wextra -Wno-unused-parameter \
    -o "$OUT/host/C78probe" "$SRC" -lobjc 2> "$OUT/host/build.log" || {
    cat "$OUT/host/build.log"; exit 1; }

echo "C78-probe-build: host run x2"
"$OUT/host/C78probe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/C78probe" > "$OUT/host/run2.txt" 2>&1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C78-probe-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "$GOLD"
    echo "C78-probe-build: golden updated ($(wc -l < "$GOLD" | tr -d ' ') lines)"
elif [ -f "$GOLD" ]; then
    if diff -q "$GOLD" "$OUT/host/run1.txt" >/dev/null; then
        echo "C78-probe-build: golden matches"
    else
        echo "C78-probe-build: golden DIFFERS from host output"
        diff "$GOLD" "$OUT/host/run1.txt" | head -20
        exit 1
    fi
fi

[ -d "$SDK" ] || { echo "C78-probe-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C78-probe-build: SKIP toolchain missing" >&2; exit 2; }

echo "C78-probe-build: header check (overlay)"
cat > "$OUT/C78-header-check.m" <<'EOF'
#import <dispatch/dispatch.h>
static void c78_header_check(void)
{
	id<OS_dispatch_queue_serial> s = (void *)0;
	id<OS_dispatch_queue> q = s;
	id<OS_dispatch_queue_main> m = (void *)0;
	id<OS_dispatch_queue_serial> ms = m;
	dispatch_queue_serial_executor_t se = (void *)0;
	dispatch_queue_serial_t st = (void *)0;
	dispatch_workloop_t wl = (void *)0;
	(void)q; (void)ms; (void)se; (void)st; (void)wl;
}
EOF
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$OVERLAY" -I"$ROOT/tools/tests" \
    -Werror=incompatible-pointer-types -Werror=objc-protocol-method-implementation \
    -fblocks -fsyntax-only -x objective-c "$OUT/C78-header-check.m" \
    2> "$OUT/header-check.log" || {
    cat "$OUT/header-check.log"; echo "C78-probe-build: FAIL header check" >&2; exit 1; }

echo "C78-probe-build: guest compile"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -I"$OVERLAY" -I"$ROOT/tools/tests" \
    -O1 -g -fblocks -Wall -Wno-unused-parameter -mmacos-version-min=10.15 \
    -o "$OUT/C78-probe-guest" "$SRC" \
    -L"$SDK/usr/lib/system" -ldispatch -lobjc -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup 2> "$OUT/guest-build.log" || {
    cat "$OUT/guest-build.log"; exit 1; }
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C78"
cp -f "$OUT/C78-probe-guest" "$SYSROOT/usr/local/bin/C78-probe"
cp -f "$GOLD" "$SYSROOT/usr/local/share/C78/C78-probe.host.txt"
cp -f tools/tests/C78-gate.sh "$SYSROOT/usr/local/bin/C78-gate"
chmod +x "$SYSROOT/usr/local/bin/C78-gate"
shasum -a 256 "$SYSROOT/usr/local/bin/C78-probe" \
    "$SYSROOT/usr/local/share/C78/C78-probe.host.txt" \
    "$SYSROOT/usr/local/bin/C78-gate"
echo "C78-probe-build: OK"
