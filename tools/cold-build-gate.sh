#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Single-command cold-build + boot gate for EdenOS (arm64 | amd64).
#
# Wipes ../build/sysroot-<arch>, the arch SDK (ravynOS-arm64.sdk / EdenOS-amd64.sdk),
# and the Ninja build dir (preserving ../build/ccache and Default.xctoolchain), builds
# everything in one command via CMake + Ninja + ccache, and on arm64 boots
# tools/tests/A64-ladder.sh asserting R1-R9 PASS.
# (amd64 never boots a VM in this gate; --skip-boot is enforced on amd64.)
#
# Usage:
#   tools/cold-build-gate.sh [--arch arm64|amd64] [--skip-boot] [--check-only] [--sdk-check-only] [-h|--help]

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}"
ARCH="arm64"
SKIP_BOOT=0
CHECK_ONLY=0
SDK_CHECK_ONLY=0

usage() {
    echo "usage: $0 [--arch arm64|amd64] [--skip-boot] [--check-only] [--sdk-check-only] [-h|--help]"
}

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            [ $# -ge 2 ] || { usage >&2; exit 2; }
            ARCH="$2"
            shift 2
            ;;
        --arch=*)
            ARCH="${1#--arch=}"
            shift
            ;;
        --skip-boot)
            SKIP_BOOT=1
            shift
            ;;
        --check-only)
            CHECK_ONLY=1
            SKIP_BOOT=1
            shift
            ;;
        --sdk-check-only)
            SDK_CHECK_ONLY=1
            CHECK_ONLY=1
            SKIP_BOOT=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            usage >&2
            exit 2
            ;;
    esac
done

case "$ARCH" in
    arm64)
        CMAKE_PRESET="arm64"
        SDK_DIR="$( (CDPATH= cd -P -- "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
        EXTRA_NINJA_DIR=""
        ;;
    amd64)
        CMAKE_PRESET="x86_64"
        SDK_DIR="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        EXTRA_NINJA_DIR="$BUILD/ninja-amd64"
        if [ "$SKIP_BOOT" = 0 ]; then
            echo "==> cold-build-gate: enforcing --skip-boot on amd64 (build gates never boot an amd64 VM)"
            SKIP_BOOT=1
        fi
        ;;
    *)
        echo "cold-build-gate: unsupported --arch '$ARCH' (expected arm64|amd64)" >&2
        usage >&2
        exit 2
        ;;
esac

SYSROOT_DIR="$BUILD/sysroot-$ARCH"
NINJA_DIR="$BUILD/ninja-$CMAKE_PRESET"

cd "$ROOT"
. "$ROOT/tools/lib/combine-guard.sh"
export CCACHE_DIR="${EDEN_CCACHE_DIR:-$BUILD/ccache}"
export CCACHE_BASEDIR="$(dirname "$ROOT")"
export CCACHE_SLOPPINESS="time_macros,include_file_mtime,pch_defines,file_stat_matches"
export CCACHE_MAXSIZE="${EDEN_CCACHE_MAXSIZE:-20G}"

# The Default.xctoolchain clang-17 symlink is not created or repointed by any
# script on this branch's clean-build path (tools/fleet/host-clang.sh belongs
# to track/ref-upgrade, not this track): cold-build-gate.sh preserves
# Default.xctoolchain and llvm-arm64 across the wipe, and bootstrap-toolchain.sh
# exits immediately when clang already exists.  Assert the symlink still
# resolves to an arm64-runnable compiler before the build, after the
# toolchain/Developer stage, and at the end without ever touching the symlink
# or the packaged x86_64 toolchain.
assert_toolchain_clang_arm64() {
    _phase=$1
    _tc="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
    _lipo=/usr/bin/lipo
    [ -x "$_lipo" ] || _lipo=$(command -v lipo 2>/dev/null || true)
    if [ -z "$_lipo" ]; then
        echo "FAIL: lipo missing; cannot verify toolchain clang architecture ($_phase)" >&2
        exit 1
    fi
    _checked=
    for _name in clang-17 clang clang++; do
        _path="$_tc/$_name"
        if [ ! -e "$_path" ]; then
            echo "FAIL: toolchain compiler missing: $_path ($_phase)" >&2
            exit 1
        fi
        _archs=$("$_lipo" -archs "$_path" 2>/dev/null || true)
        case " $_archs " in
            *" arm64 "*|*" arm64e "*) ;;
            *)
                echo "FAIL: toolchain compiler $_path is not arm64-runnable ($_phase; archs: ${_archs:-unknown})" >&2
                exit 1
                ;;
        esac
        _checked="$_checked $_name=$_archs"
    done
    _link=$(readlink "$_tc/clang-17" 2>/dev/null || printf 'regular-file')
    echo "==> cold-build-gate [$ARCH]: toolchain clang arm64 PASS ($_phase): clang-17 -> $_link;$_checked"
}

