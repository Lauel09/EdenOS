#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-swift-overlays.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS Swift Darwin overlays:
#   - /usr/lib/swift/libswiftObjectiveC.dylib
#   - /usr/lib/swift/libswiftCoreGraphics.dylib
#   - /usr/lib/swift/libswiftDispatch.dylib
#   - /usr/lib/swift/libswiftFoundation.dylib (relinked with P7 ObjC bridging overlay)
#
# Usage:
#   tools/build-swift-overlays.sh [--arch arm64|amd64|both]

set -eu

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
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK=$(xcrun --show-sdk-path)
SRC_DIR="$ROOT/Libraries/SwiftOverlays"
SWIFT_SRC="$BUILD/swift-src"

acquire_lock() {
    local i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -gt 120 ]; then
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
        libswiftFoundation.dylib \
        libswift_Concurrency.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftos.dylib
    do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$dylib" 2>/dev/null || true
    done
    codesign -f -s - "$dylib" 2>/dev/null || true
}

verify_dylib() {
    local dylib="$1"
    local expected_arch="$2"
    local expected_id="$3"

    local got_arch got_id
    got_arch=$(lipo -archs "$dylib")
    [ "$got_arch" = "$expected_arch" ] || { echo "FAIL: $dylib arch=$got_arch != $expected_arch" >&2; exit 1; }
    got_id=$(otool -D "$dylib" | tail -n +2 | head -n 1)
    [ "$got_id" = "$expected_id" ] || { echo "FAIL: $dylib id=$got_id != $expected_id" >&2; exit 1; }
    if otool -L "$dylib" | grep -qE "/opt/homebrew|/usr/local|@rpath"; then
        echo "FAIL: $dylib has forbidden linkage:" >&2
        otool -L "$dylib" >&2
        exit 1
    fi
}

