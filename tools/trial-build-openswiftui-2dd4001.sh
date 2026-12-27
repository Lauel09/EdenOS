#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# trial-build-openswiftui-2dd4001.sh
#
# Reproducible arm64 EdenOS trial build for upstream OpenSwiftUI (commit 2dd4001)
# + OpenAttributeGraph (c24d9e3) + OpenCoreGraphics (74786b9) + OpenRenderBox (ee86b26)
# + OpenObservation (b030e44) with canonical module names SwiftUICore and SwiftUI.
#
# Constraints:
#   - Zero stubs
#   - Zero Apple private frameworks (DarwinPrivateFrameworks disabled)
#   - Does NOT modify sysroot-arm64 or sdk-edenos-arm64
#
# Usage:
#   WORK_DIR=/tmp/openswiftui-trial sh tools/trial-build-openswiftui-2dd4001.sh
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${BUILD_ROOT:-${EDEN_BUILD_DIR:-$PARENT/build}}"
SYSROOT="$BUILD/sysroot-arm64"
SWIFT_SRC="$BUILD/swift-src"
CORE_BUILD="$SWIFT_SRC/build-core-arm64"
SDK="${SDK:-$(xcrun --show-sdk-path)}"
SWIFTC="${SWIFTC:-$(xcrun --find swiftc)}"

WORK_DIR="${WORK_DIR:-$BUILD/trial-openswiftui-2dd4001}"
DEPS="$WORK_DIR/deps"
OSUI="$WORK_DIR/OpenSwiftUI"
OBJ="$WORK_DIR/obj-arm64"
LOGDIR="$WORK_DIR/logs"

TARGET="arm64-apple-macos15.0"
MINVER="15.0"

mkdir -p "$DEPS" "$OBJ/oag/cxx" "$OBJ/oag/swift" "$OBJ/ocg" "$OBJ/orb/cxx" "$OBJ/orb/swift" \
         "$OBJ/obs" "$OBJ/spi" "$OBJ/core" "$OBJ/cui" "$OBJ/ui" "$OBJ/modcache" "$OBJ/tmp" "$LOGDIR"

export TMPDIR="$OBJ/tmp"
export CLANG_MODULE_CACHE_PATH="$OBJ/modcache"
MODCACHE_SWIFT="-module-cache-path $OBJ/modcache"
MODCACHE_CLANG="-fmodules-cache-path=$OBJ/modcache"

clone_at() {
    local url="$1" dir="$2" rev="$3"
    if [ ! -d "$dir/.git" ]; then
        git clone --depth 1 "$url" "$dir" >/dev/null 2>&1 || return 1
        git -C "$dir" fetch --depth 1 origin "$rev" >/dev/null 2>&1 || true
        git -C "$dir" checkout --detach "$rev" >/dev/null 2>&1 || true
    fi
}

echo "=== Toolchain & Sysroot ==="
"$SWIFTC" --version
echo "SDK: $SDK"
echo "SYSROOT: $SYSROOT (exists=$( [ -d "$SYSROOT" ] && echo yes || echo no ))"
echo ""

echo "=== [0/7] Fetching upstream sources (if absent in $WORK_DIR) ==="
clone_at "https://github.com/OpenSwiftUIProject/OpenSwiftUI.git" "$OSUI" "2dd4001"
clone_at "https://github.com/OpenSwiftUIProject/OpenAttributeGraph.git" "$DEPS/OpenAttributeGraph" "c24d9e3"
clone_at "https://github.com/OpenSwiftUIProject/OpenCoreGraphics.git" "$DEPS/OpenCoreGraphics" "74786b9"
clone_at "https://github.com/OpenSwiftUIProject/OpenRenderBox.git" "$DEPS/OpenRenderBox" "ee86b26"
clone_at "https://github.com/OpenSwiftUIProject/OpenObservation.git" "$DEPS/OpenObservation" "b030e44"

