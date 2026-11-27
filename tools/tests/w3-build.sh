#!/bin/sh
# W3 helper: build one or more BSD leaf directories in the PRIVATE build dir
# only (never $RT/build).  Objdirs are keyed by the worktree source path.
#
# Usage: sh tools/tests/w3-build.sh BSD/bin/cat BSD/usr.bin/uname ...
#        (dirs are relative to the worktree root)
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# Z8: BSD leaf builds use world's bmake default (MK_WERROR=yes, DEFAULTWARNS=6,
# i.e. -Werror + WARNS=6 from bsd.sys.mk).  Do not suppress it in CFLAGS_LAST.
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

# Z8: no global error-suppression flag here.  bsd.sys.mk adds -Werror +
# WARNS=6 before CFLAGS_LAST; a global "no-error" suffix used to silently
# defeat world's gate for three sprints.
# Keep comments OUT of the middle of the export list: a comment line after a
# trailing "\" terminates the export command, leaving CFLAGS_LAST, MACHINE*,
# TOOLCHAIN, LD and MAKEOBJDIRPREFIX unexported to bmake (sprint-10 D5 finding).
export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$BUILD/sysroot \
    RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 \
    MK_SYSROOT=yes SYSROOT=$SDK MK_TESTS=no \
    CFLAGS_LAST="-mmacos-version-min=10.15 -Wno-nullability-completeness \
                 -Wno-incompatible-sysroot" \
    MACHINE=amd64 MACHINE_ARCH=amd64 MACHINE_CPUARCH=amd64 TARGET_ARCH=x86_64 \
    TOOLCHAIN=$TC TOOLS=$TC/usr/bin LD=$TC/usr/bin/ld64 \
    YACC="/usr/bin/bison -y" LEX=/usr/bin/flex \
    MAKEOBJDIRPREFIX=$BUILD

[ $# -gt 0 ] || { echo "w3-build: no directories given" >&2; exit 2; }
for d in "$@"; do
    case $d in /*) src=$d ;; *) src=$ROOT/$d ;; esac
    [ -f "$src/Makefile" ] || { echo "w3-build: no Makefile in $src" >&2; exit 2; }
    echo "w3-build: === $d ==="
    bmake -m "$ROOT/BSD/share/mk" -C "$src" all
done
echo "w3-build: OK"
