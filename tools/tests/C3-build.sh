#!/bin/sh
# C3 helper: build the C3-owned BSD leaf libraries in the PRIVATE build tree
# only (never $RT/build).  bmake derives LD from the host CLT here, which has
# no ld64, so pass the ravyn toolchain linker on the command line.
#
# Usage: sh tools/tests/C3-build.sh BSD/lib/bzip2 [BSD/lib/liblzma ...]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$BUILD/sysroot \
    RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 \
    MK_SYSROOT=yes SYSROOT=$SDK MK_TESTS=no \
    CFLAGS_LAST="-mmacos-version-min=10.15 -Wno-nullability-completeness \
                 -Wno-incompatible-sysroot" \
    MACHINE=amd64 MACHINE_ARCH=amd64 MACHINE_CPUARCH=amd64 TARGET_ARCH=x86_64 \
    TOOLCHAIN=$TC TOOLS=$TC/usr/bin \
    YACC="/usr/bin/bison -y" LEX=/usr/bin/flex \
    MAKEOBJDIRPREFIX=$BUILD \
    CC=$TC/usr/bin/clang AR=$TC/usr/bin/ar RANLIB=$TC/usr/bin/ranlib \
    NM=$TC/usr/bin/nm CpuArch=x86_64

[ $# -gt 0 ] || { echo "C3-build: no directories given" >&2; exit 2; }
for d in "$@"; do
    case $d in /*) src=$d ;; *) src=$ROOT/$d ;; esac
    [ -f "$src/Makefile" ] || { echo "C3-build: no Makefile in $src" >&2; exit 2; }
    echo "C3-build: === $d ==="
    bmake -m "$ROOT/BSD/share/mk" -C "$src" all LD=$TC/usr/bin/ld64
done
echo "C3-build: OK"