# ------------------------------------------------------------------
# Stage 1: OpenAttributeGraph (c24d9e3)
# ------------------------------------------------------------------
echo "=== [1/7] OpenAttributeGraph (c24d9e3) ==="
OAG_SRC="$DEPS/OpenAttributeGraph/Sources"
AG_ROOT="$ROOT/Frameworks/AttributeGraph"
OAG_INC="-I$OAG_SRC/Platform/include -I$OAG_SRC/Utilities/include -I$OAG_SRC/OpenAttributeGraphCxx/include -I$OAG_SRC/OpenAttributeGraphCxx -isystem $CORE_BUILD/include -isystem $SWIFT_SRC/swift/include -isystem $SWIFT_SRC/swift/stdlib/include -isystem $SWIFT_SRC/swift/stdlib/public/SwiftShims"
OAG_DEFS="-DOPENATTRIBUTEGRAPH=1 -DNDEBUG=1 -DOPENATTRIBUTEGRAPH_RELEASE=2024"

if [ ! -f "$OBJ/oag/libOpenAttributeGraphCxx.a" ]; then
    OAG_OK=1
    idx=0
    obj_list=""
    for src in \
        "$OAG_SRC/Platform/log.c" \
        "$OAG_SRC/OpenAttributeGraphCxx/Data/OAGUniqueID.c" \
        "$OAG_SRC/OpenAttributeGraphCxx/Version/OAGVersion.c" \
        "$AG_ROOT/AGSymbolAliases.c"
    do
        idx=$((idx + 1))
        out="$OBJ/oag/cxx/${idx}_$(basename "$src" .c).o"
        clang -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $OAG_DEFS $OAG_INC -c "$src" -o "$out" 2>>"$LOGDIR/1_oag_cxx.log" || OAG_OK=0
        obj_list="$obj_list $out"
    done
    for src in "$OAG_SRC/Utilities/HashTable.cpp" "$OAG_SRC/Utilities/Heap.cpp" $(find "$OAG_SRC/OpenAttributeGraphCxx" -name '*.cpp' | sort); do
        idx=$((idx + 1))
        out="$OBJ/oag/cxx/${idx}_$(basename "$src" .cpp).o"
        clang++ -std=c++20 -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $OAG_DEFS $OAG_INC -Wno-nullability-completeness -c "$src" -o "$out" 2>>"$LOGDIR/1_oag_cxx.log" || OAG_OK=0
        obj_list="$obj_list $out"
    done
    for src in $(find "$OAG_SRC/OpenAttributeGraphCxx" -name '*.mm' | sort); do
        idx=$((idx + 1))
        out="$OBJ/oag/cxx/${idx}_$(basename "$src" .mm).o"
        clang++ -std=c++20 -x objective-c++ -fobjc-arc -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $OAG_DEFS $OAG_INC -Wno-nullability-completeness -c "$src" -o "$out" 2>>"$LOGDIR/1_oag_cxx.log" || OAG_OK=0
        obj_list="$obj_list $out"
    done
    if [ "$OAG_OK" -eq 1 ]; then
        ar rcs "$OBJ/oag/libOpenAttributeGraphCxx.a" $obj_list
        echo "  OpenAttributeGraphCxx: PASS ($idx TUs)"
    else
        echo "  OpenAttributeGraphCxx: FAIL (see $LOGDIR/1_oag_cxx.log)"
    fi
else
    echo "  OpenAttributeGraphCxx: CACHED PASS"
fi

OAG_SWIFT_FILES=$(find "$OAG_SRC/OpenAttributeGraph" -name '*.swift' | sort)
if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 -module-name OpenAttributeGraph -cxx-interoperability-mode=default \
    -DSWIFT_PACKAGE -enable-upcoming-feature InternalImportsByDefault -enable-experimental-feature Extern \
    -DOPENATTRIBUTEGRAPH -DOPENATTRIBUTEGRAPH_RELEASE_2024 \
    -DOPENATTRIBUTEGRAPH_SUPPORT_2021_API -DOPENATTRIBUTEGRAPH_SUPPORT_2022_API \
    -DOPENATTRIBUTEGRAPH_SUPPORT_2023_API -DOPENATTRIBUTEGRAPH_SUPPORT_2024_API \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -I "$OAG_SRC/Platform/include" -I "$OAG_SRC/Utilities/include" -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
    -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -std=c++20 \
    -emit-module -emit-module-path "$OBJ/oag/swift/OpenAttributeGraph.swiftmodule" \
    -c $OAG_SWIFT_FILES -o "$OBJ/oag/swift/OpenAttributeGraph.o" >"$LOGDIR/1_oag_swift.log" 2>&1; then
    echo "  OpenAttributeGraph (Swift): PASS"
