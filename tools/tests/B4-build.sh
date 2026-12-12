#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/B4
cd "$ROOT" || exit 1
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "B4-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -f "$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" ] \
    || { echo "B4-build: SKIP arm64 CoreFoundation not staged" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B4-build: SKIP toolchain clang missing" >&2; exit 2; }

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "B4-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'B4 %s B4-build\n' "$$" > "$COORD/buildlock/owner"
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

for _h in "$SDK" "$SYSROOT"; do
    _hd="$_h/System/Library/Frameworks/Security.framework/Versions/A/Headers"
    mkdir -p "$_hd"
    cp -f "$ROOT/Frameworks/Security/eden/Security.h" "$_hd/Security.h"
done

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

echo "B4-build: Security (arm64)"
bmake -C "$ROOT/Frameworks/Security" "$@" -j2 all || { echo "B4-build: FAIL Security" >&2; exit 1; }
[ -f "$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security" ] \
    || { echo "B4-build: FAIL Security not staged" >&2; exit 1; }

_ssl="$SYSROOT/private/etc/ssl"
if [ ! -f "$_ssl/cert.pem" ] && [ -f /etc/ssl/cert.pem ]; then
    mkdir -p "$_ssl"
    cp -f /etc/ssl/cert.pem "$_ssl/cert.pem"
    echo "B4-build: staged /etc/ssl/cert.pem (host CA bundle) for SecTrust default roots"
fi

echo "B4-build: guest TLS probe"
mkdir -p "$SYSROOT/usr/local/bin"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -Wno-deprecated-declarations \
    --sysroot="$SDK" -F"$SDK/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/B4-tls-probe" "$ROOT/tools/tests/B4-tls-probe.c" \
    -framework Security -framework CoreFoundation \
    -Wl,-rpath,/System/Library/Frameworks/Security.framework/Versions/A \
    --ld-path="$TC/usr/bin/ld64" || { echo "B4-build: FAIL tls probe link" >&2; exit 1; }
chmod +x "$SYSROOT/usr/local/bin/B4-tls-probe"

"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 \
    --sysroot="$SDK" \
    -o "$SYSROOT/usr/local/bin/B4-staticnet" "$ROOT/tools/tests/B4-staticnet.c" \
    --ld-path="$TC/usr/bin/ld64" || { echo "B4-build: FAIL staticnet link" >&2; exit 1; }
chmod +x "$SYSROOT/usr/local/bin/B4-staticnet"

"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -Wno-deprecated-declarations \
    --sysroot="$SDK" -F"$SDK/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/B4-sectrust-probe" "$ROOT/tools/tests/B4-hostprobe.c" \
    -framework Security -framework CoreFoundation \
    -Wl,-rpath,/System/Library/Frameworks/Security.framework/Versions/A \
    --ld-path="$TC/usr/bin/ld64" || { echo "B4-build: FAIL sectrust probe link" >&2; exit 1; }
chmod +x "$SYSROOT/usr/local/bin/B4-sectrust-probe"

echo "B4-build: verify load commands"
dyld_info -linked_dylibs "$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security" 2>&1 | head -n 10
dyld_info -linked_dylibs "$SYSROOT/usr/local/bin/B4-tls-probe" 2>&1 | head -n 10
shasum -a 256 "$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security" "$SYSROOT/usr/local/bin/B4-tls-probe" "$SYSROOT/usr/local/bin/B4-sectrust-probe" "$SYSROOT/usr/local/bin/B4-staticnet" 2>/dev/null | sed 's/^/B4-sha /'
echo "B4-build: PASS"
