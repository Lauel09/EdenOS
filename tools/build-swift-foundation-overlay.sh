#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# build-swift-foundation-overlay.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS libswiftFoundation.dylib + FoundationEssentials.swiftmodule/.swiftinterface
# built directly from in-tree Apache-2.0 swift-foundation + P7/P8 ObjC bridges.
#
# Usage:
#   tools/build-swift-foundation-overlay.sh [--arch arm64|amd64|both]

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
SRC_DIR="$ROOT/Libraries/SwiftOverlays/Foundation"
SWIFT_SRC="$BUILD/swift-src"
SF_SRC="$SWIFT_SRC/swift-foundation/Sources"

[ -d "$SF_SRC/FoundationEssentials" ] || { echo "FAIL: missing $SF_SRC/FoundationEssentials" >&2; exit 1; }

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
        libswiftCoreFoundation.dylib \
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
    if otool -L "$dylib" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|@rpath|/Users/|/Library/Developer|/Applications/Xcode"; then
        echo "FAIL: $dylib has forbidden linkage:" >&2
        otool -L "$dylib" >&2
        exit 1
    fi
    if [ "$expected_arch" = "x86_64" ]; then
        local avx_cnt
        avx_cnt=$(objdump -d "$dylib" 2>/dev/null | grep -cE '\t(v[a-z0-9]+|.*%ymm|.*%zmm)' || true)
        [ "$avx_cnt" -eq 0 ] || { echo "FAIL: $dylib has $avx_cnt AVX/AVX2/FMA instructions" >&2; exit 1; }
    fi
}

