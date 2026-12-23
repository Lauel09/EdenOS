#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-charts.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS Charts.framework (APP-ITERM2-CHARTS-1).
#
# Usage:
#   sh tools/build-charts.sh [--arch arm64|amd64|both]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both]"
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
CHARTS_ROOT="$ROOT/Frameworks/Charts"
OAG_SRC="$ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
OC_INC="$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
SUICORE_INC="$ROOT/Frameworks/SwiftUICore/EdenSwiftUICore/include"

[ -f "$CHARTS_ROOT/Charts.swift" ] || { echo "FAIL: missing $CHARTS_ROOT/Charts.swift" >&2; exit 1; }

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
        libswiftObservation.dylib \
        libswiftQuartzCore.dylib \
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
    _objdir="$BUILD/obj-charts-$_arch"
    _sdk_stage="$BUILD/sdk-edenos-$_arch"
    _sui_obj="$BUILD/obj-swiftui-$_arch"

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
    _eden_fdn_fw="$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _eden_cg_fw="$_sysroot/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    _eden_sui_fw="$_sysroot/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"
    _eden_suicore_fw="$_sysroot/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"

    [ -d "$_swift_sys" ] || { echo "FAIL: missing $_swift_sys" >&2; exit 1; }
    [ -f "$_swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $_swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$_eden_sui_fw" ] || { echo "FAIL: missing $_eden_sui_fw (run tools/build-swiftui.sh --arch $_arch first)" >&2; exit 1; }
    [ -f "$_eden_suicore_fw" ] || { echo "FAIL: missing $_eden_suicore_fw (run tools/build-swiftui.sh --arch $_arch first)" >&2; exit 1; }
    [ -d "$_sdk_stage/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules" ] || { echo "FAIL: missing SwiftUI modules in $_sdk_stage (run tools/build-swiftui.sh --arch $_arch first)" >&2; exit 1; }
    [ -d "$_sui_obj/spi_inc" ] || { echo "FAIL: missing $_sui_obj/spi_inc (run tools/build-swiftui.sh --arch $_arch first)" >&2; exit 1; }
    [ -f "$_eden_fdn_fw" ] || { echo "FAIL: missing $_eden_fdn_fw" >&2; exit 1; }
    [ -f "$_eden_cg_fw" ] || { echo "FAIL: missing $_eden_cg_fw" >&2; exit 1; }

    rm -rf "$_objdir"
    mkdir -p "$_objdir"
    echo "==> [build-charts][$_arch] Building Charts.framework ($_target)"

    # 1. Compile Swift Charts module with library evolution enabled against EdenOS SwiftUI/SwiftUICore
    # shellcheck disable=SC2086
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -module-name Charts \
        -target "$_target" -sdk "$SDK" $_swift_extra \
        -F "$_sdk_stage/System/Library/PrivateFrameworks" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules" \
        -I "$_sdk_stage/usr/lib/swift" \
        -I "$OC_INC" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -I "$SUICORE_INC" \
        -I "$_sui_obj/spi_inc" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        -emit-module -emit-module-path "$_objdir/Charts.swiftmodule" \
        -emit-module-interface-path "$_objdir/Charts.swiftinterface" \
        -c "$CHARTS_ROOT/Charts.swift" \
        -o "$_objdir/Charts.o"

    # 2. Link Charts.framework dylib against EdenOS SwiftUI, SwiftUICore, Foundation, CoreGraphics & Swift stdlib
    clang -arch "$_slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/Charts.framework/Versions/A/Charts \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$_objdir/Charts.o" \
        "$_eden_sui_fw" \
        "$_eden_suicore_fw" \
        "$_eden_fdn_fw" \
        "$_eden_cg_fw" \
        "$_swift_sys/libswiftCore.dylib" \
        "$_swift_sys/libswiftDarwin.dylib" \
        "$_swift_sys/libswiftDispatch.dylib" \
        "$_swift_sys/libswiftObjectiveC.dylib" \
        "$_swift_sys/libswiftCoreFoundation.dylib" \
        "$_swift_sys/libswiftCoreGraphics.dylib" \
        "$_swift_sys/libswiftFoundation.dylib" \
        -lobjc -lSystem \
        -o "$_objdir/Charts"

    rewrite_deps "$_objdir/Charts"
    verify_dylib "$_objdir/Charts" "$_slice_arch" "/System/Library/Frameworks/Charts.framework/Versions/A/Charts"

    # 3. Stage into sysroot and sdk-edenos
    _fw_dir="$_sysroot/System/Library/Frameworks/Charts.framework"
    _sdk_fw_dir="$_sdk_stage/System/Library/Frameworks/Charts.framework"
    _mod_sdk="$_sdk_fw_dir/Versions/A/Modules/Charts.swiftmodule"

    echo "==> [build-charts][$_arch] Staging into $_sysroot and $_sdk_stage"
    acquire_lock
    trap release_lock EXIT

    if [ -L "$_sdk_fw_dir" ]; then
        rm -f "$_sdk_fw_dir"
    fi

    mkdir -p "$_fw_dir/Versions/A/Resources" \
             "$_fw_dir/Versions/A/Modules/Charts.swiftmodule" \
             "$_mod_sdk"

    cp -f "$_objdir/Charts" "$_fw_dir/Versions/A/Charts"
    cp -f "$CHARTS_ROOT/Info.plist" "$_fw_dir/Versions/A/Resources/Info.plist"
    cp -f "$_objdir/Charts.swiftmodule" "$_fw_dir/Versions/A/Modules/Charts.swiftmodule/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/Charts.swiftinterface" "$_fw_dir/Versions/A/Modules/Charts.swiftmodule/${_slice_arch}-apple-macos.swiftinterface"
    cp -f "$_objdir/Charts.swiftmodule" "$_mod_sdk/${_slice_arch}-apple-macos.swiftmodule"
    cp -f "$_objdir/Charts.swiftinterface" "$_mod_sdk/${_slice_arch}-apple-macos.swiftinterface"

    ln -sfn A "$_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Charts "$_fw_dir/Charts"
    ln -sfn Versions/Current/Resources "$_fw_dir/Resources"
    ln -sfn Versions/Current/Modules "$_fw_dir/Modules"

    ln -sfn A "$_sdk_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Modules "$_sdk_fw_dir/Modules"

    release_lock
    trap - EXIT

    # 4. Audit all 59 iterm2 Charts ABI symbols
    echo "==> [build-charts][$_arch] Auditing 59 exported ABI symbols"
    _missing=0
    _found=0
    for _sym in \
        '_$s6Charts10ChartProxyV8position4forX12CoreGraphics7CGFloatVSgx_tAA9PlottableRzlF' \
        '_$s6Charts10ChartProxyVMa' \
        '_$s6Charts10ChartProxyVMn' \
        '_$s6Charts11BuilderPairVMn' \
        '_$s6Charts11BuilderPairVyxq_GAA12ChartContentA2aERzAaER_rlMc' \
        '_$s6Charts11BuilderPairVyxq_GAA8AxisMarkA2aERzAaER_rlMc' \
        '_$s6Charts12AxisGridLineV8centered6strokeACSbSg_7SwiftUI11StrokeStyleVSgtcfC' \
        '_$s6Charts12AxisGridLineVAA0B4MarkAAWP' \
        '_$s6Charts12AxisGridLineVMa' \
        '_$s6Charts12AxisGridLineVMn' \
        '_$s6Charts12ChartContentPAAE013conformanceTobC0SVvgZ' \
        '_$s6Charts12ChartContentPAAE15foregroundStyleyQrqd__7SwiftUI05ShapeE0Rd__lF' \
        '_$s6Charts12ChartContentPAAE15foregroundStyleyQrqd__7SwiftUI05ShapeE0Rd__lFQOMQ' \
        '_$s6Charts12ChartContentPAAE9lineStyleyQr7SwiftUI06StrokeE0VF' \
        '_$s6Charts12ChartContentPAAE9lineStyleyQr7SwiftUI06StrokeE0VFQOMQ' \
        '_$s6Charts13RectangleMarkV6xStart4xEnd01yD001yE0AcA14PlottableValueVyxG_AjIyq_GAKtcAA0F0RzAaLR_r0_lufC' \
        '_$s6Charts13RectangleMarkVAA12ChartContentAAWP' \
        '_$s6Charts13RectangleMarkVMa' \
        '_$s6Charts13RectangleMarkVMn' \
        '_$s6Charts14AxisMarkPresetV9automaticACvgZ' \
        '_$s6Charts14AxisMarkPresetVMa' \
        '_$s6Charts14AxisMarkValuesV9automaticACvgZ' \
        '_$s6Charts14AxisMarkValuesVMa' \
        '_$s6Charts14AxisValueLabelV8centered6anchor05multiD9Alignment19collisionResolution12offsetsMarks11orientation17horizontalSpacing08verticalO07contentACyxGSbSg_7SwiftUI9UnitPointVSgAO0H0VSgAA0bcd9CollisionJ0VAnA0bcD11OrientationV12CoreGraphics7CGFloatVSgA1_xyXEtcfC' \
        '_$s6Charts14AxisValueLabelVMn' \
        '_$s6Charts14AxisValueLabelVyxGAA0B4MarkAAMc' \
        '_$s6Charts14PlottableValueV5valueyACyxGqd___xtSyRd__lFZ' \
        '_$s6Charts14PlottableValueVMn' \
        '_$s6Charts16AxisMarkPositionV9automaticACvgZ' \
        '_$s6Charts16AxisMarkPositionVMa' \
        '_$s6Charts25AxisValueLabelOrientationV9automaticACvgZ' \
        '_$s6Charts25AxisValueLabelOrientationVMa' \
        '_$s6Charts33AxisValueLabelCollisionResolutionV9automaticACvgZ' \
        '_$s6Charts33AxisValueLabelCollisionResolutionVMa' \
        '_$s6Charts5ChartV7contentACyxGxyXE_tcfC' \
        '_$s6Charts5ChartVMn' \
        '_$s6Charts5ChartVyxG7SwiftUI4ViewAAMc' \
        '_$s6Charts8AxisMarkPAAE013conformanceTobC0SVvgZ' \
        '_$s6Charts8AxisTickV6LengthV9automaticAEvgZ' \
        '_$s6Charts8AxisTickV6LengthVMa' \
        '_$s6Charts8AxisTickV8centered6length6strokeACSbSg_AC6LengthV7SwiftUI11StrokeStyleVSgtcfC' \
        '_$s6Charts8AxisTickVAA0B4MarkAAWP' \
        '_$s6Charts8AxisTickVMa' \
        '_$s6Charts8AxisTickVMn' \
        '_$s6Charts8RuleMarkV1x6yStart4yEndAcA14PlottableValueVyxG_12CoreGraphics7CGFloatVSgAMtcAA0F0RzlufC' \
        '_$s6Charts8RuleMarkVAA12ChartContentAAWP' \
        '_$s6Charts8RuleMarkVMa' \
        '_$s6Charts8RuleMarkVMn' \
        '_$s6Charts9AxisMarksV6preset8position6values7contentACyxGAA0B10MarkPresetV_AA0bH8PositionVAA0bH6ValuesVxAA0B5ValueVctcfC' \
        '_$s6Charts9AxisMarksVMn' \
        '_$s6Charts9AxisMarksVyxGAA0B7ContentAAMc' \
        '_$s6Charts9AxisValueV2asyxSgxmAA9PlottableRzlF' \
        '_$s7SwiftUI4ViewP6ChartsE10chartXAxis7contentQrqd__yXE_tAD11AxisContentRd__lF' \
        '_$s7SwiftUI4ViewP6ChartsE10chartXAxis7contentQrqd__yXE_tAD11AxisContentRd__lFQOMQ' \
        '_$s7SwiftUI4ViewP6ChartsE12chartOverlay9alignment7contentQrAA9AlignmentV_qd__AD10ChartProxyVctAaBRd__lF' \
        '_$s7SwiftUI4ViewP6ChartsE12chartOverlay9alignment7contentQrAA9AlignmentV_qd__AD10ChartProxyVctAaBRd__lFQOMQ' \
        '_$s7SwiftUI7ForEachVyxq_q0_G6Charts12ChartContentA2eFR0_rlMc' \
        '_$sSd6Charts9PlottableAAWP' \
        '_$sSi6Charts9PlottableAAWP'
    do
        if nm -gU "$_fw_dir/Versions/A/Charts" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "FAIL: [$_arch] Charts.framework missing $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || exit 1
    echo "BUILD-CHARTS-PASS [$_arch] symbols=${_found}/59"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-CHARTS-ALL-PASS arches=arm64,amd64"
        ;;
esac
