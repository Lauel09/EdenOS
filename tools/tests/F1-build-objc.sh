#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
cd "$ROOT" || exit 1
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "F1-build-objc: FAIL buildlock busy" >&2; exit 1; }
    sleep 2
done
printf 'F1 %s F1-build-objc\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
unset MACOSX_DEPLOYMENT_TARGET
OBJDIR="$BUILD/out/arm64-obj/Users/solus/Documents/eden/eden-os/Libraries/objc4"
[ -f "$OBJDIR/libobjc.A.a" ] || { echo "F1-build-objc: SKIP no seeded libobjc.A.a at $OBJDIR" >&2; exit 2; }
mkdir -p "$OBJDIR/runtime"
"$TC/usr/bin/clang" -ObjC++ --target=arm64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 -momit-leaf-frame-pointer -fdollars-in-identifiers -fobjc-legacy-dispatch -fno-objc-convert-messages-to-runtime-calls -fblocks -Wno-deprecated-declarations -I"$ROOT/Libraries/objc4/runtime" -I"$ROOT/Kernel/xnu/bsd" -I"$OBJDIR/../Libsystem/libsystem_kernel/mig_hdr/include" -I"$ROOT/Libraries/objc4/../Libsystem/private" -I"$ROOT/Libraries/objc4/../Libsystem/libsystem_blocks" -I"$SDK/usr/local/include" -I"$SDK/usr/local/include/kernel" -I"$SDK/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders" -I"$BUILD/out/arm64-obj/arm64" -D_LIBC_NO_FEATURE_VERIFICATION -DTARGET_OS_IOSMAC=0 -DTARGET_OS_OSX=1 -D__OBJC2__ -DSUPPORT_PREOPT -DNDEBUG -DSUPPORT_DIRECT_THREAD_KEYS -DSUPPORT_RETURN_AUTORELEASE -DSUPPORT_NONPOINTER_ISA -std=gnu++14 '-D_LIBCPP_VISIBLE=""' -fexceptions -c "$ROOT/Libraries/objc4/runtime/objc-exception.mm" -o "$OBJDIR/runtime/objc-exception.o"
cp -f "$OBJDIR/runtime/objc-exception.o" "$OBJDIR/objc-exception.o"
"$TC/usr/bin/clang" --target=arm64-apple-darwin -x assembler-with-cpp -mmacos-version-min=10.15 --sysroot="$SDK" -fpic -DTARGET_OS_IOSMAC=0 -DTARGET_OS_OSX=1 -D_LIBC_NO_FEATURE_VERIFICATION -D__OBJC2__ -DSUPPORT_PREOPT -DSUPPORT_NONPOINTER_ISA -I"$ROOT/Libraries/objc4/runtime" -I"$OBJDIR/runtime" -c "$ROOT/Libraries/objc4/runtime/Messengers.subproj/objc-msg-arm64.s" -o "$OBJDIR/runtime/Messengers.subproj/objc-msg-arm64.o"
cp -f "$OBJDIR/runtime/Messengers.subproj/objc-msg-arm64.o" "$OBJDIR/objc-msg-arm64.o"
"$TC/usr/bin/clang" --target=arm64-apple-darwin -x assembler-with-cpp -mmacos-version-min=10.15 --sysroot="$SDK" -fpic -DTARGET_OS_IOSMAC=0 -DTARGET_OS_OSX=1 -D_LIBC_NO_FEATURE_VERIFICATION -D__OBJC2__ -DSUPPORT_PREOPT -DSUPPORT_NONPOINTER_ISA -I"$ROOT/Libraries/objc4/runtime" -I"$OBJDIR/runtime" -c "$ROOT/Libraries/objc4/runtime/objc-sel-table.s" -o "$OBJDIR/runtime/objc-sel-table.o"
cp -f "$OBJDIR/runtime/objc-sel-table.o" "$OBJDIR/objc-sel-table.o"
for o in "$OBJDIR"/runtime/*.o "$OBJDIR"/runtime/Messengers.subproj/*.o; do cp -f "$o" "$OBJDIR/"; done
rm -f "$OBJDIR/libobjc.A.a" "$OBJDIR/libobjc.A.dylib"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD RAVYN_SDKROOT"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 CpuArch=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64" LD="$TC/usr/bin/ld64" HOST_LD="$TC/usr/bin/ld64"
cd "$ROOT/Libraries/objc4"
env -u SUBDIR bmake "$@" -j2 libobjc.A.a
env -u SUBDIR bmake "$@" -j2 all
[ -f "$SYSROOT/usr/lib/libobjc.A.dylib" ] || { echo "F1-build-objc: FAIL libobjc.A.dylib not staged" >&2; exit 1; }
shasum -a 256 "$SYSROOT/usr/lib/libobjc.A.dylib"
echo "F1-build-objc: PASS libobjc.A staged"
