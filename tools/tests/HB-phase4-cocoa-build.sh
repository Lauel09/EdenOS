#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-phase4-cocoa-build.sh -- Build & promote Phase 4 AppKit.framework (wired
# onto live SkyLight + IOHID) to ../build/sysroot-arm64 and/or ../build/sysroot-amd64
# under ../coord/buildlock (with ccache enabled), and compile the unmodified
# stock-SDK macOS Cocoa .app on the macOS host against Apple's stock SDK,
# copying each arch binary strictly into its own isolated sysroot.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch)
            [ "$#" -ge 2 ] || { echo "HB-phase4-cocoa-build: --arch requires a value" >&2; exit 2; }
            ARCH_MODE="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            shift
            ;;
        *)
            echo "HB-phase4-cocoa-build: unknown arg: $1 (expected --arch arm64|amd64|both)" >&2
            exit 2
            ;;
    esac
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "HB-phase4-cocoa-build: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK="$COORD/buildlock"

[ -x "$TC/usr/bin/clang" ] || { echo "HB-phase4-cocoa-build: missing toolchain clang" >&2; exit 2; }

CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
if [ -n "$CCACHE_BIN" ]; then
    echo "HB-phase4-cocoa-build: ccache enabled ($CCACHE_BIN)"
else
    echo "HB-phase4-cocoa-build: ccache not found, running clang directly"
fi

APPLE_SDK=$(xcrun --sdk macosx --show-sdk-path)

mkdir -p "$COORD"
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
        rm -rf "$LOCK"
        continue
    fi
    sleep 2
done
printf 'HB-phase4-cocoa %s %s\n' "$$" "$(date)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT

build_one_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _target_arch="arm64"
        _triple="aarch64-apple-darwin"
        _clang_arch="arm64"
        _sysroot="$BUILD/sysroot-arm64"
        _objdir="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_path=""
    else
        _target_arch="x86_64"
        _triple="x86_64-apple-darwin"
        _clang_arch="x86_64"
        _sysroot="$BUILD/sysroot-amd64"
        _objdir="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"
        _extra_path="$ROOT/out/amd64-bringup/bin"
    fi

    [ -d "$_sdk" ] || { echo "HB-phase4-cocoa-build[$_arch]: missing SDK $_sdk" >&2; exit 2; }
    [ -d "$_sysroot" ] || { echo "HB-phase4-cocoa-build[$_arch]: missing sysroot $_sysroot" >&2; exit 2; }

    _wrapdir="$_objdir/tools"
    mkdir -p "$_wrapdir"
    if [ -n "$CCACHE_BIN" ]; then
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/usr/bin/clang" --target=%s "$@"\n' \
            "$CCACHE_BIN" "$TC" "$_triple" > "$_wrapdir/clang-$_arch"
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/usr/bin/clang++" --target=%s "$@"\n' \
            "$CCACHE_BIN" "$TC" "$_triple" > "$_wrapdir/clang++-$_arch"
    else
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=%s "$@"\n' \
            "$TC" "$_triple" > "$_wrapdir/clang-$_arch"
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=%s "$@"\n' \
            "$TC" "$_triple" > "$_wrapdir/clang++-$_arch"
    fi
    chmod +x "$_wrapdir/clang-$_arch" "$_wrapdir/clang++-$_arch"

    echo "HB-phase4-cocoa-build[$_arch]: 1/2 bmake Frameworks/AppKit -> $_sysroot"
    (
        if [ -n "$_extra_path" ] && [ -d "$_extra_path" ]; then
            export PATH="$_extra_path:$PATH"
        fi
        export CC="$_wrapdir/clang-$_arch"
        export CXX="$_wrapdir/clang++-$_arch"
        export MAKEOBJDIRPREFIX="$_objdir"
        export MAKESYSPATH="$ROOT/BSD/share/mk"
        export SYSROOT_DIR="$_sysroot"
        export EDEN_SDKROOT="$_sdk"
        export RAVYN_SDKROOT="$_sdk"
        export TARGET_ARCH="$_target_arch"
        export HOST_CC=/usr/bin/clang
        export HOST_CXX=/usr/bin/clang++
        export CFLAGS="-Wno-incompatible-sysroot"
        unset MACOSX_DEPLOYMENT_TARGET

        if [ "$_arch" = "arm64" ]; then
            VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"

            set --
            export SUBDIR=""
            for v in $VARS; do
                val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
                [ -n "$val" ] && set -- "$@" "$v=$val"
            done
            unset SUBDIR
            set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sysroot" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" \
                MAKEOBJDIRPREFIX="$_objdir" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
            bmake -C "$ROOT/Frameworks/AppKit" "$@" -j4 all
        else
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sysroot" \
                MAKEOBJDIRPREFIX="$_objdir" SKIP_STAGE_DEPS=1 \
                CC="$_wrapdir/clang-$_arch" CXX="$_wrapdir/clang++-$_arch" \
                -j4 TOP_SUBDIR=Frameworks/AppKit all
        fi
    )

    echo "HB-phase4-cocoa-build[$_arch]: 2/2 build unmodified stock-SDK macOS $_clang_arch Cocoa .app"
    APP_BUNDLE="$_sysroot/Applications/HBPhase4Cocoa.app"
    rm -rf "$APP_BUNDLE"
    mkdir -p "$APP_BUNDLE/Contents/MacOS" "$APP_BUNDLE/Contents/Resources"

    /usr/bin/clang -arch "$_clang_arch" -O2 -Wall -Wextra \
        -isysroot "$APPLE_SDK" \
        -mmacosx-version-min=11.0 \
        -fobjc-arc \
        -framework Cocoa \
        -o "$APP_BUNDLE/Contents/MacOS/HBPhase4Cocoa" \
        "$ROOT/tools/tests/HB-phase4-cocoa-app.m"

    cat > "$APP_BUNDLE/Contents/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>HBPhase4Cocoa</string>
    <key>CFBundleIdentifier</key>
    <string>org.edenos.HBPhase4Cocoa</string>
    <key>CFBundleName</key>
    <string>CocoaGate</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>NSPrincipalClass</key>
    <string>NSApplication</string>
</dict>
</plist>
PLIST

    chmod 755 "$APP_BUNDLE/Contents/MacOS/HBPhase4Cocoa"

    echo "HB-phase4-cocoa-build[$_arch]: verifying artifacts, arch isolation & SHAs"
    for p in \
        System/Library/Frameworks/AppKit.framework/Versions/C/AppKit \
        Applications/HBPhase4Cocoa.app/Contents/MacOS/HBPhase4Cocoa; do
        [ -e "$_sysroot/$p" ] || { echo "MISSING $_sysroot/$p" >&2; exit 1; }
        _got_arch=$(lipo -archs "$_sysroot/$p" 2>/dev/null || true)
        if [ "$_got_arch" != "$_clang_arch" ]; then
            echo "ARCH-ISOLATION-FAIL: $_sysroot/$p has arch '$_got_arch', expected '$_clang_arch'" >&2
            exit 1
        fi
        _sha=$(shasum -a 256 "$_sysroot/$p" | awk '{print $1}')
        printf '  [%s] %s (%s) %s\n' "$_arch" "$p" "$_got_arch" "$_sha"
    done
    otool -L "$APP_BUNDLE/Contents/MacOS/HBPhase4Cocoa"
}

case "$ARCH_MODE" in
    arm64) build_one_arch arm64 ;;
    amd64) build_one_arch amd64 ;;
    both)
        build_one_arch arm64
        build_one_arch amd64
        ;;
esac

echo "HB-phase4-cocoa-build: PASS ($ARCH_MODE)"