# Run each cold-build step under a hard timeout (default 1800s; 0 disables).
EDEN_BUILD_STEP_TIMEOUT="${EDEN_BUILD_STEP_TIMEOUT:-1800}"
run_build_step() {
    _label=$1
    shift
    _to=
    if [ "${EDEN_BUILD_STEP_TIMEOUT:-0}" -gt 0 ] 2>/dev/null; then
        _to=$(command -v timeout 2>/dev/null || true)
        if [ -z "$_to" ] && command -v brew >/dev/null 2>&1; then
            _brew_prefix=$(brew --prefix 2>/dev/null || true)
            if [ -n "$_brew_prefix" ] && [ -x "$_brew_prefix/bin/timeout" ]; then
                _to="$_brew_prefix/bin/timeout"
            fi
        fi
    fi
    if [ -n "$_to" ]; then
        echo "==> cold-build-gate [$ARCH]: $_label (timeout ${EDEN_BUILD_STEP_TIMEOUT}s)"
        "$_to" --foreground "$EDEN_BUILD_STEP_TIMEOUT" "$@"
    else
        echo "==> cold-build-gate [$ARCH]: $_label"
        "$@"
    fi
}

start=$(date +%s)
if [ "$CHECK_ONLY" = 0 ]; then
    assert_toolchain_clang_arm64 before-build
    echo "==> cold-build-gate [$ARCH]: wiping $(basename "$SYSROOT_DIR"), $(basename "$SDK_DIR"), and $(basename "$NINJA_DIR") (keeping ccache + toolchain)"
    rm -rf "$SYSROOT_DIR" "$SDK_DIR" "$NINJA_DIR"
    [ -n "$EXTRA_NINJA_DIR" ] && rm -rf "$EXTRA_NINJA_DIR"
    mkdir -p "$CCACHE_DIR"

    run_build_step "cmake --preset $CMAKE_PRESET" cmake --preset "$CMAKE_PRESET"
    assert_toolchain_clang_arm64 after-configure-toolchain-bootstrap
    run_build_step "cmake --build --preset $CMAKE_PRESET --target eden-developer" \
        cmake --build --preset "$CMAKE_PRESET" --target eden-developer
    assert_toolchain_clang_arm64 after-toolchain-developer-stage
    run_build_step "cmake --build --preset $CMAKE_PRESET --target sysroot" \
        cmake --build --preset "$CMAKE_PRESET" --target sysroot
else
    echo "==> cold-build-gate [$ARCH]: --check-only (verifying existing staged artifacts in $SYSROOT_DIR)"
fi

# Verify SDK arch purity: derive forbidden architecture from --arch
# (amd64 forbids arm64-only objects; arm64 forbids x86_64-only objects),
# never from the resolved SDK folder name.
scan_sdk_wrong_arch() {
    _scan_dir="$1"
    _forbid_arch="$2"
    _allow_arch="$3"
    find "$_scan_dir/System/Library" "$_scan_dir/usr/lib" -type f \
        ! -name '*.h' ! -name '*.plist' ! -name '*.tbd' ! -name '*.modulemap' \
        ! -name '*.swiftinterface' ! -name '*.swiftdoc' ! -name '*.swiftmodule' \
        ! -name '*.conf' ! -name '*.json' ! -name '*.txt' ! -name '*.sql' 2>/dev/null | \
        while IFS= read -r _f; do
            _info=$(file -b "$_f" 2>/dev/null || true)
            case "$_info" in
                *Mach-O*|*"ar archive"*)
                    _lipo=$(lipo -info "$_f" 2>/dev/null || true)
                    _check="${_lipo:-$_info}"
                    case "$_check" in
                        *"$_forbid_arch"*)
                            case "$_check" in
                                *"$_allow_arch"*) ;;
                                *) printf '%s (%s)\n' "$_f" "$_check" ;;
                            esac
                            ;;
                    esac
                    ;;
            esac
        done
}

if [ "$ARCH" = "amd64" ] && [ -L "$SDK_DIR" ]; then
    echo "FAIL: amd64 SDK must be a real directory, not a symlink: $SDK_DIR" >&2
    exit 1
fi
if [ ! -d "$SDK_DIR" ]; then
    echo "FAIL: SDK directory missing for --arch $ARCH: $SDK_DIR" >&2
    exit 1
fi
_sdk_real=$(CDPATH= cd -- "$SDK_DIR" && pwd -P)
case "$ARCH" in
    arm64)
        _forbid_arch="x86_64"
        _allow_arch="arm64"
        ;;
    amd64)
        _forbid_arch="arm64"
        _allow_arch="x86_64"
        ;;
