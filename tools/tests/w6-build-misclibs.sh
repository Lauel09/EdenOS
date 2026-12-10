#!/bin/sh
# W6: Libraries/MiscLibs builds and installs libudev.h in an objdir build.
#
# Regression probe: the header install was a bare .for block after the
# libxkbcommon-stub.a rule, so BSD make attached "cp -f libudev.h ..."
# to that target and ran it in the objdir, where libudev.h (a source
# file) does not exist: "cp: libudev.h: No such file or directory".
# The header is now a real target on ${.CURDIR}/libudev.h.
#
# Removes the stub archive and the installed header first so both
# recipes must rerun, builds MiscLibs in the world objdir, then checks
# the installed artifacts and their symbols.
# Exit: 0 = pass, 1 = check failed, 2 = prerequisites missing.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OBJ=$BUILD$ROOT/Libraries/MiscLibs

[ -x "$TC/usr/bin/clang" ] || { echo "SKIP: no built toolchain at $TC (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$OBJ" ] || { echo "SKIP: no MiscLibs objdir at $OBJ (run a world/Libraries build first)"; exit 2; }

export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$BUILD/sysroot \
    RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 \
    MK_SYSROOT=yes SYSROOT=$SDK MK_TESTS=no \
    MACHINE=amd64 MACHINE_ARCH=amd64 MACHINE_CPUARCH=amd64 TARGET_ARCH=x86_64 \
    TOOLCHAIN=$TC TOOLS=$TC/usr/bin LD=$TC/usr/bin/ld64 \
    CC=$TC/usr/bin/clang CXX=$TC/usr/bin/clang++ \
    MAKEOBJDIRPREFIX=$BUILD
export PATH="$TC/usr/bin:$PATH"

rm -f "$OBJ/libxkbcommon-stub.a" "$SDK/usr/include/libudev.h"
if ! bmake -m "$ROOT/BSD/share/mk" -C "$ROOT/Libraries/MiscLibs" .OBJDIR="$OBJ" all >"$OBJ/w6-build.log" 2>&1; then
    echo "FAIL: MiscLibs build failed (log: $OBJ/w6-build.log)"
    tail -n 20 "$OBJ/w6-build.log"
    exit 1
fi
echo "MiscLibs build: PASS"

FAILS=0
check_file() { # path
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
check_sym() { # archive symbol
    if nm "$1" 2>/dev/null | grep -q " T _$2"; then
        echo "PASS: $1 exports _$2"
    else
        echo "FAIL: $1 does not export _$2"; FAILS=$((FAILS+1))
    fi
}
check_file "$SDK/usr/lib/libxkbcommon-stub.a"
check_file "$SDK/usr/lib/libudev.a"
check_file "$SDK/usr/include/libudev.h"
if cmp -s "$ROOT/Libraries/MiscLibs/libudev.h" "$SDK/usr/include/libudev.h"; then
    echo "PASS: installed libudev.h identical to source"
else
    echo "FAIL: installed libudev.h differs from source"; FAILS=$((FAILS+1))
fi
check_sym "$SDK/usr/lib/libxkbcommon-stub.a" xkb_context_new
check_sym "$SDK/usr/lib/libudev.a" udev_new
if [ -e "$ROOT/Libraries/MiscLibs/libxkbcommon-stub.a" ]; then
    echo "FAIL: build products leaked into the source tree"; FAILS=$((FAILS+1))
else
    echo "PASS: source tree clean after build"
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-misclibs: PASS"; exit 0; fi
echo "w6-build-misclibs: FAIL ($FAILS checks)"
exit 1
