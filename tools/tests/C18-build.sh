#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/C18
LOG=$OUT/build.log
CC=$TC/usr/bin/clang

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "C18-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "C18-build: SKIP toolchain missing" >&2; exit 2; }

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "C18-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'C18 %s C18-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

: > "$LOG"
clang -fblocks -O0 -g -o "$OUT/C18-xpc-host" "$ROOT/tools/tests/C18-xpc.c" -lm -ldns_services >>"$LOG" 2>&1 || {
    echo "C18-build: FAIL host probe build (log $LOG)" >&2
    exit 1
}
"$OUT/C18-xpc-host" > "$ROOT/tools/tests/C18-xpc.host.txt" 2>&1 || {
    echo "C18-build: FAIL host probe run (see tools/tests/C18-xpc.host.txt)" >&2
    exit 1
}
echo "C18-build: host probe pinned tools/tests/C18-xpc.host.txt"

lock_acquire
_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
cd "$ROOT" || exit 1
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
bmake -C "$ROOT/Libraries/Libsystem/libxpc" "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j2 all >>"$LOG" 2>&1 || {
    echo "C18-build: FAIL libxpc build (log $LOG)" >&2
    exit 1
}
echo "C18-build: libxpc built"
bmake -C "$ROOT/Libraries/Libsystem/libdispatch" "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j2 all >>"$LOG" 2>&1 || {
    echo "C18-build: FAIL libdispatch build (log $LOG)" >&2
    exit 1
}
echo "C18-build: libdispatch built"
bmake -C "$ROOT/Libraries/Libsystem/libsystem_dnssd/libdns_services" "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j2 all >>"$LOG" 2>&1 || {
    echo "C18-build: FAIL libdns_services build (log $LOG)" >&2
    exit 1
}
echo "C18-build: libdns_services built"
_ptbd="$SDK/usr/lib/system/libsystem_platform.tbd"
_ptbd_moved=0
if [ -f "$_ptbd" ]; then mv "$_ptbd" "$_ptbd.c18bak"; _ptbd_moved=1; fi
bmake -C "$ROOT/Libraries/Libsystem/libsystem_pthread" "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j2 all >>"$LOG" 2>&1 || {
    echo "C18-build: FAIL libsystem_pthread build (log $LOG)" >&2
    exit 1
}
if [ "$_ptbd_moved" = 1 ]; then mv "$_ptbd.c18bak" "$_ptbd"; fi
echo "C18-build: libsystem_pthread built"

$CC -fblocks -O0 -g --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
    --sysroot="$SDK" -Wl,-no_uuid \
    -o "$OUT/C18-xpc-guest" "$ROOT/tools/tests/C18-xpc.c" \
    -L"$SDK/usr/lib" -ldns_services -lSystem -lm >>"$LOG" 2>&1 || {
    echo "C18-build: FAIL guest probe build (log $LOG)" >&2
    exit 1
}
file "$OUT/C18-xpc-guest" | grep -q arm64 || { echo "C18-build: FAIL guest probe not arm64" >&2; exit 1; }
echo "C18-build: guest probe built $OUT/C18-xpc-guest"

mkdir -p "$SYSROOT/usr/local/bin"
cp -f "$OUT/C18-xpc-guest" "$SYSROOT/usr/local/bin/C18-xpc"
chmod 755 "$SYSROOT/usr/local/bin/C18-xpc"
for f in usr/lib/system/libxpc.dylib usr/lib/system/libdispatch.dylib usr/lib/libdns_services.dylib usr/lib/system/libsystem_pthread.dylib usr/local/bin/C18-xpc; do
    printf 'C18-artifact %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done | tee "$OUT/artifacts.txt"
cp -f "$SYSROOT/usr/lib/system/libxpc.dylib" "$OUT/libxpc.dylib"
cp -f "$SYSROOT/usr/lib/system/libdispatch.dylib" "$OUT/libdispatch.dylib"
cp -f "$SYSROOT/usr/lib/libdns_services.dylib" "$OUT/libdns_services.dylib"
cp -f "$SYSROOT/usr/lib/system/libsystem_pthread.dylib" "$OUT/libsystem_pthread.dylib"
echo "C18-build: PASS (see $LOG)"