esac
_sdk_bad=$(scan_sdk_wrong_arch "$_sdk_real" "$_forbid_arch" "$_allow_arch")
if [ -n "$_sdk_bad" ]; then
    echo "FAIL: SDK arch-purity check failed (--arch=$ARCH, forbid=$_forbid_arch, allow=$_allow_arch, $SDK_DIR -> $_sdk_real):" >&2
    printf '%s\n' "$_sdk_bad" >&2
    exit 1
fi
echo "==> cold-build-gate [$ARCH]: SDK arch-purity check PASS (--arch=$ARCH, forbid=$_forbid_arch, allow=$_allow_arch, $SDK_DIR -> $_sdk_real)"

if [ "$SDK_CHECK_ONLY" = 1 ]; then
    exit 0
fi

eden_assert_combine_not_stub \
    "$SYSROOT_DIR/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
    "cold-build-gate $ARCH" || exit 1
echo "==> cold-build-gate [$ARCH]: staged Combine is real (not temporary link stub)"

echo "==> cold-build-gate [$ARCH]: verifying staged core artifacts (launchd, libsandbox, libpmenergy, libpmsample, libaprutil, libcups, libswiftCore, login, mDNSResponder, fseventsd, CoreFoundation, IOSurface, ColorSync, ImageIO, AudioToolbox, CoreVideo, CoreMedia, VideoToolbox, CoreImage, QuartzCore, AppKit, Security, CoreServices, LaunchServices, FSEvents, HIServices, Carbon, Network, Foundation, SystemConfiguration, CoreGraphics, CoreText, Accessibility, GameController, CoreHaptics, ForceFeedback, CoreBluetooth, CoreML, SecurityInterface, CryptoTokenKit, Contacts, CoreMediaIO, MediaAccessibility, AVFAudio, AVFoundation, ScreenCaptureKit, AVKit, DeviceCheck, OSAKit, UserNotifications + optional Metal/ReportCrash/SkyLightServer/Swift)"
set -- \
    "$SYSROOT_DIR/sbin/launchd" \
    "$SYSROOT_DIR/usr/lib/libsandbox.1.dylib" \
    "$SYSROOT_DIR/usr/lib/libpmenergy.dylib" \
    "$SYSROOT_DIR/usr/lib/libpmsample.dylib" \
    "$SYSROOT_DIR/usr/lib/libaprutil-1.0.dylib" \
    "$SYSROOT_DIR/usr/lib/libcups.2.dylib" \
    "$SYSROOT_DIR/usr/lib/libspeexdsp.1.dylib" \
    "$SYSROOT_DIR/usr/lib/libncurses.5.4.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftCore.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswift_Concurrency.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftSwiftOnoneSupport.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftDarwin.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswift_errno.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftCompatibilitySpan.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswift_DarwinFoundation1.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftos.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftSynchronization.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftObjectiveC.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftCoreGraphics.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftDispatch.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftCoreFoundation.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswift_StringProcessing.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftFoundation.dylib" \
    "$SYSROOT_DIR/usr/lib/swift/libswiftObservation.dylib" \
    "$SYSROOT_DIR/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
    "$SYSROOT_DIR/usr/bin/login" \
    "$SYSROOT_DIR/usr/sbin/mDNSResponder" \
    "$SYSROOT_DIR/usr/sbin/coreaudiod" \
    "$SYSROOT_DIR/usr/libexec/fseventsd" \
    "$SYSROOT_DIR/System/Library/CoreServices/usernoted" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
    "$SYSROOT_DIR/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit" \
    "$SYSROOT_DIR/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface" \
    "$SYSROOT_DIR/System/Library/Frameworks/ColorSync.framework/Versions/A/ColorSync" \
    "$SYSROOT_DIR/System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO" \
    "$SYSROOT_DIR/System/Library/Frameworks/AudioToolbox.framework/Versions/A/AudioToolbox" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia" \
    "$SYSROOT_DIR/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreImage.framework/Versions/A/CoreImage" \
    "$SYSROOT_DIR/System/Library/Frameworks/Security.framework/Versions/A/Security" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/FSEvents" \
    "$SYSROOT_DIR/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices" \
    "$SYSROOT_DIR/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/HIServices.framework/Versions/A/HIServices" \
    "$SYSROOT_DIR/System/Library/Frameworks/Carbon.framework/Versions/A/Carbon" \
    "$SYSROOT_DIR/System/Library/Frameworks/Network.framework/Versions/A/Network" \
    "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
    "$SYSROOT_DIR/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/JavaScriptCore" \
    "$SYSROOT_DIR/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore" \
    "$SYSROOT_DIR/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" \
    "$SYSROOT_DIR/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics" \
    "$SYSROOT_DIR/System/Library/Frameworks/Accessibility.framework/Versions/A/Accessibility" \
    "$SYSROOT_DIR/System/Library/Frameworks/GameController.framework/Versions/A/GameController" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreHaptics.framework/Versions/A/CoreHaptics" \
    "$SYSROOT_DIR/System/Library/Frameworks/ForceFeedback.framework/Versions/A/ForceFeedback" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreBluetooth.framework/Versions/A/CoreBluetooth" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreML.framework/Versions/A/CoreML" \
    "$SYSROOT_DIR/System/Library/Frameworks/SecurityInterface.framework/Versions/A/SecurityInterface" \
    "$SYSROOT_DIR/System/Library/Frameworks/CryptoTokenKit.framework/Versions/A/CryptoTokenKit" \
    "$SYSROOT_DIR/System/Library/Frameworks/Contacts.framework/Versions/A/Contacts" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreMediaIO.framework/Versions/A/CoreMediaIO" \
    "$SYSROOT_DIR/System/Library/Frameworks/MediaAccessibility.framework/Versions/A/MediaAccessibility" \
    "$SYSROOT_DIR/System/Library/Frameworks/AVFAudio.framework/Versions/A/AVFAudio" \
    "$SYSROOT_DIR/System/Library/Frameworks/ScreenCaptureKit.framework/Versions/A/ScreenCaptureKit" \
    "$SYSROOT_DIR/System/Library/Frameworks/AVKit.framework/Versions/A/AVKit" \
    "$SYSROOT_DIR/System/Library/Frameworks/DeviceCheck.framework/Versions/A/DeviceCheck" \
    "$SYSROOT_DIR/System/Library/Frameworks/OSAKit.framework/Versions/A/OSAKit" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio" \
    "$SYSROOT_DIR/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" \
    "$SYSROOT_DIR/System/Library/Frameworks/AVFoundation.framework/Versions/A/AVFoundation" \
    "$SYSROOT_DIR/System/Library/Frameworks/UserNotifications.framework/Versions/A/UserNotifications" \
    "$SYSROOT_DIR/System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement" \
    "$SYSROOT_DIR/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers"
