#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-gui-probes.sh -- Builds the guest programs of HB-GUI-interact-gate.sh.
#
# Usage: build-gui-probes.sh <arm64|amd64> <SDK> <SYSROOT> <OUTDIR> [agent] [dbuf] [nsevent]
# All programs are built unless some are named. SDK and SYSROOT are only read.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
[ $# -ge 4 ] || { sed -n '3,6p' "$0" >&2; exit 2; }
case "$1" in
    arm64) ARCHFLAGS="--target=arm64-apple-macos11.0" ;;
    amd64) ARCHFLAGS="--target=x86_64-apple-macos11.0 -march=penryn -mno-avx" ;;
    *) echo "build-gui-probes: arch must be arm64 or amd64" >&2; exit 2 ;;
esac
ARCH=$1 SDK=$2 SYS=$3 OUT=$4
shift 4
[ $# -gt 0 ] || set -- agent dbuf nsevent
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
mkdir -p "$OUT"

# cc OUTPUT ARGS...
cc() {
    o=$1
    shift
    # shellcheck disable=SC2086
    "$TC/usr/bin/clang" $ARCHFLAGS --sysroot="$SDK" --ld-path="$TC/usr/bin/ld64" -O2 -Wall -Wextra \
        -Wno-unused-parameter -Wno-incompatible-sysroot -Wno-nullability-completeness \
        "$@" -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem -o "$OUT/$o"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$ARCH" "$OUT/$o"
}

for p in "$@"; do
    case "$p" in
        agent)
            cc guigate-agent -I"$ROOT/CoreServices/SkyLightServer" -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
                -I"$ROOT/Frameworks/SkyLight" \
                "$ROOT/tools/tests/unittests/gui/guest_agent.c" \
                -F"$SYS/System/Library/PrivateFrameworks" -framework SkyLight \
                -framework IOKit -framework CoreFoundation
            ;;
        dbuf)
            cc guigate-dbuf -fobjc-arc -fobjc-exceptions -Wno-deprecated-declarations \
                -Wno-missing-method-return-type -Wno-ignored-pragmas \
                -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" -isystem "$SYS/usr/include" \
                -L"$SYS/usr/lib" -L"$SYS/usr/lib/swift" -F"$SYS/System/Library/Frameworks" \
                -F"$SYS/System/Library/PrivateFrameworks" \
                "$ROOT/tools/tests/unittests/appkit/window_double_buffer_pixel_test.m" \
                -framework AppKit -framework CoreAutoLayout -framework CoreGraphics \
                -framework Foundation -framework CoreFoundation -framework IOSurface -lobjc
            ;;
        nsevent)
            cc guigate-nsevent -fblocks -DEDEN_GUEST_BUILD -Wno-deprecated-declarations \
                -Wno-missing-method-return-type -Wno-ignored-pragmas \
                -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" -isystem "$SYS/usr/include" \
                -L"$SYS/usr/lib" -F"$SYS/System/Library/Frameworks" \
                -F"$SYS/System/Library/PrivateFrameworks" \
                "$ROOT/tools/tests/apitests/appkit/mouse_event_order_test.m" \
                -framework AppKit -framework CoreAutoLayout -framework Foundation \
                -framework CoreFoundation -lobjc
            ;;
        *) echo "build-gui-probes: unknown program $p" >&2; exit 2 ;;
    esac
done