else
    echo "  OpenAttributeGraph (Swift): FAIL (see $LOGDIR/1_oag_swift.log)"
fi

SHIMS_SWIFT_FILES=$(find "$OAG_SRC/OpenAttributeGraphShims" -name '*.swift' ! -path '*/Adapter/*' ! -name 'DebugClient.swift' ! -name 'Graph+Debug.swift' ! -name 'Metadata+Debug.swift' | sort)
if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 -module-name OpenAttributeGraphShims -cxx-interoperability-mode=default \
    -DSWIFT_PACKAGE -DOPENATTRIBUTEGRAPH -DOPENATTRIBUTEGRAPH_RELEASE_2024 \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -I "$OBJ/oag/swift" \
    -I "$OAG_SRC/Platform/include" -I "$OAG_SRC/Utilities/include" -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
    -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -std=c++20 \
    -emit-module -emit-module-path "$OBJ/oag/swift/OpenAttributeGraphShims.swiftmodule" \
    -c $SHIMS_SWIFT_FILES -o "$OBJ/oag/swift/OpenAttributeGraphShims.o" >"$LOGDIR/1_oag_shims.log" 2>&1; then
    echo "  OpenAttributeGraphShims (Swift): PASS"
else
    echo "  OpenAttributeGraphShims (Swift): FAIL (see $LOGDIR/1_oag_shims.log)"
fi

# ------------------------------------------------------------------
# Stage 2: OpenCoreGraphicsShims + OpenQuartzCoreShims (74786b9)
# ------------------------------------------------------------------
echo "=== [2/7] OpenCoreGraphicsShims + OpenQuartzCoreShims ==="
OCG_SRC="$DEPS/OpenCoreGraphics/Sources"
if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 -module-name OpenCoreGraphicsShims -DSWIFT_PACKAGE -DOPENCOREGRAPHICS_COREGRAPHICS \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -emit-module -emit-module-path "$OBJ/ocg/OpenCoreGraphicsShims.swiftmodule" \
    -c "$OCG_SRC/OpenCoreGraphicsShims/Export.swift" -o "$OBJ/ocg/OpenCoreGraphicsShims.o" >"$LOGDIR/2_ocg.log" 2>&1; then
    echo "  OpenCoreGraphicsShims: PASS"
else
    echo "  OpenCoreGraphicsShims: FAIL (see $LOGDIR/2_ocg.log)"
fi

if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 -module-name OpenQuartzCoreShims -DSWIFT_PACKAGE -DOPENCOREGRAPHICS_COREGRAPHICS \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -emit-module -emit-module-path "$OBJ/ocg/OpenQuartzCoreShims.swiftmodule" \
    -c "$OCG_SRC/OpenQuartzCoreShims/Export.swift" -o "$OBJ/ocg/OpenQuartzCoreShims.o" >"$LOGDIR/2_oqc.log" 2>&1; then
    echo "  OpenQuartzCoreShims: PASS"
else
    echo "  OpenQuartzCoreShims: FAIL (see $LOGDIR/2_oqc.log)"
fi