for _opt_fw in Metal _StoreKit_SwiftUI CoreTransferable AppIntents; do
    _opt_bin="$SYSROOT_DIR/System/Library/Frameworks/${_opt_fw}.framework/Versions/A/${_opt_fw}"
    if [ -f "$_opt_bin" ]; then
        set -- "$@" "$_opt_bin"
    fi
done
if [ -f "$SYSROOT_DIR/System/Library/CoreServices/ReportCrash" ]; then
    set -- "$@" "$SYSROOT_DIR/System/Library/CoreServices/ReportCrash"
fi
if [ -f "$SYSROOT_DIR/System/Library/CoreServices/SkyLightServer" ]; then
    set -- "$@" "$SYSROOT_DIR/System/Library/CoreServices/SkyLightServer"
fi
if [ -f "$SYSROOT_DIR/usr/lib/swift/libswiftFoundation.dylib" ]; then
    set -- "$@" "$SYSROOT_DIR/usr/lib/swift/libswiftFoundation.dylib"
fi
if [ -f "$SYSROOT_DIR/usr/lib/swift/libswift_StringProcessing.dylib" ]; then
    set -- "$@" "$SYSROOT_DIR/usr/lib/swift/libswift_StringProcessing.dylib"
fi
sh "$ROOT/tools/fleet/verify-bin.sh" "$ARCH" "$@"

if [ "$ARCH" = "arm64" ]; then
    _swift_fdn_obj_arch="arm64"
else
    _swift_fdn_obj_arch="amd64"
fi
_swift_payload="$BUILD/obj-$_swift_fdn_obj_arch/swift-foundation/libswiftFoundationPayload.a"
if [ ! -f "$_swift_payload" ]; then
    echo "FAIL: cold-build-gate [$ARCH]: missing clean-graph Swift Foundation payload: $_swift_payload" >&2
    exit 1
fi
echo "==> cold-build-gate [$ARCH]: clean-graph Swift payload present: $_swift_payload"


elapsed=$(( $(date +%s) - start ))
echo "==> cold-build-gate [$ARCH]: cold build succeeded in ${elapsed}s"

if command -v ccache >/dev/null 2>&1; then
    CCACHE_DIR="$CCACHE_DIR" ccache -s | grep -E 'Hits:|Misses:|Cache size' || true
fi

if [ "$SKIP_BOOT" = 0 ]; then
    echo "==> cold-build-gate [arm64]: running tools/tests/A64-ladder.sh"
    sh "$ROOT/tools/tests/A64-ladder.sh"
fi
if [ "$SDK_CHECK_ONLY" = 0 ]; then
    assert_toolchain_clang_arm64 end
fi
