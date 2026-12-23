#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-attributegraph.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS P8-SUI-2:
#   - /System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph
#     (vendored upstream MIT OpenSwiftUIProject/OpenAttributeGraph C++20 + Swift engine)
#
# Usage:
#   tools/build-attributegraph.sh [--arch arm64|amd64|both]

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
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK="${SDK:-$(eden_find_sdk)}"
SWIFT_SRC="$BUILD/swift-src"
AG_ROOT="$ROOT/Frameworks/AttributeGraph"
OAG_SRC="$AG_ROOT/OpenAttributeGraph/Sources"

[ -d "$SWIFT_SRC/swift/include" ] || { echo "FAIL: missing Swift headers at $SWIFT_SRC/swift/include" >&2; exit 1; }
[ -d "$OAG_SRC/OpenAttributeGraphCxx" ] || { echo "FAIL: missing OpenAttributeGraphCxx at $OAG_SRC/OpenAttributeGraphCxx" >&2; exit 1; }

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
}

build_arch() {
    local arch="$1"
    local slice_arch target sysroot objdir sdk_stage core_build cc_extra swift_extra

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos14.0"
        sysroot="$BUILD/sysroot-arm64"
        objdir="$BUILD/obj-attributegraph-arm64"
        sdk_stage="$BUILD/sdk-edenos-arm64"
        core_build="$SWIFT_SRC/build-core-arm64"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos14.0"
        sysroot="$BUILD/sysroot-amd64"
        objdir="$BUILD/obj-attributegraph-amd64"
        sdk_stage="$BUILD/sdk-edenos-amd64"
        core_build="$SWIFT_SRC/build-core-amd64"
        cc_extra="-mno-avx -mno-avx2"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi

    local swift_sys="$sysroot/usr/lib/swift"
    local eden_cf_fw="$sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    local eden_fdn_fw="$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -d "$swift_sys" ] || { echo "FAIL: missing $swift_sys" >&2; exit 1; }
    [ -f "$swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$eden_cf_fw" ] || { echo "FAIL: missing $eden_cf_fw" >&2; exit 1; }
    [ -f "$eden_fdn_fw" ] || { echo "FAIL: missing $eden_fdn_fw" >&2; exit 1; }

    rm -rf "$objdir"
    mkdir -p "$objdir/cxx" "$objdir/swift"
    echo "==> [build-attributegraph][$arch] Building OpenAttributeGraphCxx + AttributeGraph ($target)"

    local inc_flags
    inc_flags="\
        -I$OAG_SRC/Platform/include \
        -I$OAG_SRC/Utilities/include \
        -I$OAG_SRC/OpenAttributeGraphCxx/include \
        -I$OAG_SRC/OpenAttributeGraphCxx \
        -isystem $core_build/include \
        -isystem $SWIFT_SRC/swift/include \
        -isystem $SWIFT_SRC/swift/stdlib/include \
        -isystem $SWIFT_SRC/swift/stdlib/public/SwiftShims"

    local common_defs="-DOPENATTRIBUTEGRAPH=1 -DNDEBUG=1 -DOPENATTRIBUTEGRAPH_RELEASE=2024"

    # ------------------------------------------------------------------
    # 1. Compile Platform + Utilities + OpenAttributeGraphCxx + AGSymbolAliases -> libOpenAttributeGraphCxx.a
    # ------------------------------------------------------------------
    local obj_list=""
    local idx=0

    # C files
    for src in \
        "$OAG_SRC/Platform/log.c" \
        "$OAG_SRC/OpenAttributeGraphCxx/Data/OAGUniqueID.c" \
        "$OAG_SRC/OpenAttributeGraphCxx/Version/OAGVersion.c" \
        "$AG_ROOT/AGSymbolAliases.c"
    do
        idx=$((idx + 1))
        local base
        base=$(basename "$src" .c)
        local out="$objdir/cxx/${idx}_${base}.o"
        clang -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 -fPIC $cc_extra \
            $common_defs $inc_flags \
            -c "$src" -o "$out"
        obj_list="$obj_list $out"
    done

    # C++20 files
    for src in \
        "$OAG_SRC/Utilities/HashTable.cpp" \
        "$OAG_SRC/Utilities/Heap.cpp" \
        $(find "$OAG_SRC/OpenAttributeGraphCxx" -name '*.cpp' | sort)
    do
        idx=$((idx + 1))
        local base
        base=$(basename "$src" .cpp)
        local out="$objdir/cxx/${idx}_${base}.o"
        clang++ -std=c++20 -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 -fPIC $cc_extra \
            $common_defs $inc_flags \
            -Wno-nullability-completeness \
            -c "$src" -o "$out"
        obj_list="$obj_list $out"
    done

    # Objective-C++20 files
    for src in $(find "$OAG_SRC/OpenAttributeGraphCxx" -name '*.mm' | sort); do
        idx=$((idx + 1))
        local base
        base=$(basename "$src" .mm)
        local out="$objdir/cxx/${idx}_${base}.o"
        clang++ -std=c++20 -x objective-c++ -fobjc-arc -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -O2 -fPIC $cc_extra \
            $common_defs $inc_flags \
            -Wno-nullability-completeness \
            -c "$src" -o "$out"
        obj_list="$obj_list $out"
    done

    ar rcs "$objdir/libOpenAttributeGraphCxx.a" $obj_list
    echo "    Built $objdir/libOpenAttributeGraphCxx.a ($idx translation units)"

    # ------------------------------------------------------------------
    # 2. Compile Swift AttributeGraph module (aliased from OpenAttributeGraph)
    # ------------------------------------------------------------------
    local oag_swift_files
    oag_swift_files=$(find "$OAG_SRC/OpenAttributeGraph" -name '*.swift' | sort)

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -no-verify-emitted-module-interface \
        -swift-version 5 \
        -module-name AttributeGraph \
        -module-alias OpenAttributeGraph=AttributeGraph \
        -cxx-interoperability-mode=default \
        -enable-upcoming-feature InternalImportsByDefault \
        -enable-experimental-feature Extern \
        -DOPENATTRIBUTEGRAPH \
        -DOPENATTRIBUTEGRAPH_RELEASE_2024 \
        -DOPENATTRIBUTEGRAPH_SUPPORT_2021_API \
        -DOPENATTRIBUTEGRAPH_SUPPORT_2022_API \
        -DOPENATTRIBUTEGRAPH_SUPPORT_2023_API \
        -DOPENATTRIBUTEGRAPH_SUPPORT_2024_API \
        -target "$target" -sdk "$SDK" $swift_extra \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 \
        -Xcc -DNDEBUG=1 \
        -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 \
        -Xcc -std=c++20 \
        -emit-module -emit-module-path "$objdir/swift/AttributeGraph.swiftmodule" \
        -emit-module-interface-path "$objdir/swift/AttributeGraph.swiftinterface" \
        -c $oag_swift_files \
        -o "$objdir/swift/AttributeGraph.o"

    # Compile OpenAttributeGraphShims bound exclusively to MIT OpenAttributeGraph (aliased to AttributeGraph)
    # Exclude Adapter/*, DebugClient.swift (imports Network.framework), and Debug Foundation-overlay helpers.
    local shims_swift_files
    shims_swift_files=$(find "$OAG_SRC/OpenAttributeGraphShims" -name '*.swift' ! -path '*/Adapter/*' ! -name 'DebugClient.swift' ! -name 'Graph+Debug.swift' ! -name 'Metadata+Debug.swift' | sort)

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
        -no-verify-emitted-module-interface \
        -swift-version 5 \
        -module-name OpenAttributeGraphShims \
        -module-alias OpenAttributeGraph=AttributeGraph \
        -cxx-interoperability-mode=default \
        -DOPENATTRIBUTEGRAPH \
        -DOPENATTRIBUTEGRAPH_RELEASE_2024 \
        -target "$target" -sdk "$SDK" $swift_extra \
        -I "$objdir/swift" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 \
        -Xcc -DNDEBUG=1 \
        -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 \
        -Xcc -std=c++20 \
        -emit-module -emit-module-path "$objdir/swift/OpenAttributeGraphShims.swiftmodule" \
        -emit-module-interface-path "$objdir/swift/OpenAttributeGraphShims.swiftinterface" \
        -c $shims_swift_files \
        -o "$objdir/swift/OpenAttributeGraphShims.o"

    # ------------------------------------------------------------------
    # 3. Link AttributeGraph.framework/Versions/A/AttributeGraph
    # ------------------------------------------------------------------
    clang++ -arch "$slice_arch" -mmacosx-version-min=14.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-force_load,"$objdir/libOpenAttributeGraphCxx.a" \
        "$objdir/swift/AttributeGraph.o" \
        "$objdir/swift/OpenAttributeGraphShims.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswiftDarwin.dylib" \
        "$swift_sys/libswiftDispatch.dylib" \
        "$swift_sys/libswiftObjectiveC.dylib" \
        "$swift_sys/libswiftCoreFoundation.dylib" \
        "$swift_sys/libswiftFoundation.dylib" \
        "$eden_cf_fw" \
        "$eden_fdn_fw" \
        -lz -lc++ -lobjc -lSystem \
        -o "$objdir/AttributeGraph"

    rewrite_swift_deps "$objdir/AttributeGraph"
    verify_dylib "$objdir/AttributeGraph" "$slice_arch" "/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph"

    # ------------------------------------------------------------------
    # 4. Stage into sysroot-{arm64,amd64} and sdk-edenos-{arm64,amd64}
    # ------------------------------------------------------------------
    local fw_sys="$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework"
    local fw_sdk="$sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework"

    echo "==> [build-attributegraph][$arch] Staging into $sysroot and $sdk_stage"
    if [ "$arch" = "arm64" ]; then
        acquire_lock
        trap release_lock EXIT
    fi

    for fw in "$fw_sys" "$fw_sdk"; do
        mkdir -p "$fw/Versions/A/Resources" \
                 "$fw/Versions/A/Headers/OpenAttributeGraph" \
                 "$fw/Versions/A/Headers/OpenAttributeGraph/Private" \
                 "$fw/Versions/A/Modules/AttributeGraph.swiftmodule" \
                 "$fw/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule"

        cp -f "$objdir/AttributeGraph" "$fw/Versions/A/AttributeGraph"
        cp -f "$AG_ROOT/Info.plist" "$fw/Versions/A/Resources/Info.plist"
        cp -f "$OAG_SRC/OpenAttributeGraphCxx/include/OpenAttributeGraph/"*.h "$fw/Versions/A/Headers/OpenAttributeGraph/"
        cp -f "$OAG_SRC/OpenAttributeGraphCxx/include/OpenAttributeGraph/Private/"*.h "$fw/Versions/A/Headers/OpenAttributeGraph/Private/"
        cp -f "$OAG_SRC/OpenAttributeGraphCxx/include/module.modulemap" "$fw/Versions/A/Headers/module.modulemap"

        cp -f "$objdir/swift/AttributeGraph.swiftmodule" \
              "$fw/Versions/A/Modules/AttributeGraph.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
        cp -f "$objdir/swift/AttributeGraph.swiftinterface" \
              "$fw/Versions/A/Modules/AttributeGraph.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
        cp -f "$objdir/swift/OpenAttributeGraphShims.swiftmodule" \
              "$fw/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
        cp -f "$objdir/swift/OpenAttributeGraphShims.swiftinterface" \
              "$fw/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule/${slice_arch}-apple-macos.swiftinterface"

        ln -sfn A "$fw/Versions/Current"
        ln -sfn Versions/Current/AttributeGraph "$fw/AttributeGraph"
        ln -sfn Versions/Current/Resources "$fw/Resources"
        ln -sfn Versions/Current/Headers "$fw/Headers"
        ln -sfn Versions/Current/Modules "$fw/Modules"
    done

    if [ "$arch" = "arm64" ]; then
        release_lock
        trap - EXIT
    fi

    # ------------------------------------------------------------------
    # 5. Exported Symbol Audit
    # ------------------------------------------------------------------
    local missing=0
    for sym in \
        _OAGGraphCreate _OAGGraphInvalidate _OAGGraphGetCounter \
        _OAGSubgraphCreate _OAGSubgraphInvalidate _OAGSubgraphUpdate _OAGSubgraphIsValid \
        _AGGraphCreate _AGGraphInvalidate _AGGraphGetCounter \
        _AGSubgraphCreate _AGSubgraphInvalidate _AGSubgraphUpdate _AGSubgraphIsValid
    do
        if ! nm -gU "$fw_sys/Versions/A/AttributeGraph" | grep -qF " $sym"; then
            echo "FAIL: [$arch] AttributeGraph missing exported symbol $sym" >&2
            missing=1
        fi
    done
    [ "$missing" -eq 0 ] || exit 1
    echo "BUILD-ATTRIBUTEGRAPH-PASS [$arch] id=/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph"
}

case "$ARCH_MODE" in
    arm64) build_arch arm64 ;;
    amd64) build_arch amd64 ;;
    both)
        build_arch arm64
        build_arch amd64
        echo "BUILD-ATTRIBUTEGRAPH-ALL-PASS arches=arm64,amd64"
        ;;
esac
