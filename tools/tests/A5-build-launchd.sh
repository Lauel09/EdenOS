#!/bin/sh
# A5: rebuild PID 1 launchd (with the sysinit helper) into this worktree's
# PRIVATE build clone.  Never touches $RT/build.  Foreground only.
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
    TOOLCHAIN=$TC TOOLS=$TC/usr/bin LD=$TC/usr/bin/ld64 \
    YACC="/usr/bin/bison -y" LEX=/usr/bin/flex \
    MAKEOBJDIRPREFIX=$BUILD

echo "A5-build-launchd: building BSD/sbin/launchd (-j2)"
bmake -j2 -m "$ROOT/BSD/share/mk" -C "$ROOT/BSD/sbin/launchd" all
echo "A5-build-launchd: OK"
