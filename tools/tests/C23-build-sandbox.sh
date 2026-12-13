#!/bin/bash
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
OBJROOT=$BUILD/out/arm64-obj
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
cd "$ROOT"
S="$ROOT/Libraries/Libsystem/libsystem_sandbox"
BMAKEV="TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJROOT MACOS_VERSION_MIN=10.15"
OBJ_S=$(cd "$S" && env -u SUBDIR bmake $BMAKEV -V .OBJDIR 2>/dev/null)
(cd "$S" && env -u SUBDIR bmake $BMAKEV d7_rootless.o)
mkdir -p "$OBJ_S"
"$TC/usr/bin/llvm-ar" -r "$OBJ_S/libsystem_sandbox.a" "$OBJ_S/d7_rootless.o" "$OBJ_S/d7_sandbox_data.o" "$OBJ_S/sandbox.o"
grep -q "d7_rootless" "$S/Makefile" && ar t "$OBJ_S/libsystem_sandbox.a" | grep -q "d7_rootless.o"
mkdir -p "$ROOT/out/C23/stage"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -fuse-ld="$TC/usr/bin/ld64" -shared -dylib -o "$ROOT/out/C23/stage/libsystem_sandbox.dylib" \
 -Wl,-force_load,"$OBJ_S/libsystem_sandbox.a" \
 --sysroot="$SDK" -mmacos-version-min=10.15 \
 -Wl,-current_version,1217.0.27 -Wl,-compatibility_version,1 \
 -umbrella System -Wl,-install_name,/usr/lib/system/libsystem_sandbox.dylib
if [ "${C23_INSTALL:-0}" = 1 ]; then
    cp -f "$ROOT/out/C23/stage/libsystem_sandbox.dylib" "$SYSROOT/usr/lib/system/"
    cp -f "$ROOT/out/C23/stage/libsystem_sandbox.dylib" "$SDK/usr/lib/system/"
fi
echo "C23-sandbox-build: PASS"
