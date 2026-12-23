#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-visionkit.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS VisionKit.framework (APP-COTEDITOR-VISIONKIT-1).
#
# Usage:
#   sh tools/build-visionkit.sh [--arch arm64|amd64|x86_64|both]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|x86_64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|x86_64|both]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    x86_64) ARCH_MODE="amd64" ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|x86_64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-${BUILD_ROOT:-$PARENT/build}}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK="${SDK:-$(eden_find_sdk)}"
VK_ROOT="$ROOT/Frameworks/VisionKit"

[ -f "$VK_ROOT/VisionKit.swift" ] || { echo "FAIL: missing $VK_ROOT/VisionKit.swift" >&2; exit 1; }
[ -f "$VK_ROOT/Info.plist" ] || { echo "FAIL: missing $VK_ROOT/Info.plist" >&2; exit 1; }

acquire_lock() {
    mkdir -p "$(dirname "$LOCK")"
    _i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        _i=$((_i + 1))
        if [ "$_i" -gt 120 ]; then
            echo "FAIL: timeout waiting for buildlock $LOCK" >&2
            exit 1
        fi
        sleep 1
    done
}

release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
}

rewrite_deps() {
    _dylib="$1"
    for _dep in \
        libswiftCore.dylib \
        libswiftDarwin.dylib \
        libswiftDispatch.dylib \
        libswiftObjectiveC.dylib \
        libswiftCoreGraphics.dylib \
        libswiftCoreFoundation.dylib \
        libswiftFoundation.dylib \
        libswiftAppKit.dylib \
        libswift_Concurrency.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftos.dylib
    do
        install_name_tool -change "@rpath/$_dep" "/usr/lib/swift/$_dep" "$_dylib" 2>/dev/null || true
    done
    codesign -f -s - "$_dylib" 2>/dev/null || true
}

verify_dylib() {
    _dylib="$1"
    _expected_arch="$2"
    _expected_id="$3"
    _verify_arch="$_expected_arch"
    if [ "$_verify_arch" = "x86_64" ]; then
        _verify_arch="amd64"
    fi

    _got_arch=$(lipo -archs "$_dylib")
    [ "$_got_arch" = "$_expected_arch" ] || { echo "FAIL: $_dylib arch=$_got_arch != $_expected_arch" >&2; exit 1; }
    _got_id=$(otool -D "$_dylib" | tail -n +2 | head -n 1)
    [ "$_got_id" = "$_expected_id" ] || { echo "FAIL: $_dylib id=$_got_id != $_expected_id" >&2; exit 1; }
    if otool -L "$_dylib" | tail -n +2 | grep -qE "homebrew|/usr/local|/Users/|@rpath|/Library/Developer|/Applications/Xcode"; then
        echo "FAIL: $_dylib has forbidden linkage:" >&2
        otool -L "$_dylib" >&2
        exit 1
    fi
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_verify_arch" "$_dylib"
}