# ------------------------------------------------------------------
# Stage 3: OpenRenderBox (ee86b26) - pure open-source, no Apple RenderBox
# ------------------------------------------------------------------
echo "=== [3/7] OpenRenderBox (ee86b26) ==="
ORB_SRC="$DEPS/OpenRenderBox/Sources"
ORB_INC="-I$ORB_SRC/OpenRenderBoxCxx/include -I$ORB_SRC/OpenRenderBoxCxx -I$ORB_SRC/OpenRenderBoxShimsCxx/include/OpenRenderBox"
ORB_DEFS="-DOPENRENDERBOX=1 -DNDEBUG=1 -DOPENRENDERBOX_RELEASE=2024 -DOPENRENDERBOX_COREGRAPHICS=1"
if [ ! -f "$OBJ/orb/libOpenRenderBoxCxx.a" ]; then
    ORB_OK=1
    orb_idx=0
    orb_objs=""
    for src in $(find "$ORB_SRC/OpenRenderBoxCxx" -name '*.c' | sort); do
        orb_idx=$((orb_idx + 1))
        out="$OBJ/orb/cxx/${orb_idx}_$(basename "$src" .c).o"
        clang -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $ORB_DEFS $ORB_INC -c "$src" -o "$out" 2>>"$LOGDIR/3_orb_cxx.log" || ORB_OK=0
        orb_objs="$orb_objs $out"
    done
    for src in $(find "$ORB_SRC/OpenRenderBoxCxx" -name '*.cpp' | sort); do
        orb_idx=$((orb_idx + 1))
        out="$OBJ/orb/cxx/${orb_idx}_$(basename "$src" .cpp).o"
        clang++ -std=c++20 -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $ORB_DEFS $ORB_INC -Wno-nullability-completeness -c "$src" -o "$out" 2>>"$LOGDIR/3_orb_cxx.log" || ORB_OK=0
        orb_objs="$orb_objs $out"
    done
    for src in $(find "$ORB_SRC/OpenRenderBoxCxx" -name '*.m' | sort); do
        orb_idx=$((orb_idx + 1))
        out="$OBJ/orb/cxx/${orb_idx}_$(basename "$src" .m).o"
        clang -fobjc-arc -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $ORB_DEFS $ORB_INC -Wno-nullability-completeness -c "$src" -o "$out" 2>>"$LOGDIR/3_orb_cxx.log" || ORB_OK=0
        orb_objs="$orb_objs $out"
    done
    for src in $(find "$ORB_SRC/OpenRenderBoxCxx" -name '*.mm' | sort); do
        orb_idx=$((orb_idx + 1))
        out="$OBJ/orb/cxx/${orb_idx}_$(basename "$src" .mm).o"
        clang++ -std=c++20 -x objective-c++ -fobjc-arc -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $ORB_DEFS $ORB_INC -Wno-nullability-completeness -c "$src" -o "$out" 2>>"$LOGDIR/3_orb_cxx.log" || ORB_OK=0
        orb_objs="$orb_objs $out"
    done
    if [ "$ORB_OK" -eq 1 ]; then
        ar rcs "$OBJ/orb/libOpenRenderBoxCxx.a" $orb_objs
        echo "  OpenRenderBoxCxx: PASS ($orb_idx TUs)"
    else
        echo "  OpenRenderBoxCxx: FAIL (see $LOGDIR/3_orb_cxx.log)"
    fi
else
    echo "  OpenRenderBoxCxx: CACHED PASS"
fi

ORB_SWIFT_FILES=$(find "$ORB_SRC/OpenRenderBox" -name '*.swift' | sort)
if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 -module-name OpenRenderBox -package-name OpenRenderBox -DSWIFT_PACKAGE \
    -enable-upcoming-feature InternalImportsByDefault -enable-experimental-feature Extern \
    -DOPENRENDERBOX -DOPENRENDERBOX_RELEASE_2024 -DOPENRENDERBOX_COREGRAPHICS \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -I "$OBJ/ocg" -I "$ORB_SRC/OpenRenderBoxCxx/include" \
    -Xcc -DOPENRENDERBOX=1 -Xcc -DOPENRENDERBOX_RELEASE=2024 -Xcc -DOPENRENDERBOX_COREGRAPHICS=1 \
    -emit-module -emit-module-path "$OBJ/orb/swift/OpenRenderBox.swiftmodule" \
    -c $ORB_SWIFT_FILES -o "$OBJ/orb/swift/OpenRenderBox.o" >"$LOGDIR/3_orb_swift.log" 2>&1; then
    echo "  OpenRenderBox (Swift): PASS"