build_arch() {
    local arch="$1"
    local slice_arch target sysroot objdir fdn_dir cc_extra swift_extra

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos15.0"
        sysroot="$BUILD/sysroot-arm64"
        objdir="$BUILD/obj-swift-foundation-arm64"
        fdn_dir="$SWIFT_SRC/build-foundation-arm64"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos15.0"
        sysroot="$BUILD/sysroot-amd64"
        objdir="$BUILD/obj-swift-foundation-amd64"
        fdn_dir="$SWIFT_SRC/build-overlays-x86_64"
        cc_extra="-mno-avx -mno-avx2 -mno-fma"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    local swift_sys="$sysroot/usr/lib/swift"
    local eden_fdn_fw="$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -d "$swift_sys" ] || { echo "FAIL: missing $swift_sys" >&2; exit 1; }
    [ -f "$eden_fdn_fw" ] || { echo "FAIL: missing $eden_fdn_fw" >&2; exit 1; }
    [ -f "$swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $swift_sys/libswiftCore.dylib" >&2; exit 1; }

    mkdir -p "$objdir"
    echo "==> [build-swift-foundation-overlay][$arch] Building FoundationEssentials + ObjC bridges ($target)"

    # 1. Build _FoundationCShims directly from in-tree swift-foundation
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -I"$SF_SRC/_FoundationCShims/include" \
        -c "$SF_SRC/_FoundationCShims/platform_shims.c" -o "$objdir/shim_platform_shims.o"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -I"$SF_SRC/_FoundationCShims/include" \
        -c "$SF_SRC/_FoundationCShims/string_shims.c" -o "$objdir/shim_string_shims.o"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -I"$SF_SRC/_FoundationCShims/include" \
        -c "$SF_SRC/_FoundationCShims/uuid.c" -o "$objdir/shim_uuid.o"

    # 2. Compile FoundationEssentials from in-tree swift-foundation with library evolution
    local fe_rsp="$SWIFT_SRC/build-overlays-x86_64/fe_files.rsp"
    [ -f "$fe_rsp" ] || { echo "FAIL: missing $fe_rsp" >&2; exit 1; }

    # If the target sysroot's libswift_StringProcessing.dylib lacks RegexWordBoundaryKind.simple
    # (as on arm64), substitute an out-of-tree RegexPatternCache.swift that avoids calling
    # wordBoundaryKind(.simple) / ignoresCase() while leaving swift-foundation untouched.
    local use_fe_rsp="$fe_rsp"
    if ! nm -gU "$swift_sys/libswift_StringProcessing.dylib" 2>/dev/null | grep -qF '_$s17_StringProcessing21RegexWordBoundaryKindV6simpleACvgZ'; then
        cat > "$objdir/RegexPatternCache.swift" << 'REGEX_EOF'
struct RegexPatternCache: @unchecked Sendable {
    private struct Key : Sendable, Hashable {
        var pattern: String
        var caseInsensitive: Bool
    }
    private let _lock: LockedState<[Key: Regex<AnyRegexOutput>]>
    static let cache = RegexPatternCache()
    fileprivate init() {
        _lock = LockedState(initialState: .init())
    }
    func regex(for pattern: String, caseInsensitive: Bool) throws -> Regex<AnyRegexOutput>? {
        let key = Key(pattern: pattern, caseInsensitive: caseInsensitive)
        return try _lock.withLock { cache in
            if let cached = cache[key] {
                return cached
            }
            let effective = caseInsensitive ? "(?i)" + pattern : pattern
            let r = try Regex(effective)
            cache[key] = r
            return r
        }
    }
}
REGEX_EOF
        sed "s|.*/RegexPatternCache\.swift|$objdir/RegexPatternCache.swift|" "$fe_rsp" > "$objdir/fe_files.rsp"
        use_fe_rsp="$objdir/fe_files.rsp"
    fi

    xcrun swiftc -O -whole-module-optimization -parse-as-library -enable-library-evolution \
        -target "$target" -sdk "$SDK" $swift_extra \
        -module-name FoundationEssentials -module-abi-name Foundation -package-name SwiftFoundation \
        -I "$SF_SRC/_FoundationCShims/include" \
        -I "$SRC_DIR/_FoundationICU" \
        -I "$ROOT/Libraries/ICU/source/common" \
        -I "$ROOT/Libraries/ICU/source/i18n" \
        -Xcc -I"$SF_SRC/_FoundationCShims/include" \
        -Xcc -I"$ROOT/Libraries/ICU/source/common" \
        -Xcc -I"$ROOT/Libraries/ICU/source/i18n" \
        -Xfrontend -enable-experimental-feature -Xfrontend BuiltinModule \
        -Xfrontend -enable-experimental-feature -Xfrontend VariadicGenerics \
        -Xfrontend -enable-experimental-feature -Xfrontend LifetimeDependence \
        -Xfrontend -enable-experimental-feature -Xfrontend AddressableTypes \
        -Xfrontend -enable-experimental-feature -Xfrontend AccessLevelOnImport \
        -Xfrontend -enable-experimental-feature -Xfrontend StrictConcurrency \
        -Xfrontend -enable-upcoming-feature -Xfrontend InferSendableFromCaptures \
        -Xfrontend -enable-upcoming-feature -Xfrontend MemberImportVisibility \
        -Xfrontend -enable-experimental-feature -Xfrontend "AvailabilityMacro=FoundationPreview 6.0.2:macOS 15.0, iOS 18.0, tvOS 18.0, watchOS 11.0" \
        -Xfrontend -enable-experimental-feature -Xfrontend "AvailabilityMacro=FoundationPreview 6.1:macOS 15.0, iOS 18.0, tvOS 18.0, watchOS 11.0" \
        -Xfrontend -enable-experimental-feature -Xfrontend "AvailabilityMacro=FoundationPreview 6.2:macOS 15.0, iOS 18.0, tvOS 18.0, watchOS 11.0" \
        -emit-object -o "$objdir/FoundationEssentials.o" \
        -emit-module -emit-module-path "$objdir/FoundationEssentials.swiftmodule" \
        -emit-module-interface-path "$objdir/FoundationEssentials.swiftinterface" \
        -emit-private-module-interface-path "$objdir/FoundationEssentials.private.swiftinterface" \
        -emit-package-module-interface-path "$objdir/FoundationEssentials.package.swiftinterface" \
        @"$use_fe_rsp"

    # 3. Build P7/P8 ObjC + Swift Foundation bridges
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -fno-objc-arc -c "$SRC_DIR/EdenFoundationBridgeP7ObjC.m" -o "$objdir/EdenFoundationBridgeP7ObjC.o"

    xcrun swiftc -Onone -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationOverlayP7.swift" -o "$objdir/EdenFoundationOverlayP7.o"

    xcrun swiftc -O -parse-as-library -enable-library-evolution \
        -module-name _EdenFoundationURLDataBridgeP7 \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationURLDataBridgeP7.swift" -o "$objdir/EdenFoundationURLDataBridgeP7.o"

    xcrun swiftc -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationCharacterSetErrorP7.swift" -o "$objdir/EdenFoundationCharacterSetErrorP7.o"

    local fdn_extra_objs=""
    if [ -f "$SWIFT_SRC/overlay-src/EdenFoundationBridgeExtra.swift" ]; then
        xcrun swiftc -O -parse-as-library -enable-library-evolution \
            -module-name EdenFoundationBridgeExtra \
            -target "$target" -sdk "$SDK" $swift_extra \
            -c "$SWIFT_SRC/overlay-src/EdenFoundationBridgeExtra.swift" -o "$objdir/EdenFoundationBridgeExtra.o"
        fdn_extra_objs="$objdir/EdenFoundationBridgeExtra.o"
    elif [ -f "$fdn_dir/EdenFoundationBridgeExtra.o" ]; then
        fdn_extra_objs="$fdn_dir/EdenFoundationBridgeExtra.o"
    fi

    # 4. Link libswiftFoundation.dylib
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftFoundation.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/FoundationEssentials.o" \
        $fdn_extra_objs \
        "$fdn_dir/FoundationBridgeObjC.o" \
        "$objdir/shim_platform_shims.o" \
        "$objdir/shim_string_shims.o" \
        "$objdir/shim_uuid.o" \
        "$fdn_dir/overlay_markers.o" \
        "$objdir/EdenFoundationBridgeP7ObjC.o" \
        "$objdir/EdenFoundationOverlayP7.o" \
        "$objdir/EdenFoundationURLDataBridgeP7.o" \
        "$objdir/EdenFoundationCharacterSetErrorP7.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$swift_sys/libswift_errno.dylib" \
        "$swift_sys/libswiftos.dylib" \
        "$swift_sys/libswift_StringProcessing.dylib" \
        "$swift_sys/libswiftObjectiveC.dylib" \
        "$swift_sys/libswiftDispatch.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/libswiftFoundation.dylib"

    rewrite_swift_deps "$objdir/libswiftFoundation.dylib"
    verify_dylib "$objdir/libswiftFoundation.dylib" "$slice_arch" "/usr/lib/swift/libswiftFoundation.dylib"

    # 5. Stage dylib + swiftmodule/swiftinterface into target sysroot
    echo "==> [build-swift-foundation-overlay][$arch] Staging into $swift_sys"
    if [ "$arch" = "arm64" ]; then
        acquire_lock
        trap release_lock EXIT
    fi
    cp -f "$objdir/libswiftFoundation.dylib" "$swift_sys/libswiftFoundation.dylib"
    mkdir -p "$swift_sys/FoundationEssentials.swiftmodule"
    cp -f "$objdir/FoundationEssentials.swiftmodule" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/FoundationEssentials.swiftinterface" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    cp -f "$objdir/FoundationEssentials.private.swiftinterface" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.private.swiftinterface"
    if [ "$arch" = "arm64" ]; then
        release_lock
        trap - EXIT
    fi

    # 6. Verify required exported symbols
    local missing=0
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
    echo "BUILD-SWIFT-FOUNDATION-OVERLAY-PASS [$arch]"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-SWIFT-FOUNDATION-OVERLAY-ALL-PASS arches=arm64,amd64"
        ;;
esac
