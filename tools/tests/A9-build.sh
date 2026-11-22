#!/bin/sh
# A9 helper: build BSD leaf directories in the PRIVATE build dir only.
# Like w3-build.sh but with all bmake variables exported correctly (the
# shared helper's comment-after-continuation drops several of them).
# Usage: sh tools/tests/A9-build.sh BSD/usr.bin/logger BSD/usr.bin/notifyutil ...
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$BUILD/sysroot \
    RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 SYSROOT=$SDK MK_TESTS=no \
    CFLAGS_LAST="-mmacos-version-min=10.15 -Wno-nullability-completeness -Wno-incompatible-sysroot" \
    MACHINE=amd64 MACHINE_ARCH=amd64 MACHINE_CPUARCH=amd64 TARGET_ARCH=x86_64 \
    CC="$TC/usr/bin/clang" CXX="$TC/usr/bin/clang++" LD="$TC/usr/bin/ld64" \
    TOOLCHAIN=$TC TOOLS=$TC/usr/bin MAKEOBJDIRPREFIX=$BUILD \
    YACC="/usr/bin/bison -y" LEX=/usr/bin/flex

[ $# -gt 0 ] || { echo "A9-build: no directories given" >&2; exit 2; }
for d in "$@"; do
    case $d in /*) src=$d ;; *) src=$ROOT/$d ;; esac
    [ -f "$src/Makefile" ] || { echo "A9-build: no Makefile in $src" >&2; exit 2; }
    echo "A9-build: === $d ==="
    bmake -m "$ROOT/BSD/share/mk" -C "$src" all
done
echo "A9-build: OK"