else
    echo "  OpenRenderBox (Swift): FAIL (see $LOGDIR/3_orb_swift.log)"
fi

if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 -module-name OpenRenderBoxShims -package-name OpenRenderBox -DSWIFT_PACKAGE \
    -enable-upcoming-feature InternalImportsByDefault \
    -DOPENRENDERBOX -DOPENRENDERBOX_RELEASE_2024 -DOPENRENDERBOX_COREGRAPHICS \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -I "$OBJ/orb/swift" -I "$OBJ/ocg" \
    -I "$ORB_SRC/OpenRenderBoxCxx/include" -I "$ORB_SRC/OpenRenderBoxShimsCxx/include/OpenRenderBox" \
    -emit-module -emit-module-path "$OBJ/orb/swift/OpenRenderBoxShims.swiftmodule" \
    -c "$ORB_SRC/OpenRenderBoxShims/ORBShims.swift" -o "$OBJ/orb/swift/OpenRenderBoxShims.o" >"$LOGDIR/3_orb_shims.log" 2>&1; then
    echo "  OpenRenderBoxShims (Swift): PASS"
else
    echo "  OpenRenderBoxShims (Swift): FAIL (see $LOGDIR/3_orb_shims.log)"
fi

# ------------------------------------------------------------------
# Stage 4: OpenObservation (b030e44)
# ------------------------------------------------------------------
echo "=== [4/7] OpenObservation (b030e44) ==="
OBS_SRC="$DEPS/OpenObservation/Sources"
OBS_SWIFT_FILES=$(find "$OBS_SRC/OpenObservation" -name '*.swift' | sort)
if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 -module-name OpenObservation -DSWIFT_PACKAGE \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -emit-module -emit-module-path "$OBJ/obs/OpenObservation.swiftmodule" \
    -c $OBS_SWIFT_FILES -o "$OBJ/obs/OpenObservation.o" >"$LOGDIR/4_obs.log" 2>&1; then
    echo "  OpenObservation (Swift): PASS"
else
    echo "  OpenObservation (Swift): FAIL (see $LOGDIR/4_obs.log)"
fi

# ------------------------------------------------------------------
# Stage 5: OpenSwiftUI_SPI (2dd4001) - zero Apple private frameworks
# ------------------------------------------------------------------
echo "=== [5/7] OpenSwiftUI_SPI (2dd4001) ==="
SPI_SRC="$OSUI/Sources/OpenSwiftUI_SPI"
SPI_INC="-I$SPI_SRC -I$ORB_SRC/OpenRenderBoxShimsCxx/include/OpenRenderBox -I$ORB_SRC/OpenRenderBoxCxx/include"
SPI_DEFS="-DOPENSWIFTUI=1 -DNDEBUG=1 -DOPENSWIFTUI_LINK_COREUI=0"
spi_fail=0
spi_ok=0
for src in $(find "$SPI_SRC" -type f \( -name '*.c' -o -name '*.m' \) | sort); do
    base=$(basename "$src")
    out="$OBJ/spi/${spi_ok}_${spi_fail}_${base}.o"
    if [ "${src%.m}" != "$src" ]; then
        if clang -fobjc-arc -fmodules -fmodule-name=OpenSwiftUI_SPI $MODCACHE_CLANG -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $SPI_DEFS $SPI_INC -c "$src" -o "$out" 2>>"$LOGDIR/5_spi.log"; then
            spi_ok=$((spi_ok + 1))
        else
            spi_fail=$((spi_fail + 1))
        fi
    else
        if clang -fmodules -fmodule-name=OpenSwiftUI_SPI $MODCACHE_CLANG -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $SPI_DEFS $SPI_INC -c "$src" -o "$out" 2>>"$LOGDIR/5_spi.log"; then
            spi_ok=$((spi_ok + 1))
        else
            spi_fail=$((spi_fail + 1))
        fi
    fi
done
echo "  OpenSwiftUI_SPI: ok=$spi_ok fail=$spi_fail (see $LOGDIR/5_spi.log)"