build_arch() {
    _arch="$1"
    _sysroot="$BUILD/sysroot-$_arch"
    _objdir="$BUILD/obj-visionkit-$_arch"
    _sdk_stage="$BUILD/sdk-edenos-$_arch"

    if [ "$_arch" = "arm64" ]; then
        _slice_arch="arm64"
        _target="arm64-apple-macos14.0"
        _swift_extra=""
    else
        _slice_arch="x86_64"
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    _swift_sys="$_sysroot/usr/lib/swift"
    _eden_appkit_fw="$_sysroot/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    _eden_fdn_fw="$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _eden_cg_fw="$_sysroot/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    _eden_imageio_fw="$_sysroot/System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO"

    [ -d "$_swift_sys" ] || { echo "FAIL: missing $_swift_sys" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswift_Concurrency.dylib" ] || { echo "FAIL: missing $_swift_sys/libswift_Concurrency.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftFoundation.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftFoundation.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCoreFoundation.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCoreFoundation.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCoreGraphics.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCoreGraphics.dylib" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftAppKit.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftAppKit.dylib" >&2; exit 1; }
    [ -f "$_eden_appkit_fw" ] || { echo "FAIL: missing $_eden_appkit_fw" >&2; exit 1; }
    [ -f "$_eden_fdn_fw" ] || { echo "FAIL: missing $_eden_fdn_fw" >&2; exit 1; }
    [ -f "$_eden_cg_fw" ] || { echo "FAIL: missing $_eden_cg_fw" >&2; exit 1; }

    rm -rf "$_objdir"
    mkdir -p "$_objdir"
    echo "==> [build-visionkit][$_arch] Building VisionKit.framework ($_target)"

    # 1. Compile Swift VisionKit module with library evolution enabled
    # shellcheck disable=SC2086
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -module-name VisionKit \
        -target "$_target" -sdk "$SDK" $_swift_extra \
        -emit-module -emit-module-path "$_objdir/VisionKit.swiftmodule" \
        -emit-module-interface-path "$_objdir/VisionKit.swiftinterface" \
        -c "$VK_ROOT/VisionKit.swift" \
        -o "$_objdir/VisionKit.o"

    # 2. Link VisionKit.framework dylib against EdenOS AppKit, Foundation, CoreGraphics & Swift stdlib
    _imageio_link=""
    if [ -f "$_eden_imageio_fw" ]; then
        _imageio_link="$_eden_imageio_fw"
    fi

    # shellcheck disable=SC2086
    clang -arch "$_slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/VisionKit.framework/Versions/A/VisionKit \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$_objdir/VisionKit.o" \
        "$_eden_appkit_fw" \
        "$_eden_fdn_fw" \
        "$_eden_cg_fw" \
        $_imageio_link \
        "$_swift_sys/libswiftCore.dylib" \
        "$_swift_sys/libswiftDarwin.dylib" \
        "$_swift_sys/libswiftDispatch.dylib" \
        "$_swift_sys/libswiftObjectiveC.dylib" \
        "$_swift_sys/libswiftCoreFoundation.dylib" \
        "$_swift_sys/libswiftCoreGraphics.dylib" \
        "$_swift_sys/libswiftFoundation.dylib" \
        "$_swift_sys/libswiftAppKit.dylib" \
        "$_swift_sys/libswift_Concurrency.dylib" \
        -lobjc -lSystem \
        -o "$_objdir/VisionKit"

    rewrite_deps "$_objdir/VisionKit"
    verify_dylib "$_objdir/VisionKit" "$_slice_arch" "/System/Library/Frameworks/VisionKit.framework/Versions/A/VisionKit"

    # 3. Stage into sysroot and sdk-edenos
    _fw_dir="$_sysroot/System/Library/Frameworks/VisionKit.framework"
    _sdk_fw_dir="$_sdk_stage/System/Library/Frameworks/VisionKit.framework"
    _mod_sdk="$_sdk_fw_dir/Versions/A/Modules/VisionKit.swiftmodule"

    echo "==> [build-visionkit][$_arch] Staging into $_sysroot and $_sdk_stage"
    acquire_lock
    trap release_lock EXIT

    if [ -L "$_sdk_fw_dir" ]; then
        rm -f "$_sdk_fw_dir"
    fi

    mkdir -p "$_fw_dir/Versions/A/Resources" \
             "$_fw_dir/Versions/A/Modules/VisionKit.swiftmodule" \
             "$_mod_sdk"

    cp -f "$_objdir/VisionKit" "$_fw_dir/Versions/A/VisionKit"
    cp -f "$VK_ROOT/Info.plist" "$_fw_dir/Versions/A/Resources/Info.plist"
    cp -f "$_objdir/VisionKit.swiftmodule" "$_fw_dir/Versions/A/Modules/VisionKit.swiftmodule/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/VisionKit.swiftinterface" "$_fw_dir/Versions/A/Modules/VisionKit.swiftmodule/${_slice_arch}-apple-macos.swiftinterface"
    cp -f "$_objdir/VisionKit.swiftmodule" "$_mod_sdk/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/VisionKit.swiftinterface" "$_mod_sdk/${_slice_arch}-apple-macos.swiftinterface"

    ln -sfn A "$_fw_dir/Versions/Current"
    ln -sfn Versions/Current/VisionKit "$_fw_dir/VisionKit"
    ln -sfn Versions/Current/Resources "$_fw_dir/Resources"
    ln -sfn Versions/Current/Modules "$_fw_dir/Modules"

    ln -sfn A "$_sdk_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Modules "$_sdk_fw_dir/Modules"

    release_lock
    trap - EXIT

    # 4. Audit all 19 coteditor VisionKit ABI symbols
    echo "==> [build-visionkit][$_arch] Auditing 19 exported ABI symbols"
    _missing=0
    _found=0
    for _sym in \
        '_$s9VisionKit13ImageAnalysisC10transcriptSSvg' \
        '_$s9VisionKit13ImageAnalysisCMn' \
        '_$s9VisionKit13ImageAnalyzerC13AnalysisTypesV4textAEvgZ' \
        '_$s9VisionKit13ImageAnalyzerC13AnalysisTypesVMa' \
        '_$s9VisionKit13ImageAnalyzerC13AnalysisTypesVMn' \
        '_$s9VisionKit13ImageAnalyzerC13AnalysisTypesVs10SetAlgebraAAMc' \
        '_$s9VisionKit13ImageAnalyzerC13ConfigurationVMa' \
        '_$s9VisionKit13ImageAnalyzerC13ConfigurationVyAeC13AnalysisTypesVcfC' \
        '_$s9VisionKit13ImageAnalyzerC7analyze_11orientation13configurationAA0C8AnalysisCSo7NSImageC_So26CGImagePropertyOrientationVAC13ConfigurationVtYaKF' \
        '_$s9VisionKit13ImageAnalyzerC7analyze_11orientation13configurationAA0C8AnalysisCSo7NSImageC_So26CGImagePropertyOrientationVAC13ConfigurationVtYaKFTu' \
        '_$s9VisionKit13ImageAnalyzerCACycfc' \
        '_$s9VisionKit13ImageAnalyzerCMa' \
        '_$s9VisionKit24ImageAnalysisOverlayViewC16InteractionTypesV13textSelectionAEvgZ' \
        '_$s9VisionKit24ImageAnalysisOverlayViewC16InteractionTypesVMa' \
        '_$s9VisionKit24ImageAnalysisOverlayViewC25preferredInteractionTypesAC0hI0Vvs' \
        '_$s9VisionKit24ImageAnalysisOverlayViewC26selectableItemsHighlightedSbvs' \
        '_$s9VisionKit24ImageAnalysisOverlayViewC8analysisAA0cD0CSgvs' \
        '_$s9VisionKit24ImageAnalysisOverlayViewCMa' \
        '_$s9VisionKit24ImageAnalysisOverlayViewCMn'
    do
        if nm -gU "$_fw_dir/Versions/A/VisionKit" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "FAIL: [$_arch] VisionKit.framework missing $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || exit 1
    echo "BUILD-VISIONKIT-PASS [$_arch] symbols=${_found}/19"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-VISIONKIT-ALL-PASS arches=arm64,amd64"
        ;;
esac
