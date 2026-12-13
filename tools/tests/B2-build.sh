#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/B2
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "B2-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -f "$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" ] \
    || { echo "B2-build: SKIP arm64 CoreFoundation not staged" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B2-build: SKIP toolchain clang missing" >&2; exit 2; }

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "B2-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'B2 %s B2-build\n' "$$" > "$COORD/buildlock/owner"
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

mkdir -p "$OUT/subs"
stage_placeholder() {
    _name=$1
    _destfw=$2
    _install=$3
    _bin="$OUT/subs/$_name"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin -shared -dylib \
        --sysroot="$SDK" \
        -o "$_bin" "$ROOT/tools/tests/B2-substub.c" \
        "$SYSROOT/usr/lib/libSystem.B.dylib" \
        -Wl,-install_name,"$_install" -Wl,-current_version,1.0.0 \
        -Wl,-compatibility_version,1.0.0 -mmacos-version-min=10.15 \
        --ld-path="$TC/usr/bin/ld64" || { echo "B2-build: FAIL placeholder $_name" >&2; exit 1; }
    for _base in "$SDK" "$SYSROOT"; do
        _dir="$_base/$_destfw/Versions/A"
        mkdir -p "$_dir"
        cp -f "$_bin" "$_dir/$_name"
        rm -f "$_base/$_destfw/Versions/Current"
        ln -s A "$_base/$_destfw/Versions/Current"
        rm -f "$_base/$_destfw/$_name"
        ln -s "Versions/A/$_name" "$_base/$_destfw/$_name"
    done
}

CSFW=System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks
for _sub in AE CarbonCore DictionaryServices FSEvents LaunchServices Metadata OSServices SearchKit SharedFileList; do
    stage_placeholder "$_sub" "$CSFW/$_sub.framework" \
        "/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/$_sub.framework/Versions/A/$_sub"
done

echo "B2-build: Security (arm64)"
bmake -C "$ROOT/Frameworks/Security" "$@" -j2 all || { echo "B2-build: FAIL Security" >&2; exit 1; }
[ -f "$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security" ] \
    || { echo "B2-build: FAIL Security not staged" >&2; exit 1; }

if [ "${B2_REAL_CFNW:-0}" = "1" ]; then
    echo "B2-build: CFNetwork real build attempt"
    mkdir -p "$SDK/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/CFNetwork.framework/Headers"
    for h in CFFTPStream.h CFHost.h CFHTTPAuthentication.h CFHTTPMessage.h CFHTTPStream.h CFNetDiagnostics.h CFNetServices.h CFNetwork.h CFNetworkDefs.h CFSocketStream.h; do
        cp -f "$ROOT/Frameworks/CFNetwork/$h" "$SDK/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/CFNetwork.framework/Headers/$h"
    done
    find "$BUILD/out/arm64-obj$ROOT/Frameworks/CFNetwork" -name '*.o' -delete 2>/dev/null || true
    rm -f "$BUILD/out/arm64-obj$ROOT/Frameworks/CFNetwork/libCFNetwork.a"
    if bmake -C "$ROOT/Frameworks/CFNetwork" "$@" -j2 all; then
        _cfobj="$BUILD/out/arm64-obj$ROOT/Frameworks/CFNetwork/CFNetwork.framework"
        if [ -f "$_cfobj/Versions/A/CFNetwork" ]; then
            for _base in "$SDK" "$SYSROOT"; do
                rm -rf "$_base/System/Library/Frameworks/CFNetwork.framework"
                cp -Rf "$_cfobj" "$_base/System/Library/Frameworks/CFNetwork.framework"
            done
            echo "B2-build: CFNetwork real staged"
        else
            echo "B2-build: CFNetwork obj missing, placeholder" >&2
            B2_REAL_CFNW=0
        fi
    else
        echo "B2-build: CFNetwork real build failed, placeholder" >&2
        B2_REAL_CFNW=0
    fi
fi
if [ "${B2_REAL_CFNW:-0}" != "1" ]; then
    stage_placeholder CFNetwork System/Library/Frameworks/CFNetwork.framework \
        "/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork"
fi

echo "B2-build: CoreServices (arm64)"
bmake -C "$ROOT/Frameworks/CoreServices" "$@" -j2 all || { echo "B2-build: FAIL CoreServices" >&2; exit 1; }
for _sub in AE CarbonCore DictionaryServices FSEvents LaunchServices Metadata OSServices SearchKit SharedFileList; do
    if [ ! -f "$SYSROOT/$CSFW/$_sub.framework/Versions/A/$_sub" ]; then
        echo "B2-build: restaging sub $_sub after CoreServices hook"
        stage_placeholder "$_sub" "$CSFW/$_sub.framework" \
            "/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/$_sub.framework/Versions/A/$_sub"
    fi
    [ -f "$SYSROOT/$CSFW/$_sub.framework/Versions/A/$_sub" ] \
        || { echo "B2-build: FAIL sub $_sub not staged after CoreServices" >&2; exit 1; }
    [ -f "$SDK/$CSFW/$_sub.framework/Versions/A/$_sub" ] \
        || { echo "B2-build: FAIL sub $_sub not in SDK after CoreServices" >&2; exit 1; }
done

echo "B2-build: guest probe"
mkdir -p "$SYSROOT/usr/local/bin"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -Wno-deprecated-declarations \
    --sysroot="$SDK" -F"$SDK/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/B2-sectrust-probe" "$ROOT/tools/tests/B2-sectrust-probe.c" \
    -framework Security -framework CoreFoundation \
    -Wl,-rpath,/System/Library/Frameworks/Security.framework/Versions/A \
    --ld-path="$TC/usr/bin/ld64" || { echo "B2-build: FAIL probe link" >&2; exit 1; }
chmod +x "$SYSROOT/usr/local/bin/B2-sectrust-probe"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 \
    --sysroot="$SDK" \
    -o "$SYSROOT/usr/local/bin/B2-csload-probe" "$ROOT/tools/tests/B2-csload-probe.c" \
    --ld-path="$TC/usr/bin/ld64" || { echo "B2-build: FAIL csload probe link" >&2; exit 1; }
chmod +x "$SYSROOT/usr/local/bin/B2-csload-probe"

echo "B2-build: verify load commands"
dyld_info -linked_dylibs "$SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices" 2>&1 | head -n 30
dyld_info -linked_dylibs "$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security" 2>&1 | head -n 30
echo "B2-build: PASS"
