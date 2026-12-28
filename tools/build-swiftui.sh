#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-swiftui.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS P8-SUI-3:
#   - /System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore
#     (vendored upstream MIT OpenSwiftUIProject/OpenSwiftUI SPI + EdenOS AttributeGraph/DisplayList engine)
#   - /System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI
#     (re-exports SwiftUICore + EdenOS AppKit/Harmony/QuartzCore/CoreUI/Onyx2D/CoreText bridge)
#
# Usage:
#   tools/build-swiftui.sh [--arch arm64|amd64|both]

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
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${BUILD_ROOT:-${EDEN_BUILD_DIR:-$PARENT/build}}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK="${SDK:-$(eden_find_sdk)}"

SUICORE_ROOT="$ROOT/Frameworks/SwiftUICore"
SUI_ROOT="$ROOT/Frameworks/SwiftUI"
UPSTREAM_SPI="$SUICORE_ROOT/OpenSwiftUI/Sources/OpenSwiftUI_SPI"
EDEN_CORE_SRC="$SUICORE_ROOT/EdenSwiftUICore"
EDEN_UI_SRC="$SUI_ROOT/EdenSwiftUI"
OAG_SRC="$ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"

[ -d "$UPSTREAM_SPI" ] || { echo "FAIL: missing vendored OpenSwiftUI_SPI at $UPSTREAM_SPI" >&2; exit 1; }
[ -d "$EDEN_CORE_SRC" ] || { echo "FAIL: missing EdenSwiftUICore at $EDEN_CORE_SRC" >&2; exit 1; }
[ -d "$EDEN_UI_SRC" ] || { echo "FAIL: missing EdenSwiftUI at $EDEN_UI_SRC" >&2; exit 1; }

acquire_lock() {
    local i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -gt 300 ]; then
            echo "FAIL: timeout waiting for buildlock $LOCK" >&2
            exit 1
        fi
        sleep 1
    done
}

release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
}

rewrite_swift_deps() {
    local dylib="$1"
    for dep in \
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
        libswiftMetal.dylib \
        libswiftUniformTypeIdentifiers.dylib \
        libswift_Concurrency.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftos.dylib \
        libswiftCxx.dylib \
        libswiftCxxStdlib.dylib
    do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$dylib" 2>/dev/null || true
    done
    codesign -f -s - "$dylib" 2>/dev/null || true
}

verify_dylib() {
    local dylib="$1"
    local expected_arch="$2"
    local expected_id="$3"
    local verify_arch="$expected_arch"
    [ "$verify_arch" = "x86_64" ] && verify_arch="amd64"

    local got_arch got_id
    got_arch=$(lipo -archs "$dylib")
    [ "$got_arch" = "$expected_arch" ] || { echo "FAIL: $dylib arch=$got_arch != $expected_arch" >&2; exit 1; }
    got_id=$(otool -D "$dylib" | tail -n +2 | head -n 1)
    [ "$got_id" = "$expected_id" ] || { echo "FAIL: $dylib id=$got_id != $expected_id" >&2; exit 1; }
    if otool -L "$dylib" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|@rpath|/Users/|/Library/Developer|/Applications/Xcode"; then
        echo "FAIL: $dylib has forbidden linkage:" >&2
        otool -L "$dylib" >&2
        exit 1
    fi
    sh "$ROOT/tools/fleet/verify-bin.sh" "$verify_arch" "$dylib"
}

