#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -x "$cand/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C122-build: SKIP no build tree with arm64 toolchain" >&2; exit 2; }
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BASE/sysroot-C122
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$BASE/../coord
OBJ=$BASE/out/arm64-obj-C122
OUT=$ROOT/out/C122
MODE=${1:-probe}
mkdir -p "$OUT/bin" "$SYSROOT/usr/lib" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
cd "$ROOT" || exit 1
[ -d "$SDK" ] || { echo "C122-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "C122-build: SKIP no sysroot at $SYSROOT" >&2; exit 2; }
if [ "$MODE" = libcxx ]; then
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C122-build: FAIL buildlock busy >1800s" >&2; exit 1; }
        sleep 5
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C122 %s C122-build\n' "$$" > "$COORD/buildlock/owner"
    mkdir -p "$OBJ/tools"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJ/tools/clang-arm64"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJ/tools/clang++-arm64"
    chmod +x "$OBJ/tools/clang-arm64" "$OBJ/tools/clang++-arm64"
    export CC="$OBJ/tools/clang-arm64" CXX="$OBJ/tools/clang++-arm64"
    export MAKEOBJDIRPREFIX="$OBJ"
    export MAKESYSPATH="$ROOT/BSD/share/mk"
    export SYSROOT_DIR="$SYSROOT"
    export RAVYN_SDKROOT="$SDK"
    export TARGET_ARCH=arm64
    export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
    unset MACOSX_DEPLOYMENT_TARGET
    VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD RAVYN_SDKROOT MACOSX_DEPLOYMENT_TARGET"
    VARS_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BASE SRCTOP=$ROOT SRCROOT=$ROOT OBJTOP=$BASE MAKEOBJDIRPREFIX=$OBJ RAVYN_SDKROOT=$SDK SYSROOT_DIR=$SYSROOT"
    set --
    export SUBDIR=""
    for v in $VARS; do
        val=$(env -u SUBDIR bmake $VARS_ARGS -V "$v" 2>/dev/null || true)
        [ -n "$val" ] && set -- "$@" "$v=$val"
    done
    unset SUBDIR
    set -- "$@" TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
    echo "C122-build: libcxx_dylib (arm64) -> sysroot-C122 + SDK"
    bmake -C "$ROOT/Libraries" "$@" -j4 libcxx_dylib
    [ -f "$SYSROOT/usr/lib/libc++.1.dylib" ] || { echo "C122-build: FAIL libc++.1.dylib not staged" >&2; exit 1; }
    [ -f "$SYSROOT/usr/lib/libc++abi.dylib" ] || { echo "C122-build: FAIL libc++abi.dylib not staged" >&2; exit 1; }
fi
echo "C122-build: probe (host SDK -> same binary host+guest)"
xcrun clang++ -std=c++23 -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -arch arm64 -mmacosx-version-min=26.0 -o "$OUT/bin/C122-probe" "$ROOT/tools/tests/C122-probe.cpp"
"$OUT/bin/C122-probe" > "$OUT/C122-probe.host.1.txt" 2>&1 || { echo "C122-build: FAIL host probe (run 1)" >&2; tail -20 "$OUT/C122-probe.host.1.txt"; exit 1; }
"$OUT/bin/C122-probe" > "$OUT/C122-probe.host.2.txt" 2>&1 || { echo "C122-build: FAIL host probe (run 2)" >&2; tail -20 "$OUT/C122-probe.host.2.txt"; exit 1; }
cmp -s "$OUT/C122-probe.host.1.txt" "$OUT/C122-probe.host.2.txt" || { echo "C122-build: FAIL host probe not deterministic" >&2; diff "$OUT/C122-probe.host.1.txt" "$OUT/C122-probe.host.2.txt" | head -20; exit 1; }
cp -f "$OUT/C122-probe.host.1.txt" "$ROOT/tools/tests/C122-probe.host.txt"
cp -f "$OUT/bin/C122-probe" "$SYSROOT/usr/local/bin/C122-probe"
chmod +x "$SYSROOT/usr/local/bin/C122-probe"
cp -f "$ROOT/tools/tests/C122-probe.host.txt" "$SYSROOT/usr/local/share/C122-probe.host.txt"
shasum -a 256 "$SYSROOT/usr/local/bin/C122-probe" "$SYSROOT/usr/local/share/C122-probe.host.txt"
echo "C122-build: PASS"