# ------------------------------------------------------------------
# Stage 6: OpenSwiftUICore (2dd4001) -> -module-name SwiftUICore
# ------------------------------------------------------------------
echo "=== [6/7] OpenSwiftUICore (2dd4001) as SwiftUICore ==="
CORE_SWIFT_FILES=$(find "$OSUI/Sources/OpenSwiftUICore" -name '*.swift' | sort)
if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 \
    -module-name SwiftUICore \
    -package-name OpenSwiftUI \
    -module-alias OpenSwiftUICore=SwiftUICore \
    -module-abi-name SwiftUI \
    -enable-upcoming-feature BareSlashRegexLiterals \
    -enable-upcoming-feature InternalImportsByDefault \
    -enable-upcoming-feature InferSendableFromCaptures \
    -enable-experimental-feature Extern \
    -DOPENSWIFTUI_XCFRAMEWORK_BUILD \
    -Xfrontend -unavailable-decl-optimization=stub \
    -Xfrontend -experimental-spi-only-imports \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v1_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v1_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_macOS_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v2_1:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v2_3:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_macOS_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_watchOS_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v3_2:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v3_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_watchOS_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v4_1:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v4_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v5_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_watchOS_v5_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_1:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_2:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_5:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v6_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v6_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v6_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v6_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_visionOS_v6_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v7_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v7_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v8_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=_distantFuture:iOS 99.0, macOS 99.0, tvOS 99.0, watchOS 99.0, visionOS 99.0" \
    -DSWIFT_PACKAGE -DOPENSWIFTUI -DOPENSWIFTUI_RELEASE_2024 \
    -DOPENSWIFTUI_SUPPORT_2021_API -DOPENSWIFTUI_SUPPORT_2022_API -DOPENSWIFTUI_SUPPORT_2023_API -DOPENSWIFTUI_SUPPORT_2024_API \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -I "$OBJ/oag/swift" -I "$OBJ/ocg" -I "$OBJ/orb/swift" -I "$OBJ/obs" \
    -I "$OAG_SRC/Platform/include" -I "$OAG_SRC/Utilities/include" -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
    -I "$ORB_SRC/OpenRenderBoxCxx/include" -I "$ORB_SRC/OpenRenderBoxShimsCxx/include/OpenRenderBox" \
    -I "$SPI_SRC" \
    -Xcc -DOPENSWIFTUI=1 -Xcc -DOPENSWIFTUI_LINK_COREUI=0 -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENRENDERBOX=1 -Xcc -DOPENRENDERBOX_RELEASE=2024 -Xcc -DOPENRENDERBOX_COREGRAPHICS=1 \
    -emit-module -emit-module-path "$OBJ/core/SwiftUICore.swiftmodule" \
    -c $CORE_SWIFT_FILES -o "$OBJ/core/SwiftUICore.o" >"$LOGDIR/6_core.log" 2>&1; then
    echo "  OpenSwiftUICore (SwiftUICore): PASS"
else
    echo "  OpenSwiftUICore (SwiftUICore): FAIL (see $LOGDIR/6_core.log)"
fi

# ------------------------------------------------------------------
# Stage 7: COpenSwiftUI + OpenSwiftUI (2dd4001) -> -module-name SwiftUI
# ------------------------------------------------------------------
echo "=== [7/7] COpenSwiftUI + OpenSwiftUI (2dd4001) as SwiftUI ==="
CUI_SRC="$OSUI/Sources/COpenSwiftUI"
cui_ok=0
cui_fail=0
for src in $(find "$CUI_SRC" -type f \( -name '*.c' -o -name '*.m' \) | sort); do
    base=$(basename "$src")
    out="$OBJ/cui/${cui_ok}_${cui_fail}_${base}.o"
    if [ "${src%.m}" != "$src" ]; then
        if clang -fobjc-arc -fmodules -fmodule-name=COpenSwiftUI $MODCACHE_CLANG -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $SPI_DEFS -I"$CUI_SRC" $SPI_INC -c "$src" -o "$out" 2>>"$LOGDIR/7_cui.log"; then
            cui_ok=$((cui_ok + 1))
        else
            cui_fail=$((cui_fail + 1))
        fi
    else
        if clang -fmodules -fmodule-name=COpenSwiftUI $MODCACHE_CLANG -arch arm64 -mmacosx-version-min=$MINVER -isysroot "$SDK" -O2 -fPIC $SPI_DEFS -I"$CUI_SRC" $SPI_INC -c "$src" -o "$out" 2>>"$LOGDIR/7_cui.log"; then
            cui_ok=$((cui_ok + 1))
        else
            cui_fail=$((cui_fail + 1))
        fi
    fi
