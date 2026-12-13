#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C46: rebuild libc++/libc++abi from this worktree into sysroot-C46, then
# build the runtime-parity probe (host SDK) and record its host golden output.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -x "$cand/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C46-build: SKIP no build tree with arm64 toolchain" >&2; exit 2; }
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BASE/sysroot-C46
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$BASE/../coord
OBJ=$BASE/out/arm64-obj-C46
OUT=$ROOT/out/C46
mkdir -p "$OUT/bin" "$SYSROOT/usr/lib" "$SYSROOT/usr/local/bin"
cd "$ROOT" || exit 1
[ -d "$SDK" ] || { echo "C46-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "C46-build: SKIP no sysroot at $SYSROOT" >&2; exit 2; }
_deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C46-build: FAIL buildlock busy >1800s" >&2; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C46 %s C46-build\n' "$$" > "$COORD/buildlock/owner"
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
echo "C46-build: libcxx_dylib (arm64) -> sysroot-C46 + SDK"
bmake -C "$ROOT/Libraries" "$@" -j4 libcxx_dylib
echo "C46-build: libunwind.dylib (arm64) -> sysroot-C46 + SDK"
bmake -C "$ROOT/Libraries/Libsystem" "$@" -j4 libunwind.dylib
[ -f "$SYSROOT/usr/lib/libc++.1.dylib" ] || { echo "C46-build: FAIL libc++.1.dylib not staged" >&2; exit 1; }
[ -f "$SYSROOT/usr/lib/libc++abi.dylib" ] || { echo "C46-build: FAIL libc++abi.dylib not staged" >&2; exit 1; }
[ -f "$SYSROOT/usr/lib/system/libunwind.dylib" ] || { echo "C46-build: FAIL libunwind.dylib not staged" >&2; exit 1; }
if [ -f "$ROOT/tools/tests/C46-probe.cpp" ]; then
    echo "C46-build: probe (host SDK -> same binary host+guest)"
    xcrun clang++ -std=c++23 -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -arch arm64 -mmacosx-version-min=26.0 -o "$OUT/bin/C46-probe" "$ROOT/tools/tests/C46-probe.cpp"
    "$OUT/bin/C46-probe" > "$ROOT/tools/tests/C46-probe.host.txt" || { echo "C46-build: FAIL host probe" >&2; cat "$ROOT/tools/tests/C46-probe.host.txt"; exit 1; }
    cp -f "$OUT/bin/C46-probe" "$SYSROOT/usr/local/bin/C46-probe"
    chmod +x "$SYSROOT/usr/local/bin/C46-probe"
fi
shasum -a 256 "$SYSROOT/usr/lib/libc++.1.dylib" "$SYSROOT/usr/lib/libc++abi.dylib" "$SYSROOT/usr/lib/system/libunwind.dylib"
echo "C46-build: PASS"