build_arch() {
    local arch="$1"
    local slice_arch target sysroot objdir core_dir fdn_dir cc_extra swift_extra

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos15.0"
        sysroot="$BUILD/sysroot-arm64"
        objdir="$BUILD/obj-swift-overlays-arm64"
        core_dir="$SWIFT_SRC/build-core-arm64"
        fdn_dir="$SWIFT_SRC/build-foundation-arm64"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos15.0"
        sysroot="$BUILD/sysroot-amd64"
        objdir="$BUILD/obj-swift-overlays-amd64"
        core_dir="$SWIFT_SRC/build-core-amd64"
        fdn_dir="$SWIFT_SRC/build-overlays-x86_64"
        cc_extra="-mno-avx -mno-avx2"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi

    local swift_sys="$sysroot/usr/lib/swift"
    [ -d "$swift_sys" ] || { echo "FAIL: missing $swift_sys" >&2; exit 1; }
    [ -f "$swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$fdn_dir/FoundationEssentials.o" ] || { echo "FAIL: missing $fdn_dir/FoundationEssentials.o" >&2; exit 1; }

    mkdir -p "$objdir"
    echo "==> [build-swift-overlays][$arch] Building Swift Darwin overlays ($target)"

    # ------------------------------------------------------------------
    # 1. libswiftObjectiveC.dylib
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/ObjectiveC/objc_force_load.c" -o "$objdir/objc_force_load.o"

    xcrun swiftc -O -parse-as-library -enable-library-evolution \
        -module-name ObjectiveC -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/ObjectiveC/ObjectiveC.swift" -o "$objdir/ObjectiveC.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftObjectiveC.dylib \
        -current_version 10.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/ObjectiveC.o" "$objdir/objc_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        -lobjc -lSystem \
        -o "$objdir/libswiftObjectiveC.dylib"
    rewrite_swift_deps "$objdir/libswiftObjectiveC.dylib"
    verify_dylib "$objdir/libswiftObjectiveC.dylib" "$slice_arch" "/usr/lib/swift/libswiftObjectiveC.dylib"

    # ------------------------------------------------------------------
    # 2. libswiftCoreGraphics.dylib (re-exports EdenOS CoreGraphics.framework)
    # ------------------------------------------------------------------
    local cg_fw="$sysroot/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    [ -f "$cg_fw" ] || { echo "FAIL: missing $cg_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/CoreGraphics/cg_force_load.c" -o "$objdir/cg_force_load.o"

    xcrun swiftc -O -parse-as-library -enable-library-evolution \
        -module-name CoreGraphics -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/CoreGraphics/CoreGraphics.swift" -o "$objdir/CoreGraphics.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftCoreGraphics.dylib \
        -current_version 120.100.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$cg_fw" \
        "$objdir/CoreGraphics.o" "$objdir/cg_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        -framework CoreFoundation -lobjc -lSystem \
        -o "$objdir/libswiftCoreGraphics.dylib"
    rewrite_swift_deps "$objdir/libswiftCoreGraphics.dylib"
    verify_dylib "$objdir/libswiftCoreGraphics.dylib" "$slice_arch" "/usr/lib/swift/libswiftCoreGraphics.dylib"

    # ------------------------------------------------------------------
    # 3. libswiftDispatch.dylib
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/Dispatch/dispatch_shims.c" -o "$objdir/dispatch_shims.o"

    xcrun swiftc -O -parse-as-library -enable-library-evolution \
        -module-name Dispatch -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Dispatch/Dispatch.swift" -o "$objdir/Dispatch.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftDispatch.dylib \
        -current_version 56.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/Dispatch.o" "$objdir/dispatch_shims.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        -lobjc -lSystem \
        -o "$objdir/libswiftDispatch.dylib"
    rewrite_swift_deps "$objdir/libswiftDispatch.dylib"
    verify_dylib "$objdir/libswiftDispatch.dylib" "$slice_arch" "/usr/lib/swift/libswiftDispatch.dylib"

    # ------------------------------------------------------------------
    # 4. libswiftFoundation.dylib (preserve ALL existing Phase 5 symbols + add P7 ObjC bridge)
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -fno-objc-arc -c "$SRC_DIR/Foundation/EdenFoundationBridgeP7ObjC.m" -o "$objdir/EdenFoundationBridgeP7ObjC.o"

    xcrun swiftc -Onone -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" -o "$objdir/EdenFoundationOverlayP7.o"

    xcrun swiftc -O -parse-as-library -enable-library-evolution \
        -module-name _EdenFoundationURLDataBridgeP7 \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Foundation/EdenFoundationURLDataBridgeP7.swift" -o "$objdir/EdenFoundationURLDataBridgeP7.o"

    local fdn_extra_objs=""
    if [ -f "$fdn_dir/EdenFoundationBridgeExtra.o" ]; then
        fdn_extra_objs="$fdn_dir/EdenFoundationBridgeExtra.o"
    fi

    local eden_fdn_fw="$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -f "$eden_fdn_fw" ] || { echo "FAIL: missing $eden_fdn_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftFoundation.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$fdn_dir/FoundationEssentials.o" \
        $fdn_extra_objs \
        "$fdn_dir/FoundationBridgeObjC.o" \
        "$fdn_dir/shim_platform_shims.o" \
        "$fdn_dir/shim_string_shims.o" \
        "$fdn_dir/shim_uuid.o" \
        "$fdn_dir/overlay_markers.o" \
        "$objdir/EdenFoundationBridgeP7ObjC.o" \
        "$objdir/EdenFoundationOverlayP7.o" \
        "$objdir/EdenFoundationURLDataBridgeP7.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$swift_sys/libswift_errno.dylib" \
        "$swift_sys/libswiftos.dylib" \
        "$swift_sys/libswift_StringProcessing.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        "$objdir/libswiftDispatch.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/libswiftFoundation.dylib"
    rewrite_swift_deps "$objdir/libswiftFoundation.dylib"
    verify_dylib "$objdir/libswiftFoundation.dylib" "$slice_arch" "/usr/lib/swift/libswiftFoundation.dylib"

    # Stage into target sysroot (arm64 under buildlock)
    echo "==> [build-swift-overlays][$arch] Staging 4 overlay dylibs into $swift_sys"
    if [ "$arch" = "arm64" ]; then
        acquire_lock
        trap release_lock EXIT
    fi
    cp -f "$objdir/libswiftObjectiveC.dylib" "$swift_sys/libswiftObjectiveC.dylib"
    cp -f "$objdir/libswiftCoreGraphics.dylib" "$swift_sys/libswiftCoreGraphics.dylib"
    cp -f "$objdir/libswiftDispatch.dylib" "$swift_sys/libswiftDispatch.dylib"
    cp -f "$objdir/libswiftFoundation.dylib" "$swift_sys/libswiftFoundation.dylib"
    if [ "$arch" = "arm64" ]; then
        release_lock
        trap - EXIT
    fi

    # Verify required symbols are exported
    echo "==> [build-swift-overlays][$arch] Verifying exported symbols"
    local missing=0
    for sym in \
        '_$s10ObjectiveC8ObjCBoolVMn' \
        '_$sSo8NSObjectC10ObjectiveCE2eeoiySbAB_ABtFZ'
    do
        if ! nm -gU "$swift_sys/libswiftObjectiveC.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftObjectiveC.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s8Dispatch0A13WorkItemFlagsVMa' \
        '_$s8Dispatch0A13WorkItemFlagsVMn' \
        '_$s8Dispatch0A13WorkItemFlagsVs10SetAlgebraAAMc' \
        '_$s8Dispatch0A3QoSV11unspecifiedACvgZ' \
        '_$s8Dispatch0A3QoSVMa' \
        '_$sSo17OS_dispatch_queueC8DispatchE4mainABvgZ' \
        '_$sSo17OS_dispatch_queueC8DispatchE5async5group3qos5flags7executeySo0a1_b1_F0CSg_AC0D3QoSVAC0D13WorkItemFlagsVyyXBtF'
    do
        if ! nm -gU "$swift_sys/libswiftDispatch.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftDispatch.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s10Foundation12NotificationV36_unconditionallyBridgeFromObjectiveCyACSo14NSNotificationCSgFZ' \
        '_$s10Foundation12NotificationVMa' \
        '_$s10Foundation3URLV36_unconditionallyBridgeFromObjectiveCyACSo5NSURLCSgFZ' \
        '_$s10Foundation4DataV19_bridgeToObjectiveCSo6NSDataCyF' \
        '_$sSD10FoundationE19_bridgeToObjectiveCSo12NSDictionaryCyF' \
        '_$sSa10FoundationE19_bridgeToObjectiveCSo7NSArrayCyF' \
        '_$sSi10FoundationE19_bridgeToObjectiveCSo8NSNumberCyF' \
        '_$sSo11NSPredicateC10FoundationE6format_ABSSh_s7CVarArg_pdtcfC' \
        '_$sSu10FoundationE19_bridgeToObjectiveCSo8NSNumberCyF' \
        '_$sSy10FoundationE32localizedCaseInsensitiveContainsySbqd__SyRd__lF'
    do
        if ! nm -gU "$swift_sys/libswiftFoundation.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftFoundation.dylib missing $sym" >&2
            missing=1
        fi
    done

    [ "$missing" -eq 0 ] || exit 1
    echo "BUILD-SWIFT-OVERLAYS-PASS [$arch]"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-SWIFT-OVERLAYS-ALL-PASS arches=arm64,amd64"
        ;;
esac