done
echo "  COpenSwiftUI: ok=$cui_ok fail=$cui_fail (see $LOGDIR/7_cui.log)"

UI_SWIFT_FILES=$(find "$OSUI/Sources/OpenSwiftUI" -name '*.swift' | sort)
if "$SWIFTC" -O -wmo -parse-as-library -enable-library-evolution -no-verify-emitted-module-interface \
    -swift-version 5 \
    -module-name SwiftUI \
    -package-name OpenSwiftUI \
    -module-alias OpenSwiftUI=SwiftUI \
    -module-alias OpenSwiftUICore=SwiftUICore \
    -enable-upcoming-feature BareSlashRegexLiterals \
    -enable-upcoming-feature InternalImportsByDefault \
    -enable-upcoming-feature InferSendableFromCaptures \
    -enable-experimental-feature Extern \
    -DOPENSWIFTUI_XCFRAMEWORK_BUILD \
    -Xfrontend -unavailable-decl-optimization=stub \
    -Xfrontend -experimental-spi-only-imports \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v1_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v1_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_macOS_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v2_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v2_1:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v2_3:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_macOS_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_watchOS_v3_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v3_2:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v3_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_watchOS_v4_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v4_1:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v4_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v5_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_watchOS_v5_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_1:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_2:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v5_5:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v6_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_iOS_v6_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_tvOS_v6_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v6_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_visionOS_v6_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v7_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v7_4:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=OpenSwiftUI_v8_0:iOS 13.0, macOS 10.15, tvOS 13.0, watchOS 6.0, visionOS 1.0" \
    -enable-experimental-feature "AvailabilityMacro=_distantFuture:iOS 99.0, macOS 99.0, tvOS 99.0, watchOS 99.0, visionOS 99.0" \
    -DSWIFT_PACKAGE -DOPENSWIFTUI -DOPENSWIFTUI_RELEASE_2024 \
    -DOPENSWIFTUI_SUPPORT_2021_API -DOPENSWIFTUI_SUPPORT_2022_API -DOPENSWIFTUI_SUPPORT_2023_API -DOPENSWIFTUI_SUPPORT_2024_API \
    -target "$TARGET" -sdk "$SDK" $MODCACHE_SWIFT \
    -I "$OBJ/core" -I "$OBJ/oag/swift" -I "$OBJ/ocg" -I "$OBJ/orb/swift" -I "$OBJ/obs" \
    -I "$OAG_SRC/Platform/include" -I "$OAG_SRC/Utilities/include" -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
    -I "$ORB_SRC/OpenRenderBoxCxx/include" -I "$ORB_SRC/OpenRenderBoxShimsCxx/include/OpenRenderBox" \
    -I "$SPI_SRC" -I "$CUI_SRC" \
    -Xcc -DOPENSWIFTUI=1 -Xcc -DOPENSWIFTUI_LINK_COREUI=0 -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENRENDERBOX=1 -Xcc -DOPENRENDERBOX_RELEASE=2024 -Xcc -DOPENRENDERBOX_COREGRAPHICS=1 \
    -emit-module -emit-module-path "$OBJ/ui/SwiftUI.swiftmodule" \
    -c $UI_SWIFT_FILES -o "$OBJ/ui/SwiftUI.o" >"$LOGDIR/7_ui.log" 2>&1; then
    echo "  OpenSwiftUI (SwiftUI): PASS"
else
    echo "  OpenSwiftUI (SwiftUI): FAIL (see $LOGDIR/7_ui.log)"
fi