build_arch() {
    local arch="$1"
    local slice_arch target sysroot objdir sdk_stage cc_extra swift_extra

    sysroot="$BUILD/sysroot-$arch"
    objdir="$BUILD/obj-swiftui-$arch"
    sdk_stage="$BUILD/sdk-edenos-$arch"

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos14.0"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos14.0"
        cc_extra="-mno-avx -mno-avx2 -mno-fma"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
    fi

    local swift_sys="$sysroot/usr/lib/swift"
    local ag_fw="$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph"
    local combine_fw="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
    local cf_fw="$sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    local fdn_fw="$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    local cg_fw="$sysroot/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    local ct_fw="$sysroot/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText"
    local qc_fw="$sysroot/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"
    local ak_fw="$sysroot/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    local uti_fw="$sysroot/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers"
    local ctf_fw="$sysroot/System/Library/Frameworks/CoreTransferable.framework/Versions/A/CoreTransferable"
    local dts_fw="$sysroot/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/DeveloperToolsSupport"

    for req in "$swift_sys/libswiftCore.dylib" "$swift_sys/libswiftObservation.dylib" \
               "$swift_sys/libswiftUniformTypeIdentifiers.dylib" \
               "$ag_fw" "$combine_fw" "$cf_fw" "$fdn_fw" "$cg_fw" "$ct_fw" "$qc_fw" "$ak_fw" "$uti_fw" "$ctf_fw" "$dts_fw"; do
        [ -f "$req" ] || { echo "FAIL: [$arch] missing required staged dependency $req" >&2; exit 1; }
    done

    rm -rf "$objdir"
    mkdir -p "$objdir/spi" "$objdir/core" "$objdir/ui"
    echo "==> [build-swiftui][$arch] Building OpenSwiftUI_SPI + SwiftUICore + SwiftUI ($target)"

    # ------------------------------------------------------------------
    # 1. Compile vendored upstream MIT OpenSwiftUI_SPI C primitives -> libOpenSwiftUISPI.a
    # ------------------------------------------------------------------
    mkdir -p "$objdir/spi_inc/Util"
    cp -f "$UPSTREAM_SPI/OpenSwiftUIBase.h" "$UPSTREAM_SPI/OpenSwiftUITargetConditionals.h" "$objdir/spi_inc/"
    cp -f "$UPSTREAM_SPI/Util/MovableLock.h" "$UPSTREAM_SPI/Util/TLS.h" "$UPSTREAM_SPI/Util/RenderUtil.h" "$objdir/spi_inc/Util/"

    local spi_objs=""
    for src in \
        "$UPSTREAM_SPI/Util/MovableLock.c" \
        "$UPSTREAM_SPI/Util/TLS.c" \
        "$UPSTREAM_SPI/Util/RenderUtil.c"
    do
        local base
        base=$(basename "$src" .c)
        local out="$objdir/spi/${base}.o"
        clang -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 -fPIC $cc_extra \
            -DOPENSWIFTUI=1 -DNDEBUG=1 \
            -I"$objdir/spi_inc" \
            -I"$objdir/spi_inc/Util" \
            -c "$src" -o "$out"
        spi_objs="$spi_objs $out"
    done
    ar rcs "$objdir/libOpenSwiftUISPI.a" $spi_objs

    # ------------------------------------------------------------------
    # 2. Compile SwiftUICore.framework (canonical module SwiftUICore)
    # ------------------------------------------------------------------
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -no-verify-emitted-module-interface \
        -swift-version 5 \
        -module-name SwiftUICore \
        -module-alias OpenSwiftUICore=SwiftUICore \
        -cxx-interoperability-mode=default \
        -target "$target" -sdk "$SDK" $swift_extra \
        -F "$sdk_stage/System/Library/PrivateFrameworks" \
        -I "$sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -I "$sdk_stage/usr/lib/swift" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -I "$EDEN_CORE_SRC/include" \
        -I "$objdir/spi_inc" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        -emit-module -emit-module-path "$objdir/core/SwiftUICore.swiftmodule" \
        -emit-module-interface-path "$objdir/core/SwiftUICore.swiftinterface" \
        -c "$EDEN_CORE_SRC/CoreTypes.swift" \
           "$EDEN_CORE_SRC/Environment.swift" \
           "$EDEN_CORE_SRC/StateAndGraph.swift" \
           "$EDEN_CORE_SRC/ViewProtocol.swift" \
           "$EDEN_CORE_SRC/DisplayList.swift" \
        -o "$objdir/core/SwiftUICore.o"

    clang++ -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-force_load,"$objdir/libOpenSwiftUISPI.a" \
        "$objdir/core/SwiftUICore.o" \
        "$ag_fw" \
        "$combine_fw" \
        "$swift_sys/libswiftObservation.dylib" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$swift_sys/libswiftDispatch.dylib" \
        "$swift_sys/libswiftObjectiveC.dylib" \
        "$swift_sys/libswiftCoreFoundation.dylib" \
        "$swift_sys/libswiftCoreGraphics.dylib" \
        "$swift_sys/libswiftFoundation.dylib" \
        "$cf_fw" \
        "$cg_fw" \
        "$fdn_fw" \
        -lc++ -lobjc -lSystem \
        -o "$objdir/SwiftUICore"

    rewrite_swift_deps "$objdir/SwiftUICore"
    verify_dylib "$objdir/SwiftUICore" "$slice_arch" "/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"

    # Stage temporary SwiftUICore.framework inside objdir for -reexport_framework during SwiftUI link
    local tmp_fw="$objdir/fw"
    mkdir -p "$tmp_fw/SwiftUICore.framework/Versions/A/Modules/SwiftUICore.swiftmodule"
    cp -f "$objdir/SwiftUICore" "$tmp_fw/SwiftUICore.framework/Versions/A/SwiftUICore"
    cp -f "$objdir/core/SwiftUICore.swiftmodule" "$tmp_fw/SwiftUICore.framework/Versions/A/Modules/SwiftUICore.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/core/SwiftUICore.swiftinterface" "$tmp_fw/SwiftUICore.framework/Versions/A/Modules/SwiftUICore.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    ln -sfn A "$tmp_fw/SwiftUICore.framework/Versions/Current"
    ln -sfn Versions/Current/SwiftUICore "$tmp_fw/SwiftUICore.framework/SwiftUICore"
    ln -sfn Versions/Current/Modules "$tmp_fw/SwiftUICore.framework/Modules"

    # ------------------------------------------------------------------
    # 3. Compile SwiftUI.framework (canonical module SwiftUI, re-exports SwiftUICore)
    # ------------------------------------------------------------------
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -no-verify-emitted-module-interface \
        -swift-version 5 \
        -module-name SwiftUI \
        -module-alias OpenSwiftUI=SwiftUI \
        -cxx-interoperability-mode=default \
        -target "$target" -sdk "$SDK" $swift_extra \
        -F "$tmp_fw" \
        -F "$sdk_stage/System/Library/PrivateFrameworks" \
        -I "$objdir/core" \
        -I "$sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules" \
        -I "$sdk_stage/System/Library/Frameworks/CoreTransferable.framework/Versions/A/Modules" \
        -I "$sdk_stage/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/Modules" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -I "$sdk_stage/usr/lib/swift" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -I "$EDEN_CORE_SRC/include" \
        -I "$objdir/spi_inc" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        -emit-module -emit-module-path "$objdir/ui/SwiftUI.swiftmodule" \
        -emit-module-interface-path "$objdir/ui/SwiftUI.swiftinterface" \
        -c "$EDEN_UI_SRC/Export.swift" \
           "$EDEN_UI_SRC/AppABICluster14.swift" \
           "$EDEN_UI_SRC/AppABICluster15.swift" \
           "$EDEN_UI_SRC/AppABICluster16.swift" \
           "$EDEN_UI_SRC/AppABICluster17.swift" \
           "$EDEN_UI_SRC/AppABICluster18.swift" \
           "$EDEN_UI_SRC/HarmonyBridge.swift" \
           "$EDEN_UI_SRC/TextLineBreaker.swift" \
           "$EDEN_UI_SRC/DisplayListRenderer.swift" \
           "$EDEN_UI_SRC/NSHostingView.swift" \
           "$EDEN_UI_SRC/AppAndScene.swift" \
        -o "$objdir/ui/SwiftUI.o"

    clang++ -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -F"$tmp_fw" \
        -Wl,-reexport_framework,SwiftUICore \
        "$objdir/ui/SwiftUI.o" \
        "$ag_fw" \
        "$combine_fw" \
        "$swift_sys/libswiftObservation.dylib" \
        "$swift_sys/libswiftUniformTypeIdentifiers.dylib" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$swift_sys/libswiftDispatch.dylib" \
        "$swift_sys/libswiftObjectiveC.dylib" \
        "$swift_sys/libswiftCoreFoundation.dylib" \
        "$swift_sys/libswiftCoreGraphics.dylib" \
        "$swift_sys/libswiftFoundation.dylib" \
        "$swift_sys/libswiftQuartzCore.dylib" \
        "$swift_sys/libswiftAppKit.dylib" \
        "$cf_fw" \
        "$cg_fw" \
        "$ct_fw" \
        "$qc_fw" \
        "$fdn_fw" \
        "$ak_fw" \
        "$uti_fw" \
        "$ctf_fw" \
        "$dts_fw" \
        -lc++ -lobjc -lSystem \
        -o "$objdir/SwiftUI"

    rewrite_swift_deps "$objdir/SwiftUI"
    verify_dylib "$objdir/SwiftUI" "$slice_arch" "/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"

    # ------------------------------------------------------------------
    # 4. Stage into sysroot-{arm64,amd64} and sdk-edenos-{arm64,amd64}
    # ------------------------------------------------------------------
    local core_sys="$sysroot/System/Library/Frameworks/SwiftUICore.framework"
    local core_sdk="$sdk_stage/System/Library/Frameworks/SwiftUICore.framework"
    local ui_sys="$sysroot/System/Library/Frameworks/SwiftUI.framework"
    local ui_sdk="$sdk_stage/System/Library/Frameworks/SwiftUI.framework"

    echo "==> [build-swiftui][$arch] Staging into $sysroot and $sdk_stage"
    acquire_lock
    trap release_lock EXIT

    for fw in "$core_sys" "$core_sdk"; do
        mkdir -p "$fw/Versions/A/Resources" \
                 "$fw/Versions/A/Modules/SwiftUICore.swiftmodule"
        cp -f "$objdir/SwiftUICore" "$fw/Versions/A/SwiftUICore"
        cp -f "$SUICORE_ROOT/Info.plist" "$fw/Versions/A/Resources/Info.plist"
        cp -f "$objdir/core/SwiftUICore.swiftmodule" \
              "$fw/Versions/A/Modules/SwiftUICore.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
        cp -f "$objdir/core/SwiftUICore.swiftinterface" \
              "$fw/Versions/A/Modules/SwiftUICore.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
        ln -sfn A "$fw/Versions/Current"
        ln -sfn Versions/Current/SwiftUICore "$fw/SwiftUICore"
        ln -sfn Versions/Current/Resources "$fw/Resources"
        ln -sfn Versions/Current/Modules "$fw/Modules"
    done

    for fw in "$ui_sys" "$ui_sdk"; do
        mkdir -p "$fw/Versions/A/Resources" \
                 "$fw/Versions/A/Modules/SwiftUI.swiftmodule"
        cp -f "$objdir/SwiftUI" "$fw/Versions/A/SwiftUI"
        cp -f "$SUI_ROOT/Info.plist" "$fw/Versions/A/Resources/Info.plist"
        cp -f "$objdir/ui/SwiftUI.swiftmodule" \
              "$fw/Versions/A/Modules/SwiftUI.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
        cp -f "$objdir/ui/SwiftUI.swiftinterface" \
              "$fw/Versions/A/Modules/SwiftUI.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
        ln -sfn A "$fw/Versions/Current"
        ln -sfn Versions/Current/SwiftUI "$fw/SwiftUI"
        ln -sfn Versions/Current/Resources "$fw/Resources"
        ln -sfn Versions/Current/Modules "$fw/Modules"
    done

    release_lock
    trap - EXIT

    # ------------------------------------------------------------------
    # 5. Exported Symbol Audit
    # ------------------------------------------------------------------
    local missing=0
    for sym in \
        '__MovableLockCreate' \
        '__threadTransactionID' \
        '_$s7SwiftUI4ViewMp' \
        '_$s4Body7SwiftUI4ViewPTl' \
        '_$s7SwiftUI4TextVMn' \
        '_$s7SwiftUI5ColorVMn' \
        '_$s7SwiftUI6VStackVMn' \
        '_$s7SwiftUI6HStackVMn' \
        '_$s7SwiftUI5StateVMn' \
        '_$s7SwiftUI10EdgeInsetsVMn' \
        '_$s7SwiftUI17EnvironmentValuesVMn' \
        '_$s7SwiftUI16RoundedRectangleVMn' \
        '_$s7SwiftUI17VerticalAlignmentV6centerACvgZ' \
        '_$s7SwiftUI18RoundedCornerStyleO10continuousyA2CmFWC' \
        '_$s11SwiftUICore13ViewGraphHostCMn'
    do
        if ! nm -gU "$core_sys/Versions/A/SwiftUICore" | grep -qF " $sym"; then
            echo "FAIL: [$arch] SwiftUICore missing exported symbol $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s7SwiftUI13NSHostingViewCMn' \
        '_$s7SwiftUI19NSHostingControllerCMn' \
        '_$s7SwiftUI11WindowGroupVMn' \
        '_$s7SwiftUI3AppMp' \
        '_$s7SwiftUI13HarmonyBridgeCMn'
    do
        if ! nm -gU "$ui_sys/Versions/A/SwiftUI" | grep -qF " $sym"; then
            echo "FAIL: [$arch] SwiftUI missing exported symbol $sym" >&2
            missing=1
        fi
    done

    [ "$missing" -eq 0 ] || exit 1
    echo "BUILD-SWIFTUI-PASS [$arch] SwiftUICore + SwiftUI staged cleanly (0 host leaks)"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-SWIFTUI-ALL-PASS arches=arm64,amd64"
        ;;
esac
