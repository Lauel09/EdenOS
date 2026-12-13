#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
cd "$ROOT" || exit 1
[ -d "$SDK" ] || { echo "F1-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "F1-build: SKIP toolchain clang missing" >&2; exit 2; }
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "F1-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'F1 %s F1-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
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
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD RAVYN_SDKROOT"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
for lib in libsystem_containermanager libsystem_collections libsystem_configuration libsystem_networkextension libsystem_eligibility libsystem_symptoms libsystem_secinit; do
    echo "F1-build: $lib (arm64) -> sysroot-arm64 + SDK"
    bmake -C "$ROOT/Libraries/Libsystem/$lib" "$@" -j2 all
    [ -f "$SYSROOT/usr/lib/system/$lib.dylib" ] || { echo "F1-build: FAIL $lib.dylib not staged" >&2; exit 1; }
done
echo "F1-build: libsystem_platform (arm64)"
bmake -C "$ROOT/Libraries/Libsystem/libsystem_platform/dylib" "$@" -j2 all
[ -f "$SYSROOT/usr/lib/system/libsystem_platform.dylib" ] || { echo "F1-build: FAIL libsystem_platform.dylib not staged" >&2; exit 1; }
echo "F1-build: libxpc (arm64)"
bmake -C "$ROOT/Libraries/Libsystem/libxpc" "$@" -j2 all
[ -f "$SYSROOT/usr/lib/system/libxpc.dylib" ] || { echo "F1-build: FAIL libxpc.dylib not staged" >&2; exit 1; }
echo "F1-build: PASS libs staged"
mkdir -p "$SYSROOT/usr/local/bin"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 -fblocks -o "$SYSROOT/usr/local/bin/f1xpcecho" "$ROOT/tools/tests/F1-xpcecho.c" -L"$SYSROOT/usr/lib/system" -lxpc -ldispatch
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 -o "$SYSROOT/usr/local/bin/f1unimplprobe" "$ROOT/tools/tests/F1-unimplprobe.c" -L"$SYSROOT/usr/lib/system" -lsystem_collections -lxpc
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 -fblocks -o "$SYSROOT/usr/local/bin/c3xpcprobe" "$ROOT/tools/tests/C3-xpcprobe.c" -L"$SYSROOT/usr/lib/system" -lxpc
shasum -a 256 "$SYSROOT/usr/lib/system/libxpc.dylib" "$SYSROOT/usr/local/bin/c3xpcprobe" "$SYSROOT/usr/lib/system/libsystem_platform.dylib" "$SYSROOT/usr/local/bin/f1xpcecho" "$SYSROOT/usr/local/bin/f1unimplprobe" "$SYSROOT"/usr/lib/system/libsystem_*.dylib
echo "F1-build: PASS probes staged /usr/local/bin/f1xpcecho /usr/local/bin/f1unimplprobe"
