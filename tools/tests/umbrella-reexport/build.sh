#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/F13

[ -d "$SDK" ] || { echo "F13-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "F13-build: SKIP toolchain clang missing" >&2; exit 2; }

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "F13-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'F13 %s F13-build\n' "$$" > "$COORD/buildlock/owner"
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
command -v bison >/dev/null && export YACC="$(command -v bison) -y"
command -v flex >/dev/null && export LEX="$(command -v flex)"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK \
    MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++

mkdir -p "$OUT"
for d in "$ROOT/Frameworks/ApplicationServices" "$ROOT/Frameworks/Cocoa" \
         "$ROOT/Frameworks/ColorSync" "$ROOT"/Frameworks/ApplicationServices/*/; do
    find "$BUILD/out/arm64-obj$d" -name '*.o' -delete 2>/dev/null || true
    rm -f "$BUILD/out/arm64-obj$d"/*.a 2>/dev/null || true
done

for fw in ColorSync ApplicationServices/ATS ApplicationServices/ATSUI \
    ApplicationServices/HIServices ApplicationServices/PrintCore \
    ApplicationServices/QD ApplicationServices/ColorSyncLegacy \
    ApplicationServices/SpeechSynthesis ApplicationServices Cocoa; do
    echo "F13-build: $fw"
    bmake -C "$ROOT/Frameworks/$fw" "$@" -j2 all || { echo "F13-build: FAIL $fw" >&2; exit 1; }
done

for f in \
  System/Library/Frameworks/ColorSync.framework/Versions/A/ColorSync \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ATS.framework/Versions/A/ATS \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ATSUI.framework/Versions/A/ATSUI \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ColorSyncLegacy.framework/Versions/A/ColorSyncLegacy \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/HIServices.framework/Versions/A/HIServices \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/PrintCore.framework/Versions/A/PrintCore \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/QD.framework/Versions/A/QD \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/SpeechSynthesis.framework/Versions/A/SpeechSynthesis \
  System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa; do
    [ -f "$SYSROOT/$f" ] || { echo "F13-build: FAIL not staged $f" >&2; exit 1; }
    echo "F13-build: staged $f $(shasum -a 256 "$SYSROOT/$f" | cut -c1-16)"
done

"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 -O1 -o "$OUT/umbrella-probe" \
    "$ROOT/tools/tests/umbrella-reexport/probe.c" -ldl \
    --ld-path="$TC/usr/bin/ld64" || { echo "F13-build: FAIL probe link" >&2; exit 1; }
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 -O1 -o "$OUT/umbrella-linkprobe" \
    "$ROOT/tools/tests/umbrella-reexport/linkprobe.c" \
    -F"$SDK/System/Library/Frameworks" -framework ApplicationServices \
    -framework Cocoa --ld-path="$TC/usr/bin/ld64" \
    || { echo "F13-build: FAIL linkprobe link" >&2; exit 1; }

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/umbrella-reexport"
cp -f "$OUT/umbrella-probe" "$SYSROOT/usr/local/bin/umbrella-probe"
cp -f "$OUT/umbrella-linkprobe" "$SYSROOT/usr/local/bin/umbrella-linkprobe"
cp -f "$ROOT/tools/tests/umbrella-reexport/probe.host.txt" \
    "$SYSROOT/usr/local/share/umbrella-reexport/probe.host.txt"
cp -f "$ROOT/tools/tests/umbrella-reexport/linkprobe.host.txt" \
    "$SYSROOT/usr/local/share/umbrella-reexport/linkprobe.host.txt"
chmod 755 "$SYSROOT/usr/local/bin/umbrella-probe" "$SYSROOT/usr/local/bin/umbrella-linkprobe"
echo "F13-build: PASS"
