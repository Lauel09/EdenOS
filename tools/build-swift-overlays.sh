#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-swift-overlays.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS Swift Darwin overlays:
#   P7-T17c:
#   - /usr/lib/swift/libswiftObjectiveC.dylib
#   - /usr/lib/swift/libswiftCoreGraphics.dylib
#   - /usr/lib/swift/libswiftDispatch.dylib
#   - /usr/lib/swift/libswiftFoundation.dylib (relinked with P7 ObjC bridging overlay)
#   P7-T17d (Desktop & GUI overlays):
#   - /usr/lib/swift/libswiftCoreFoundation.dylib
#   - /usr/lib/swift/libswiftIOKit.dylib
#   - /usr/lib/swift/libswiftQuartzCore.dylib
#   - /usr/lib/swift/libswiftXPC.dylib
#   - /usr/lib/swift/libswiftUniformTypeIdentifiers.dylib
#   - /usr/lib/swift/libswiftMetal.dylib
#   - /usr/lib/swift/libswiftAppKit.dylib
#   - /usr/lib/swift/libswiftCoreMedia.dylib
#   - /usr/lib/swift/libswiftAVFoundation.dylib
#   - /usr/lib/swift/libswiftWebKit.dylib
#
# Usage:
#   tools/build-swift-overlays.sh [--arch arm64|amd64|both]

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
BUILD_ROOT="${BUILD_ROOT:-$BUILD}"
export BUILD_ROOT
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
SDK="${SDK:-$(eden_find_sdk)}"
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
        libswiftCoreFoundation.dylib \
        libswiftFoundation.dylib \
        libswiftIOKit.dylib \
        libswiftQuartzCore.dylib \
        libswiftXPC.dylib \
        libswiftUniformTypeIdentifiers.dylib \
        libswiftMetal.dylib \
        libswiftAppKit.dylib \
        libswiftCoreMedia.dylib \
        libswiftAVFoundation.dylib \
        libswiftWebKit.dylib \
        libswift_Concurrency.dylib \
        libswift_DarwinFoundation1.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftSynchronization.dylib \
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
    local verify_arch="$expected_arch"
    if [ "$verify_arch" = "x86_64" ]; then
        verify_arch="amd64"
    fi

    local got_arch got_id
    got_arch=$(lipo -archs "$dylib")
    [ "$got_arch" = "$expected_arch" ] || { echo "FAIL: $dylib arch=$got_arch != $expected_arch" >&2; exit 1; }
    got_id=$(otool -D "$dylib" | tail -n +2 | head -n 1)
    [ "$got_id" = "$expected_id" ] || { echo "FAIL: $dylib id=$got_id != $expected_id" >&2; exit 1; }
    sh "$ROOT/tools/fleet/verify-bin.sh" "$verify_arch" "$dylib"
}

relink_foundation_framework() {
    local arch="$1"
    local slice_arch="$2"
    local sysroot="$3"
    local objdir="$4"
    local payload_archive="$5"
    local cc_extra="$6"

    local bmake_bin
    bmake_bin="${BMAKE:-$(command -v bmake || true)}"
    if [ -z "$bmake_bin" ]; then
        local _brew_pfx="${HOMEBREW_PREFIX:-}"
        if [ -z "$_brew_pfx" ] && command -v brew >/dev/null 2>&1; then
            _brew_pfx=$(brew --prefix 2>/dev/null || true)
        elif [ -z "$_brew_pfx" ] && [ -x /opt/homebrew/bin/brew ]; then # probe
            _brew_pfx=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
        fi
        for _d in ${_brew_pfx:+"$_brew_pfx/bin"} /usr/local/bin /usr/bin; do
            if [ -x "$_d/bmake" ]; then
                bmake_bin="$_d/bmake"
                break
            fi
        done
    fi
    [ -n "$bmake_bin" ] && [ -x "$bmake_bin" ] || { echo "FAIL: bmake not found in PATH (set BMAKE)" >&2; exit 1; }

    local bmake_arch target_triple eden_sdkroot
    if [ "$arch" = "arm64" ]; then
        bmake_arch="arm64"
        target_triple="aarch64-apple-darwin"
        if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "${EDEN_SDKROOT}/usr/include" ]; then
            eden_sdkroot="$EDEN_SDKROOT"
        elif [ -d "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/include" ]; then
            eden_sdkroot="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        else
            eden_sdkroot="$BUILD/sdk-edenos-arm64"
        fi
    else
        bmake_arch="x86_64"
        target_triple="x86_64-apple-darwin"
        if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "${EDEN_SDKROOT}/usr/include" ]; then
            eden_sdkroot="$EDEN_SDKROOT"
        elif [ -d "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/include" ]; then
            local base_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
            eden_sdkroot="$objdir/eden-sdk-amd64"
            mkdir -p "$eden_sdkroot/System/Library/Frameworks" "$eden_sdkroot/usr"
            ln -sfn "$base_sdk/usr/include" "$eden_sdkroot/usr/include"
            ln -sfn "$base_sdk/usr/local" "$eden_sdkroot/usr/local"
            ln -sfn "$sysroot/usr/lib" "$eden_sdkroot/usr/lib"
            for fw_path in "$sysroot/System/Library/Frameworks/"*.framework; do
                [ -e "$fw_path" ] || continue
                local fw_name
                fw_name=$(basename "$fw_path")
                [ "$fw_name" = "Foundation.framework" ] && continue
                ln -sfn "$fw_path" "$eden_sdkroot/System/Library/Frameworks/$fw_name"
            done
            if [ -d "$base_sdk/System/Library/Frameworks/System.framework" ] && [ ! -e "$eden_sdkroot/System/Library/Frameworks/System.framework" ]; then
                ln -sfn "$base_sdk/System/Library/Frameworks/System.framework" \
                    "$eden_sdkroot/System/Library/Frameworks/System.framework"
            fi
        else
            eden_sdkroot="$BUILD/sdk-edenos-amd64"
        fi
    fi
    [ -d "$eden_sdkroot/usr/include" ] || { echo "FAIL: missing EdenOS SDK at $eden_sdkroot" >&2; exit 1; }

    local cc_wrap="$BUILD/ninja-$arch/tools/cc"
    local cxx_wrap="$BUILD/ninja-$arch/tools/cxx"
    if [ ! -x "$cc_wrap" ] || [ ! -x "$cxx_wrap" ]; then
        local eden_clang="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang"
        if [ ! -x "$eden_clang" ]; then
            eden_clang=$(eden_find_host_clang)
        fi
        local eden_clangxx="${eden_clang}++"
        if [ ! -x "$eden_clangxx" ]; then
            eden_clangxx=$(eden_find_host_clangxx)
        fi
        cc_wrap="$objdir/eden-cc-$arch.sh"
        cxx_wrap="$objdir/eden-cxx-$arch.sh"
        cat > "$cc_wrap" <<EOF
#!/bin/sh
unset MACOSX_DEPLOYMENT_TARGET
exec "$eden_clang" --target=$target_triple $cc_extra "\$@"
EOF
        cat > "$cxx_wrap" <<EOF
#!/bin/sh
unset MACOSX_DEPLOYMENT_TARGET
exec "$eden_clangxx" --target=$target_triple $cc_extra "\$@"
EOF
        chmod +x "$cc_wrap" "$cxx_wrap"
    fi

    local makeobjdirprefix="$BUILD/ninja-$arch/bmake-obj"
    mkdir -p "$makeobjdirprefix"

    local jobs
    jobs=$(sysctl -n hw.ncpu 2>/dev/null || echo 8)

    local fdn_cc_wrap="$objdir/eden-fdn-cc-$arch.sh"
    cat > "$fdn_cc_wrap" <<EOF
#!/bin/sh
is_fdn_link=0
for _a in "\$@"; do
    case "\$_a" in
        *-force_load*libswiftFoundationPayload.a*) is_fdn_link=1 ;;
    esac
done
if [ "\$is_fdn_link" -eq 1 ]; then
    exec "$cc_wrap" "\$@" \
        "$sysroot/usr/lib/swift/libswift_Concurrency.dylib" \
        "$sysroot/usr/lib/swift/libswiftCoreFoundation.dylib" \
        "$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVMa,_\$s8Dispatch0A4DataV10FoundationE6RegionVMa' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVMn,_\$s8Dispatch0A4DataV10FoundationE6RegionVMn' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVN,_\$s8Dispatch0A4DataV10FoundationE6RegionVN' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVAA0D8ProtocolAAMc,_\$s8Dispatch0A4DataV10FoundationE6RegionVAD0B8ProtocolADMc' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVAA15ContiguousBytesAAMc,_\$s8Dispatch0A4DataV10FoundationE6RegionVAD15ContiguousBytesADMc' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVSlAAMc,_\$s8Dispatch0A4DataV10FoundationE6RegionVSlADMc' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVSKAAMc,_\$s8Dispatch0A4DataV10FoundationE6RegionVSKADMc' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVSkAAMc,_\$s8Dispatch0A4DataV10FoundationE6RegionVSkADMc' \
        '-Wl,-alias,_\$s10Foundation23_EdenDispatchDataRegionVSTAAMc,_\$s8Dispatch0A4DataV10FoundationE6RegionVSTADMc' \
        '-Wl,-alias,_\$s10Foundation14SortComparatorP7compareyAA16ComparisonResultO8ComparedQz_AHtFTq,_\$s10Foundation14SortComparatorP7compareySo18NSComparisonResultV8ComparedQz_AHtFTq' \
        '-Wl,-alias,_\$s10Foundation11FormatStylePA2A3URLVAAEABVRszrlE3urlAFvgZ,_\$s10Foundation11FormatStylePA2A3URLVABVRszrlE3urlAFvgZ' \
        '-Wl,-alias,_\$s10Foundation11FormatStylePA2A4DateVAAEABVRszrlE8dateTimeAFvgZ,_\$s10Foundation11FormatStylePA2A4DateVABVRszrlE8dateTimeAFvgZ' \
        '-Wl,-alias,_\$s10Foundation11FormatStylePA2A4DateVAAEABVRszrlE8dateTimeAFvgZ,_\$s10Foundation20ParseableFormatStylePA2A4DateV0cD0VRszrlE8dateTimeAGvgZ' \
        '-Wl,-alias,_\$s10Foundation3URLVAAE11FormatStyleV22ComponentDisplayOptionV5neverAGvgZ,_\$s10Foundation3URLV11FormatStyleV22ComponentDisplayOptionV5neverAGvgZ' \
        '-Wl,-alias,_\$s10Foundation3URLVAAE11FormatStyleV22ComponentDisplayOptionVMa,_\$s10Foundation3URLV11FormatStyleV22ComponentDisplayOptionVMa' \
        '-Wl,-alias,_\$s10Foundation3URLVAAE11FormatStyleV6schemeyA2E22ComponentDisplayOptionVF,_\$s10Foundation3URLV11FormatStyleV6schemeyA2E22ComponentDisplayOptionVF' \
        '-Wl,-alias,_\$s10Foundation3URLVAAE11FormatStyleVAadAMc,_\$s10Foundation3URLV11FormatStyleVAadAMc' \
        '-Wl,-alias,_\$s10Foundation3URLVAAE11FormatStyleVMa,_\$s10Foundation3URLV11FormatStyleVMa' \
        '-Wl,-alias,_\$s10Foundation3URLVAAE9formattedy12FormatOutputQzxAA0D5StyleRzAC0D5InputRtzlF,_\$s10Foundation3URLV9formattedy12FormatOutputQzxAA0D5StyleRzAC0D5InputRtzlF' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV04TimeD0V7omittedAGvgZ,_\$s10Foundation4DateV11FormatStyleV04TimeD0V7omittedAGvgZ' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV04TimeD0V9shortenedAGvgZ,_\$s10Foundation4DateV11FormatStyleV04TimeD0V9shortenedAGvgZ' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV04TimeD0VMa,_\$s10Foundation4DateV11FormatStyleV04TimeD0VMa' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV04TimeD0VMn,_\$s10Foundation4DateV11FormatStyleV04TimeD0VMn' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV0bD0V11abbreviatedAGvgZ,_\$s10Foundation4DateV11FormatStyleV0bD0V11abbreviatedAGvgZ' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV0bD0V4longAGvgZ,_\$s10Foundation4DateV11FormatStyleV0bD0V4longAGvgZ' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV0bD0V7omittedAGvgZ,_\$s10Foundation4DateV11FormatStyleV0bD0V7omittedAGvgZ' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV0bD0VMa,_\$s10Foundation4DateV11FormatStyleV0bD0VMa' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV0bD0VMn,_\$s10Foundation4DateV11FormatStyleV0bD0VMn' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV4date4time6locale8calendar0F4Zone21capitalizationContextA2E0bD0VSg_AE04TimeD0VSgAA6LocaleVAA8CalendarVAA0lI0VAA0cd14CapitalizationK0VtcfC,_\$s10Foundation4DateV11FormatStyleV4date4time6locale8calendar0F4Zone21capitalizationContextA2E0bD0VSg_AE04TimeD0VSgAA6LocaleVAA8CalendarVAA0lI0VAA0cd14CapitalizationK0VtcfC' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleV6formatySSACF,_\$s10Foundation4DateV11FormatStyleV6formatySSACF' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleVAadAMc,_\$s10Foundation4DateV11FormatStyleVAadAMc' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE11FormatStyleVMa,_\$s10Foundation4DateV11FormatStyleVMa' \
        '-Wl,-alias,_\$s10Foundation4DateVAAE9formatted4date4timeSSAcAE11FormatStyleV0bG0V_AH04TimeG0VtF,_\$s10Foundation4DateV9formatted4date4timeSSAC11FormatStyleV0bG0V_AH04TimeG0VtF'
fi
exec "$cc_wrap" "\$@"
EOF
    chmod +x "$fdn_cc_wrap"

    local host_cc host_cxx
    host_cc=$(eden_find_host_clang)
    host_cxx=$(eden_find_host_clangxx)

    echo "==> [build-swift-overlays][$arch] Relinking Foundation.framework with Swift Foundation payload"
    acquire_lock
    trap release_lock EXIT
    MAKESYSPATH="$ROOT/BSD/share/mk" \
    MAKEOBJDIRPREFIX="$makeobjdirprefix" \
    CC="$fdn_cc_wrap" \
    CXX="$cxx_wrap" \
    TARGET_CLANG="$fdn_cc_wrap" \
    "$bmake_bin" -C "$ROOT" -j"$jobs" \
        TARGET_ARCH="$bmake_arch" \
        ROOT_BINARY_DIR="$BUILD" \
        SYSROOT_DIR="$sysroot" \
        EDEN_SDKROOT="$eden_sdkroot" \
        MAKEOBJDIRPREFIX="$makeobjdirprefix" \
        SWIFT_FDN_PAYLOAD="$payload_archive" \
        HOST_CC="$host_cc" \
        HOST_CXX="$host_cxx" \
        SKIP_STAGE_DEPS=1 \
        TOP_SUBDIR=Frameworks \
        FMWK_SUBDIR=Foundation \
        Frameworks
    codesign -f -s - "$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" 2>/dev/null || true
    codesign -f -s - "$eden_sdkroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" 2>/dev/null || true
    release_lock
    trap - EXIT
}

build_arch() {
    local arch="$1"
    local slice_arch target sysroot objdir core_dir fdn_dir cc_extra swift_extra

    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        sysroot="$EDEN_SYSROOT"
    else
        sysroot="$BUILD/sysroot-$arch"
    fi
    objdir="$BUILD/obj-swift-overlays-$arch"
    core_dir="$SWIFT_SRC/build-core-$arch"

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos15.0"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos15.0"
        cc_extra="-mno-avx -mno-avx2 -mno-fma"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    fdn_dir="${EDEN_SWIFT_FDN_DIR:-$SWIFT_SRC/build-foundation-$arch}"
    if [ ! -f "$fdn_dir/FoundationEssentials.o" ] && [ -f "$SWIFT_SRC/build-overlays-$slice_arch/FoundationEssentials.o" ]; then
        fdn_dir="$SWIFT_SRC/build-overlays-$slice_arch"
    fi

    local swift_sys="$sysroot/usr/lib/swift"
    [ -d "$swift_sys" ] || { echo "FAIL: missing $swift_sys" >&2; exit 1; }
    [ -f "$swift_sys/libswiftCore.dylib" ] || { echo "FAIL: missing $swift_sys/libswiftCore.dylib" >&2; exit 1; }
    [ -f "$fdn_dir/FoundationEssentials.o" ] || { echo "FAIL: missing $fdn_dir/FoundationEssentials.o" >&2; exit 1; }

    mkdir -p "$objdir"
    echo "==> [build-swift-overlays][$arch] Building Swift Darwin overlays ($target)"

    # ------------------------------------------------------------------
    # 0a. libswiftDarwin.dylib
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/Darwin/darwin_shims.c" -o "$objdir/darwin_shims.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Darwin -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Darwin/Darwin.swift" -o "$objdir/Darwin.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftDarwin.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/Darwin.o" "$objdir/darwin_shims.o" \
        "$swift_sys/libswiftCore.dylib" \
        -lSystem \
        -o "$objdir/libswiftDarwin.dylib"
    rewrite_swift_deps "$objdir/libswiftDarwin.dylib"
    verify_dylib "$objdir/libswiftDarwin.dylib" "$slice_arch" "/usr/lib/swift/libswiftDarwin.dylib"

    # ------------------------------------------------------------------
    # 0b. libswiftos.dylib
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/os/os_shims.c" -o "$objdir/os_shims.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name os -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/os/os.swift" -o "$objdir/os.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftos.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/os.o" "$objdir/os_shims.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftDarwin.dylib" \
        -lobjc -lSystem \
        -o "$objdir/libswiftos.dylib"
    rewrite_swift_deps "$objdir/libswiftos.dylib"
    verify_dylib "$objdir/libswiftos.dylib" "$slice_arch" "/usr/lib/swift/libswiftos.dylib"

    # ------------------------------------------------------------------
    # 0c. libswift_DarwinFoundation1.dylib (re-exports libswiftDarwin.dylib)
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/DarwinFoundation1/darwin_foundation1_force_load.c" -o "$objdir/darwin_foundation1_force_load.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswift_DarwinFoundation1.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$objdir/libswiftDarwin.dylib" \
        "$objdir/darwin_foundation1_force_load.o" \
        -lSystem \
        -o "$objdir/libswift_DarwinFoundation1.dylib"
    rewrite_swift_deps "$objdir/libswift_DarwinFoundation1.dylib"
    verify_dylib "$objdir/libswift_DarwinFoundation1.dylib" "$slice_arch" "/usr/lib/swift/libswift_DarwinFoundation1.dylib"

    # ------------------------------------------------------------------
    # 0d. libswiftSynchronization.dylib (Mutex + _Cell backed by os_unfair_lock)
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/Synchronization/synchronization_force_load.c" -o "$objdir/synchronization_force_load.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -parse-stdlib -enable-library-evolution \
        -enable-experimental-feature RawLayout \
        -enable-experimental-feature StaticExclusiveOnly \
        -module-name Synchronization \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Synchronization/Synchronization.swift" -o "$objdir/Synchronization.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftSynchronization.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/Synchronization.o" "$objdir/synchronization_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftDarwin.dylib" \
        -lSystem \
        -o "$objdir/libswiftSynchronization.dylib"
    rewrite_swift_deps "$objdir/libswiftSynchronization.dylib"
    verify_dylib "$objdir/libswiftSynchronization.dylib" "$slice_arch" "/usr/lib/swift/libswiftSynchronization.dylib"

    # ------------------------------------------------------------------
    # 1. libswiftObjectiveC.dylib
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/ObjectiveC/objc_force_load.c" -o "$objdir/objc_force_load.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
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

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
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
    # 3. libswiftDispatch.dylib (with Combine.Scheduler ABI when Combine.framework is staged)
    # ------------------------------------------------------------------
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/Dispatch/dispatch_shims.c" -o "$objdir/dispatch_shims.o"

    local combine_fw="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
    local combine_mod="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Modules"
    local sched_src="$SRC_DIR/Dispatch/DispatchCombineScheduler.swift"
    if [ -f "$combine_fw" ] && [ -d "$combine_mod/Combine.swiftmodule" ] && [ -f "$sched_src" ]; then
        "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -wmo -parse-as-library -enable-library-evolution \
            -swift-version 5 \
            -module-name Dispatch -import-underlying-module \
            -target "$target" -sdk "$SDK" $swift_extra \
            -I "$combine_mod" \
            -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
            -c "$SRC_DIR/Dispatch/Dispatch.swift" "$sched_src" -o "$objdir/Dispatch.o"

        clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
            -install_name /usr/lib/swift/libswiftDispatch.dylib \
            -current_version 56.0.0 -compatibility_version 1.0.0 \
            -Wl,-adhoc_codesign \
            "$objdir/Dispatch.o" "$objdir/dispatch_shims.o" \
            "$swift_sys/libswiftCore.dylib" \
            "$objdir/libswiftDarwin.dylib" \
            "$objdir/libswiftObjectiveC.dylib" \
            "$combine_fw" \
            -lobjc -lSystem \
            -o "$objdir/libswiftDispatch.dylib"
    else
        "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
            -module-name Dispatch -import-underlying-module \
            -target "$target" -sdk "$SDK" $swift_extra \
            -c "$SRC_DIR/Dispatch/Dispatch.swift" -o "$objdir/Dispatch.o"

        clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
            -install_name /usr/lib/swift/libswiftDispatch.dylib \
            -current_version 56.0.0 -compatibility_version 1.0.0 \
            -Wl,-adhoc_codesign \
            "$objdir/Dispatch.o" "$objdir/dispatch_shims.o" \
            "$swift_sys/libswiftCore.dylib" \
            "$objdir/libswiftDarwin.dylib" \
            "$objdir/libswiftObjectiveC.dylib" \
            -lobjc -lSystem \
            -o "$objdir/libswiftDispatch.dylib"
    fi
    rewrite_swift_deps "$objdir/libswiftDispatch.dylib"
    verify_dylib "$objdir/libswiftDispatch.dylib" "$slice_arch" "/usr/lib/swift/libswiftDispatch.dylib"

    # ------------------------------------------------------------------
    # 4. Foundation.framework (native Swift Foundation payload) + thin libswiftFoundation.dylib
    #    Matches macOS 13+/15+ ABI: Foundation.framework directly exports all _$s10Foundation*
    #    symbols with zero circular dependencies, and /usr/lib/swift/libswiftFoundation.dylib
    #    re-exports Foundation.framework via LC_REEXPORT_DYLIB for direct libswiftFoundation apps.
    # ------------------------------------------------------------------
    acquire_lock
    trap release_lock EXIT
    cp -f "$objdir/libswiftDarwin.dylib" "$swift_sys/libswiftDarwin.dylib"
    cp -f "$objdir/libswiftos.dylib" "$swift_sys/libswiftos.dylib"
    cp -f "$objdir/libswiftObjectiveC.dylib" "$swift_sys/libswiftObjectiveC.dylib"
    release_lock
    trap - EXIT

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -fno-objc-arc -c "$SRC_DIR/Foundation/EdenFoundationBridgeP7ObjC.m" -o "$objdir/EdenFoundationBridgeP7ObjC.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/Foundation/foundation_force_load.c" -o "$objdir/foundation_force_load.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -Onone -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" -o "$objdir/EdenFoundationOverlayP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name _EdenFoundationURLDataBridgeP7 \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Foundation/EdenFoundationURLDataBridgeP7.swift" -o "$objdir/EdenFoundationURLDataBridgeP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Foundation/EdenFoundationCharacterSetErrorP7.swift" -o "$objdir/EdenFoundationCharacterSetErrorP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Foundation/EdenFoundationIndexSetP7.swift" -o "$objdir/EdenFoundationIndexSetP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Foundation/EdenFoundationAsyncWSP8.swift" -o "$objdir/EdenFoundationAsyncWSP8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/Foundation/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor1P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/Foundation/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor2P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/Foundation/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor3P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/Foundation/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor4P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/Foundation/EdenFoundationCotEditor5P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor5P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/Foundation/EdenFoundationCotEditor6P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationCotEditor5P8.swift" \
        "$SRC_DIR/Foundation/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor6P8.o"

    local fdn_extra_objs=""
    if [ -f "$fdn_dir/EdenFoundationBridgeExtra.o" ]; then
        fdn_extra_objs="$fdn_dir/EdenFoundationBridgeExtra.o"
    fi

    local payload_archive="$objdir/libswiftFoundationPayload.a"
    libtool -static -o "$payload_archive" \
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
        "$objdir/EdenFoundationCharacterSetErrorP7.o" \
        "$objdir/EdenFoundationIndexSetP7.o" \
        "$objdir/EdenFoundationAsyncWSP8.o" \
        "$objdir/EdenFoundationCotEditor1P8.o" \
        "$objdir/EdenFoundationCotEditor2P8.o" \
        "$objdir/EdenFoundationCotEditor3P8.o" \
        "$objdir/EdenFoundationCotEditor4P8.o" \
        "$objdir/EdenFoundationCotEditor5P8.o" \
        "$objdir/EdenFoundationCotEditor6P8.o"

    relink_foundation_framework "$arch" "$slice_arch" "$sysroot" "$objdir" "$payload_archive" "$cc_extra"

    local eden_fdn_fw="$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -f "$eden_fdn_fw" ] || { echo "FAIL: missing $eden_fdn_fw" >&2; exit 1; }
    verify_dylib "$eden_fdn_fw" "$slice_arch" "/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    if otool -L "$eden_fdn_fw" | tail -n +2 | grep -qE "libswiftFoundation\.dylib|libswiftDispatch\.dylib"; then
        echo "FAIL: [$arch] circular dependency in Foundation.framework:" >&2
        otool -L "$eden_fdn_fw" >&2
        exit 1
    fi

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftFoundation.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$eden_fdn_fw" \
        "$objdir/foundation_force_load.o" \
        -lSystem \
        -o "$objdir/libswiftFoundation.dylib"
    rewrite_swift_deps "$objdir/libswiftFoundation.dylib"
    verify_dylib "$objdir/libswiftFoundation.dylib" "$slice_arch" "/usr/lib/swift/libswiftFoundation.dylib"

    # ------------------------------------------------------------------
    # 5. libswiftCoreFoundation.dylib (_CFObject + CGFloat + CoreFoundation re-export)
    # ------------------------------------------------------------------
    local cf_fw="$sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    [ -f "$cf_fw" ] || { echo "FAIL: missing $cf_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/CoreFoundation/cf_force_load.c" -o "$objdir/cf_force_load.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name CoreFoundation -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/CoreFoundation/CoreFoundation.swift" -o "$objdir/CoreFoundation.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name CoreGraphics \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/CoreFoundation/CGFloat.swift" -o "$objdir/CGFloat.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftCoreFoundation.dylib \
        -current_version 120.100.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$cf_fw" \
        "$objdir/CoreFoundation.o" "$objdir/CGFloat.o" "$objdir/cf_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        -lobjc -lSystem \
        -o "$objdir/libswiftCoreFoundation.dylib"
    rewrite_swift_deps "$objdir/libswiftCoreFoundation.dylib"
    verify_dylib "$objdir/libswiftCoreFoundation.dylib" "$slice_arch" "/usr/lib/swift/libswiftCoreFoundation.dylib"

    # ------------------------------------------------------------------
    # 6. libswiftIOKit.dylib (kIOReturn* constants + IOKit re-export)
    # ------------------------------------------------------------------
    local iokit_fw="$sysroot/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit"
    [ -f "$iokit_fw" ] || { echo "FAIL: missing $iokit_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/IOKit/iokit_force_load.c" -o "$objdir/iokit_force_load.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name IOKit -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/IOKit/IOKit.swift" -o "$objdir/IOKit.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftIOKit.dylib \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$iokit_fw" \
        "$objdir/IOKit.o" "$objdir/iokit_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftCoreFoundation.dylib" \
        -lSystem \
        -o "$objdir/libswiftIOKit.dylib"
    rewrite_swift_deps "$objdir/libswiftIOKit.dylib"
    verify_dylib "$objdir/libswiftIOKit.dylib" "$slice_arch" "/usr/lib/swift/libswiftIOKit.dylib"

    # ------------------------------------------------------------------
    # 7. libswiftQuartzCore.dylib (CATransform3D / CACornerRadii / CAFrameRateRange + QuartzCore re-export)
    # ------------------------------------------------------------------
    local qc_fw="$sysroot/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"
    [ -f "$qc_fw" ] || { echo "FAIL: missing $qc_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/QuartzCore/qc_force_load.c" -o "$objdir/qc_force_load.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -fno-objc-arc -c "$SRC_DIR/QuartzCore/qc_nsvalue.m" -o "$objdir/qc_nsvalue.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name QuartzCore -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/QuartzCore/QuartzCore.swift" -o "$objdir/QuartzCore.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftQuartzCore.dylib \
        -current_version 5.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$qc_fw" \
        "$objdir/QuartzCore.o" "$objdir/qc_force_load.o" "$objdir/qc_nsvalue.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        "$objdir/libswiftCoreFoundation.dylib" \
        "$objdir/libswiftCoreGraphics.dylib" \
        "$objdir/libswiftFoundation.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/libswiftQuartzCore.dylib"
    rewrite_swift_deps "$objdir/libswiftQuartzCore.dylib"
    verify_dylib "$objdir/libswiftQuartzCore.dylib" "$slice_arch" "/usr/lib/swift/libswiftQuartzCore.dylib"

    # ------------------------------------------------------------------
    # 8. libswiftXPC.dylib (XPC_TYPE_* / XPC_BOOL_* / XPC_ERROR_* + libSystem.B.dylib)
    # ------------------------------------------------------------------
    local sys_lib="$sysroot/usr/lib/libSystem.B.dylib"
    [ -f "$sys_lib" ] || { echo "FAIL: missing $sys_lib" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/XPC/xpc_shims.c" -o "$objdir/xpc_shims.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name XPC -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/XPC/XPC.swift" -o "$objdir/XPC.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftXPC.dylib \
        -current_version 105.0.14 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$objdir/XPC.o" "$objdir/xpc_shims.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        "$objdir/libswiftDispatch.dylib" \
        "$sys_lib" -lobjc \
        -o "$objdir/libswiftXPC.dylib"
    rewrite_swift_deps "$objdir/libswiftXPC.dylib"
    verify_dylib "$objdir/libswiftXPC.dylib" "$slice_arch" "/usr/lib/swift/libswiftXPC.dylib"

    # ------------------------------------------------------------------
    # 9. libswiftUniformTypeIdentifiers.dylib (UTType / UTTagClass + UniformTypeIdentifiers re-export)
    # ------------------------------------------------------------------
    local ut_fw="$sysroot/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers"
    [ -f "$ut_fw" ] || { echo "FAIL: missing $ut_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/UniformTypeIdentifiers/ut_force_load.c" -o "$objdir/ut_force_load.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name UniformTypeIdentifiers -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/UniformTypeIdentifiers/UniformTypeIdentifiers.swift" -o "$objdir/UniformTypeIdentifiers.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftUniformTypeIdentifiers.dylib \
        -current_version 876.2.200 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$ut_fw" \
        "$objdir/UniformTypeIdentifiers.o" "$objdir/ut_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        "$objdir/libswiftFoundation.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/libswiftUniformTypeIdentifiers.dylib"
    rewrite_swift_deps "$objdir/libswiftUniformTypeIdentifiers.dylib"
    verify_dylib "$objdir/libswiftUniformTypeIdentifiers.dylib" "$slice_arch" "/usr/lib/swift/libswiftUniformTypeIdentifiers.dylib"

    # ------------------------------------------------------------------
    # 10. libswiftMetal.dylib (Metal Swift overlay extensions + Metal re-export)
    # ------------------------------------------------------------------
    local metal_fw="$sysroot/System/Library/Frameworks/Metal.framework/Versions/A/Metal"
    [ -f "$metal_fw" ] || { echo "FAIL: missing $metal_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/Metal/metal_force_load.c" -o "$objdir/metal_force_load.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Metal -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/Metal/Metal.swift" -o "$objdir/Metal.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftMetal.dylib \
        -current_version 370.63.1 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$metal_fw" \
        "$objdir/Metal.o" "$objdir/metal_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        "$objdir/libswiftFoundation.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/libswiftMetal.dylib"
    rewrite_swift_deps "$objdir/libswiftMetal.dylib"
    verify_dylib "$objdir/libswiftMetal.dylib" "$slice_arch" "/usr/lib/swift/libswiftMetal.dylib"

    # ------------------------------------------------------------------
    # 11. libswiftAppKit.dylib (AppKit Swift overlay + AppKit.framework re-export)
    # ------------------------------------------------------------------
    local appkit_fw="$sysroot/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$appkit_fw" ] || { echo "FAIL: missing $appkit_fw" >&2; exit 1; }
    local dts_fw="$sysroot/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/DeveloperToolsSupport"
    local appkit_coteditor2_src="$SRC_DIR/AppKit/EdenAppKitCotEditor2P8.swift"
    local appkit_has_coteditor2=0

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/AppKit/appkit_force_load.c" -o "$objdir/appkit_force_load.o"

    if [ -f "$dts_fw" ] && [ -f "$appkit_coteditor2_src" ]; then
        appkit_has_coteditor2=1
        "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -whole-module-optimization -parse-as-library -enable-library-evolution \
            -module-name AppKit -import-underlying-module \
            -target "$target" -sdk "$SDK" $swift_extra \
            -emit-object -o "$objdir/AppKit.o" \
            "$SRC_DIR/AppKit/AppKit.swift" \
            "$appkit_coteditor2_src"

        clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
            -install_name /usr/lib/swift/libswiftAppKit.dylib \
            -current_version 2685.10.108 -compatibility_version 1.0.0 \
            -Wl,-adhoc_codesign \
            -Wl,-reexport_library,"$appkit_fw" \
            "$objdir/AppKit.o" "$objdir/appkit_force_load.o" \
            "$swift_sys/libswiftCore.dylib" \
            "$objdir/libswiftObjectiveC.dylib" \
            "$objdir/libswiftCoreFoundation.dylib" \
            "$objdir/libswiftCoreGraphics.dylib" \
            "$objdir/libswiftFoundation.dylib" \
            "$eden_fdn_fw" \
            "$dts_fw" \
            -lobjc -lSystem \
            -o "$objdir/libswiftAppKit.dylib"
    else
        "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
            -module-name AppKit -import-underlying-module \
            -target "$target" -sdk "$SDK" $swift_extra \
            -c "$SRC_DIR/AppKit/AppKit.swift" -o "$objdir/AppKit.o"

        clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
            -install_name /usr/lib/swift/libswiftAppKit.dylib \
            -current_version 2685.10.108 -compatibility_version 1.0.0 \
            -Wl,-adhoc_codesign \
            -Wl,-reexport_library,"$appkit_fw" \
            "$objdir/AppKit.o" "$objdir/appkit_force_load.o" \
            "$swift_sys/libswiftCore.dylib" \
            "$objdir/libswiftObjectiveC.dylib" \
            "$objdir/libswiftCoreFoundation.dylib" \
            "$objdir/libswiftCoreGraphics.dylib" \
            "$objdir/libswiftFoundation.dylib" \
            "$eden_fdn_fw" \
            -lobjc -lSystem \
            -o "$objdir/libswiftAppKit.dylib"
    fi
    rewrite_swift_deps "$objdir/libswiftAppKit.dylib"
    verify_dylib "$objdir/libswiftAppKit.dylib" "$slice_arch" "/usr/lib/swift/libswiftAppKit.dylib"

    # ------------------------------------------------------------------
    # 12. libswiftCoreMedia.dylib (CMTime Swift overlay + CoreMedia.framework re-export)
    # ------------------------------------------------------------------
    local cm_fw="$sysroot/System/Library/Frameworks/CoreMedia.framework/Versions/A/CoreMedia"
    [ -f "$cm_fw" ] || { echo "FAIL: missing $cm_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/CoreMedia/coremedia_force_load.c" -o "$objdir/coremedia_force_load.o"

    mkdir -p "$objdir/CoreMedia.swiftmodule"
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name CoreMedia -import-underlying-module \
        -emit-module \
        -emit-module-path "$objdir/CoreMedia.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
        -emit-module-interface-path "$objdir/CoreMedia.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/CoreMedia/CoreMedia.swift" -o "$objdir/CoreMedia.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftCoreMedia.dylib \
        -current_version 3255.79.5 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$cm_fw" \
        "$objdir/CoreMedia.o" "$objdir/coremedia_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$objdir/libswiftCoreFoundation.dylib" \
        -lSystem \
        -o "$objdir/libswiftCoreMedia.dylib"
    rewrite_swift_deps "$objdir/libswiftCoreMedia.dylib"
    verify_dylib "$objdir/libswiftCoreMedia.dylib" "$slice_arch" "/usr/lib/swift/libswiftCoreMedia.dylib"

    # ------------------------------------------------------------------
    # 13. libswiftAVFoundation.dylib (AVAsyncProperty overlay + AVFoundation.framework re-export)
    # ------------------------------------------------------------------
    local avf_fw="$sysroot/System/Library/Frameworks/AVFoundation.framework/Versions/A/AVFoundation"
    [ -f "$avf_fw" ] || { echo "FAIL: missing $avf_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/AVFoundation/avfoundation_force_load.c" -o "$objdir/avfoundation_force_load.o"

    mkdir -p "$objdir/AVFoundation.swiftmodule"
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name AVFoundation -import-underlying-module \
        -emit-module \
        -emit-module-path "$objdir/AVFoundation.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
        -emit-module-interface-path "$objdir/AVFoundation.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/AVFoundation/AVFoundation.swift" -o "$objdir/AVFoundation.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftAVFoundation.dylib \
        -current_version 2360.79.5 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$avf_fw" \
        "$objdir/AVFoundation.o" "$objdir/avfoundation_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswift_Concurrency.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        "$objdir/libswiftCoreFoundation.dylib" \
        "$objdir/libswiftCoreGraphics.dylib" \
        "$objdir/libswiftCoreMedia.dylib" \
        "$objdir/libswiftFoundation.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/libswiftAVFoundation.dylib"
    rewrite_swift_deps "$objdir/libswiftAVFoundation.dylib"
    verify_dylib "$objdir/libswiftAVFoundation.dylib" "$slice_arch" "/usr/lib/swift/libswiftAVFoundation.dylib"

    # ------------------------------------------------------------------
    # 14. libswiftWebKit.dylib (WKWebView JS overlay + WebKit.framework re-export)
    # ------------------------------------------------------------------
    local wk_fw="$sysroot/System/Library/Frameworks/WebKit.framework/Versions/A/WebKit"
    [ -f "$wk_fw" ] || { echo "FAIL: missing $wk_fw" >&2; exit 1; }

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/WebKit/webkit_force_load.c" -o "$objdir/webkit_force_load.o"

    mkdir -p "$objdir/WebKit.swiftmodule"
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name WebKit -import-underlying-module \
        -emit-module \
        -emit-module-path "$objdir/WebKit.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
        -emit-module-interface-path "$objdir/WebKit.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/WebKit/WebKit.swift" -o "$objdir/WebKit.o"

    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /usr/lib/swift/libswiftWebKit.dylib \
        -current_version 622.1.22 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        -Wl,-reexport_library,"$wk_fw" \
        "$objdir/WebKit.o" "$objdir/webkit_force_load.o" \
        "$swift_sys/libswiftCore.dylib" \
        "$swift_sys/libswift_Concurrency.dylib" \
        "$objdir/libswiftObjectiveC.dylib" \
        "$objdir/libswiftFoundation.dylib" \
        "$eden_fdn_fw" \
        -lobjc -lSystem \
        -o "$objdir/libswiftWebKit.dylib"
    rewrite_swift_deps "$objdir/libswiftWebKit.dylib"
    verify_dylib "$objdir/libswiftWebKit.dylib" "$slice_arch" "/usr/lib/swift/libswiftWebKit.dylib"

    # Stage all 18 overlays into target sysroot under buildlock on all arches
    echo "==> [build-swift-overlays][$arch] Staging 18 overlay dylibs into $swift_sys"
    acquire_lock
    trap release_lock EXIT
    for dylib_name in \
        libswiftDarwin.dylib \
        libswift_DarwinFoundation1.dylib \
        libswiftos.dylib \
        libswiftSynchronization.dylib \
        libswiftObjectiveC.dylib \
        libswiftCoreGraphics.dylib \
        libswiftDispatch.dylib \
        libswiftFoundation.dylib \
        libswiftCoreFoundation.dylib \
        libswiftIOKit.dylib \
        libswiftQuartzCore.dylib \
        libswiftXPC.dylib \
        libswiftUniformTypeIdentifiers.dylib \
        libswiftMetal.dylib \
        libswiftAppKit.dylib \
        libswiftCoreMedia.dylib \
        libswiftAVFoundation.dylib \
        libswiftWebKit.dylib
    do
        cp -f "$objdir/$dylib_name" "$swift_sys/$dylib_name"
    done
    mkdir -p "$swift_sys/CoreMedia.swiftmodule" "$swift_sys/AVFoundation.swiftmodule" "$swift_sys/WebKit.swiftmodule"
    cp -f "$objdir/CoreMedia.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
        "$swift_sys/CoreMedia.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/CoreMedia.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        "$swift_sys/CoreMedia.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    cp -f "$objdir/AVFoundation.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
        "$swift_sys/AVFoundation.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/AVFoundation.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        "$swift_sys/AVFoundation.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    cp -f "$objdir/WebKit.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
        "$swift_sys/WebKit.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/WebKit.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        "$swift_sys/WebKit.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    release_lock
    trap - EXIT

    # Verify required symbols are exported
    echo "==> [build-swift-overlays][$arch] Verifying exported symbols"
    local missing=0
    for sym in \
        '_$s6Darwin10MAP_FAILEDSvSgvg' \
        '_$s6Darwin14POSIXErrorCodeOMn' \
        '_$s6Darwin5errnos5Int32Vvg' \
        '_$s6Darwin10TIOCGWINSZSuvg' \
        '_$s6Darwin6stderrSpySo7__sFILEVGvg' \
        '_$s6Darwin6stdoutSpySo7__sFILEVGvg' \
        '_$s6Darwin7SIG_IGNyys5Int32VXCvg' \
        '_$s6Darwin7environSpySpys4Int8VGSgGvg' \
        '_$s6Darwin7S_IRGRPs6UInt16Vvg' \
        '_$s6Darwin7S_IROTHs6UInt16Vvg' \
        '_$s6Darwin7S_IRUSRs6UInt16Vvg' \
        '_$s6Darwin7S_IRWXUs6UInt16Vvg' \
        '_$s6Darwin7S_IXGRPs6UInt16Vvg' \
        '_$s6Darwin7S_IXOTHs6UInt16Vvg' \
        '_$s6Darwin7S_IXUSRs6UInt16Vvg' \
        '_$s6Darwin5ioctlys5Int32VAD_SuSvtF' \
        '_$s6Darwin5fcntlys5Int32VAD_ADtF' \
        '_$s6Darwin5fcntlys5Int32VAD_ADSvtF' \
        '_$s6Darwin6openatys5Int32VAD_SPys4Int8VGADs6UInt16VtF' \
        '__swift_FORCE_LOAD_$_swiftDarwin'
    do
        if ! nm -gU "$swift_sys/libswiftDarwin.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftDarwin.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s2os6LoggerVMn' \
        '_$s2os21OSAllocatedUnfairLockVMn' \
        '_$s2os0A4_log_3dso0B04type_ys12StaticStringV_SVSgSo03OS_a1_B0CSo0a1_b1_D2_tas7CVarArg_pdtF' \
        '_$s2os0A4_log_3dso0B0__ySo0a1_B7_type_ta_SVSo03OS_a1_B0Cs12StaticStringVs7CVarArg_pdtF' \
        '__swift_FORCE_LOAD_$_swiftos'
    do
        if ! nm -gU "$swift_sys/libswiftos.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftos.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s10ObjectiveC8ObjCBoolVMn' \
        '_$sSo8NSObjectC10ObjectiveCE2eeoiySbAB_ABtFZ'
    do
        if ! nm -gU "$swift_sys/libswiftObjectiveC.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftObjectiveC.dylib missing $sym" >&2
            missing=1
        fi
    done

    if ! nm -gU "$swift_sys/libswift_DarwinFoundation1.dylib" | grep -qF " __swift_FORCE_LOAD_\$_swift_DarwinFoundation1"; then
        echo "FAIL: [$arch] libswift_DarwinFoundation1.dylib missing force-load marker" >&2
        missing=1
    fi
    if ! otool -L "$swift_sys/libswift_DarwinFoundation1.dylib" | grep -qF "/usr/lib/swift/libswiftDarwin.dylib"; then
        echo "FAIL: [$arch] libswift_DarwinFoundation1.dylib missing libswiftDarwin re-export" >&2
        missing=1
    fi

    for sym in \
        '_$s15Synchronization5MutexVMa' \
        '_$s15Synchronization5MutexVMn' \
        '_$s15Synchronization5_CellVMn' \
        '__swift_FORCE_LOAD_$_swiftSynchronization'
    do
        if ! nm -gU "$swift_sys/libswiftSynchronization.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftSynchronization.dylib missing $sym" >&2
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
        '_$sSo17OS_dispatch_queueC8DispatchE5async5group3qos5flags7executeySo0a1_b1_F0CSg_AC0D3QoSVAC0D13WorkItemFlagsVyyXBtF' \
        '_$s8Dispatch0A4TimeV8distance2toAA0aB8IntervalOAC_tF'
    do
        if ! nm -gU "$swift_sys/libswiftDispatch.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftDispatch.dylib missing $sym" >&2
            missing=1
        fi
    done
    if [ -f "$combine_fw" ]; then
        for sym in \
            '_$sSo17OS_dispatch_queueC7Combine9Scheduler8DispatchMc' \
            '_$sSo17OS_dispatch_queueC8DispatchE16SchedulerOptionsVMa' \
            '_$sSo17OS_dispatch_queueC8DispatchE16SchedulerOptionsVMn' \
            '_$sSo17OS_dispatch_queueC8DispatchE17SchedulerTimeTypeV6StrideV12floatLiteralAGSd_tcfC' \
            '_$sSo17OS_dispatch_queueC8DispatchE17SchedulerTimeTypeV6StrideVMa'
        do
            if ! nm -gU "$swift_sys/libswiftDispatch.dylib" | grep -qF " $sym"; then
                echo "FAIL: [$arch] libswiftDispatch.dylib missing $sym" >&2
                missing=1
            fi
        done
    fi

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
        '_$sSy10FoundationE32localizedCaseInsensitiveContainsySbqd__SyRd__lF' \
        '_$s10Foundation4DataV19base64EncodedString7optionsSSSo27NSDataBase64EncodingOptionsV_tF' \
        '_$sSy10FoundationE20replacingOccurrences2of4with7options5rangeSSqd___qd_0_So22NSStringCompareOptionsVSnySS5IndexVGSgtSyRd__SyRd_0_r0_lF' \
        '_$sSy10FoundationE5range2of7optionsAB6localeSnySS5IndexVGSgqd___So22NSStringCompareOptionsVAiA6LocaleVSgtSyRd__lF' \
        '_$sSy10FoundationE8containsySbqd__SyRd__lF' \
        '_$ss5ErrorP10FoundationE20localizedDescriptionSSvg' \
        '_$s10Foundation10NSNotFoundSivg' \
        '_$s10Foundation12CharacterSetV12charactersInACSSh_tcfC' \
        '_$s10Foundation12CharacterSetV13alphanumericsACvgZ' \
        '_$s10Foundation12CharacterSetV13decimalDigitsACvgZ' \
        '_$s10Foundation12CharacterSetV16lowercaseLettersACvgZ' \
        '_$s10Foundation12CharacterSetV16uppercaseLettersACvgZ' \
        '_$s10Foundation12CharacterSetV10isSuperset2ofSbAC_tF' \
        '_$s10Foundation12CharacterSetV5unionyA2CF' \
        '_$s10Foundation12CharacterSetV8invertedACvg' \
        '_$s10Foundation12CharacterSetV19_bridgeToObjectiveCSo011NSCharacterC0CyF' \
        '_$s10Foundation13CustomNSErrorMp' \
        '_$s10Foundation13CustomNSErrorP11errorDomainSSvgZTq' \
        '_$s10Foundation13CustomNSErrorP9errorCodeSivgTq' \
        '_$s10Foundation13CustomNSErrorP13errorUserInfoSDySSypGvgTq' \
        '_$s10Foundation13CustomNSErrorPs5ErrorTb' \
        '_$s10Foundation18_ErrorCodeProtocolMp' \
        '_$s10Foundation18_ErrorCodeProtocolP01_B4TypeAC_AA21_BridgedStoredNSErrorTn' \
        '_$s10Foundation18_ErrorCodeProtocolPAAE2teoiySbx_s0B0_ptFZ' \
        '_$s10Foundation18_ErrorCodeProtocolPSQTb' \
        '_$s10Foundation21_BridgedStoredNSErrorMp' \
        '_$s4Code10Foundation21_BridgedStoredNSErrorPTl' \
        '_$s10Foundation10CocoaErrorV4CodeVAA01_cD8ProtocolAAMc' \
        '_$s10Foundation10CocoaErrorV03_nsC0So7NSErrorCvg' \
        '_$s10Foundation10CocoaErrorVAA21_BridgedStoredNSErrorAAMc' \
        '_$s10Foundation10POSIXErrorV8_nsErrorSo7NSErrorCvg' \
        '_$s10Foundation10POSIXErrorVAA21_BridgedStoredNSErrorAAMc' \
        '_$s10Foundation8IndexSetV08filteredbC014includeIntegerACSbSiKXE_tKF' \
        '_$s10Foundation8IndexSetV0B0VMa' \
        '_$s10Foundation8IndexSetV0B0VSQAAMc' \
        '_$s10Foundation8IndexSetV10integersInACSnySiG_tcfC' \
        '_$s10Foundation8IndexSetV10integersInACx_tcSXRzSi5BoundRtzlufC' \
        '_$s10Foundation8IndexSetV10intersects10integersInSbSnySiG_tF' \
        '_$s10Foundation8IndexSetV10intersects10integersInSbx_tSXRzSi5BoundRtzlF' \
        '_$s10Foundation8IndexSetV12intersectionyA2CF' \
        '_$s10Foundation8IndexSetV12makeIterators08IndexingE0VyACGyF' \
        '_$s10Foundation8IndexSetV18integerGreaterThanySiSgSiF' \
        '_$s10Foundation8IndexSetV19_bridgeToObjectiveCSo07NSIndexC0CyF' \
        '_$s10Foundation8IndexSetV2eeoiySbAC_ACtFZ' \
        '_$s10Foundation8IndexSetV36_unconditionallyBridgeFromObjectiveCyACSo07NSIndexC0CSgFZ' \
        '_$s10Foundation8IndexSetV4lastSiSgvg' \
        '_$s10Foundation8IndexSetV5count2inSiSnySiG_tF' \
        '_$s10Foundation8IndexSetV5count2inSix_tSXRzSi5BoundRtzlF' \
        '_$s10Foundation8IndexSetV5countSivg' \
        '_$s10Foundation8IndexSetV5firstSiSgvg' \
        '_$s10Foundation8IndexSetV5shift10startingAt2byySi_SitF' \
        '_$s10Foundation8IndexSetV5unionyA2CF' \
        '_$s10Foundation8IndexSetV6insert10integersInySnySiG_tF' \
        '_$s10Foundation8IndexSetV6insert10integersInyx_tSXRzSi5BoundRtzlF' \
        '_$s10Foundation8IndexSetV6insertySb8inserted_Si17memberAfterInserttSiF' \
        '_$s10Foundation8IndexSetV6remove10integersInySNySiG_tF' \
        '_$s10Foundation8IndexSetV6remove10integersInySnySiG_tF' \
        '_$s10Foundation8IndexSetV6removeySiSgSiF' \
        '_$s10Foundation8IndexSetV7integerACSi_tcfC' \
        '_$s10Foundation8IndexSetV7isEmptySbvg' \
        '_$s10Foundation8IndexSetV8contains10integersInSbSnySiG_tF' \
        '_$s10Foundation8IndexSetV8containsySbSiF' \
        '_$s10Foundation8IndexSetV9RangeViewV12makeIterators08IndexingG0VyAEGyF' \
        '_$s10Foundation8IndexSetV9RangeViewVMa' \
        '_$s10Foundation8IndexSetV9RangeViewVMn' \
        '_$s10Foundation8IndexSetV9RangeViewVSKAAMc' \
        '_$s10Foundation8IndexSetV9RangeViewVSTAAMc' \
        '_$s10Foundation8IndexSetV9RangeViewVSlAAMc' \
        '_$s10Foundation8IndexSetV9formUnionyyACF' \
        '_$s10Foundation8IndexSetV9rangeView2ofAC05RangeE0VSnySiG_tF' \
        '_$s10Foundation8IndexSetV9rangeViewAC05RangeE0Vvg' \
        '_$s10Foundation8IndexSetVACycfC' \
        '_$s10Foundation8IndexSetVMa' \
        '_$s10Foundation8IndexSetVMn' \
        '_$s10Foundation8IndexSetVSKAAMc' \
        '_$s10Foundation8IndexSetVSQAAMc' \
        '_$s10Foundation8IndexSetVSTAAMc' \
        '_$s10Foundation8IndexSetVSlAAMc' \
        '_$s10Foundation8IndexSetVs0C7AlgebraAAMc' \
        '_$s8Dispatch0A4DataV10FoundationE6RegionVAD0B8ProtocolADMc' \
        '_$s8Dispatch0A4DataV10FoundationE6RegionVMa' \
        '_$s8Dispatch0A4DataV10FoundationE6RegionVSlADMc' \
        '_$s8Dispatch0A4DataV10FoundationE7regionsSayAcDE6RegionVGvg' \
        '_$sSo12NSURLSessionC10FoundationE4data3for8delegateAC4DataV_So13NSURLResponseCtAC10URLRequestV_So0A12TaskDelegate_pSgtYaKF' \
        '_$sSo12NSURLSessionC10FoundationE4data3for8delegateAC4DataV_So13NSURLResponseCtAC10URLRequestV_So0A12TaskDelegate_pSgtYaKFTu' \
        '_$sSo12NSURLSessionC10FoundationE4data4from8delegateAC4DataV_So13NSURLResponseCtAC3URLV_So0A12TaskDelegate_pSgtYaKF' \
        '_$sSo12NSURLSessionC10FoundationE4data4from8delegateAC4DataV_So13NSURLResponseCtAC3URLV_So0A12TaskDelegate_pSgtYaKFTu' \
        '_$sSo12NSURLSessionC10FoundationE8download4from8delegateAC3URLV_So13NSURLResponseCtAH_So0A12TaskDelegate_pSgtYaKF' \
        '_$sSo12NSURLSessionC10FoundationE8download4from8delegateAC3URLV_So13NSURLResponseCtAH_So0A12TaskDelegate_pSgtYaKFTu' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageO4datayAeC4DataVcAEmFWC' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageO6stringyAESScAEmFWC' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageOMa' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7MessageOMn' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE4send_17completionHandleryAbCE7MessageO_ys5Error_pSgctF' \
        '_$sSo25NSURLSessionWebSocketTaskC10FoundationE7receive17completionHandleryys6ResultOyAbCE7MessageOs5Error_pGc_tF' \
        '_$s10Foundation23LocalizedStringResourceV17BundleDescriptionO4mainyA2EmFWC' \
        '_$s10Foundation23LocalizedStringResourceV6localeAA6LocaleVvs' \
        '_$sSS10FoundationE9localizedSSAA23LocalizedStringResourceV_tcfC' \
        '_$s10Foundation14SortComparatorP7compareySo18NSComparisonResultV8ComparedQz_AHtFTq' \
        '_$s10Foundation17KeyPathComparatorVMn' \
        '_$sSS10FoundationE18StandardComparatorV09localizedB0ACvgZ' \
        '_$sST10FoundationE7compareySo18NSComparisonResultV8ComparedQyd___AFtAA14SortComparatorRd__7ElementQzRsd__lF' \
        '_$s10Foundation15AttributeScopesO0A10AttributesVMn' \
        '_$s10Foundation18AttributeContainerVACycfC' \
        '_$s10Foundation18AttributeContainerV7BuilderV14callAsFunctionyAC5ValueQzF' \
        '_$s10Foundation22AttributeDynamicLookupOMn' \
        '_$s10Foundation16AttributedStringVMa' \
        '_$s10Foundation16AttributedStringV10charactersAC13CharacterViewVvg' \
        '_$s10Foundation16AttributedStringV13CharacterViewVSTAAMc' \
        '_$s10Foundation19AttributedStringKeyP13runBoundariesAA0bC0V012AttributeRunF0OSgvgZTq' \
        '_$s10Foundation19AttributedStringKeyP20inheritedByAddedTextSbvgZTq' \
        '_$s10Foundation19AttributedStringKeyP22invalidationConditionsShyAA0bC0V30AttributeInvalidationConditionVGSgvgZTq' \
        '_$s10Foundation18IntegerFormatStyleVMn' \
        '_$s10Foundation18IntegerFormatStyleVyxGAA0cD0AAMc' \
        '_$s10Foundation17URLResourceValuesV10isReadableSbSgvg' \
        '_$s10Foundation3URLV20applicationDirectoryACvgZ' \
        '_$s10Foundation12CharacterSetV21punctuationCharactersACvgZ' \
        '_$s10Foundation12CharacterSetVs0C7AlgebraAAMc' \
        '_$s10Foundation19PropertyListEncoderC12outputFormatSo010NSPropertycF0VvsTj' \
        '_$s10Foundation11JSONDecoderC7Combine15TopLevelDecoderAAMc' \
        '_$s10Foundation11JSONEncoderC7Combine15TopLevelEncoderAAMc' \
        '_$s10Foundation15AffineTransformVMa' \
        '_$s10Foundation16RecoverableErrorMp' \
        '_$s10Foundation6LocaleV8LanguageV17maximalIdentifierSSvg' \
        '_$sSo9NSRunLoopC7Combine9Scheduler10FoundationMc' \
        '_$sSo20NSNotificationCenterC10FoundationE13notifications5named6objectAbCE13NotificationsCSo0A4Namea_yXlSgtF' \
        '_$sSo20NSNotificationCenterC10FoundationE9PublisherV7CombineAdCMc' \
        '_$sSo8NSObjectC10FoundationE26KeyValueObservingPublisherVy_xq_G7Combine0F0ACMc' \
        '_$sSo20NSNotificationCenterC10FoundationE16MainActorMessageMp' \
        '_$sSo20NSNotificationCenterC10FoundationE16ObservationTokenVMa' \
        '_$sSo13NSFileManagerC10FoundationE32UbiquityIdentityDidChangeMessageVMa' \
        '_$s10Foundation20ByteCountFormatStyleVMa' \
        '_$s10Foundation15ListFormatStyleVMn' \
        '_$s10Foundation3URLV11FormatStyleVMa' \
        '_$s10Foundation4DateV11FormatStyleVMa' \
        '_$sSz10FoundationE9formattedSSyF' \
        '_$s10Foundation24FloatingPointFormatStyleVMn' \
        '_$s10Foundation26FloatingPointParseStrategyVMn' \
        '_$sSo9NSDecimala10FoundationE11FormatStyleV8CurrencyVMa' \
        '_$ss8DurationV10FoundationE15TimeFormatStyleVMa' \
        '_$ss8DurationV10FoundationE16UnitsFormatStyleVMa'
    do
        if ! nm -gU "$eden_fdn_fw" | grep -qF " $sym"; then
            echo "FAIL: [$arch] Foundation.framework missing $sym" >&2
            missing=1
        fi
    done
    if ! nm -gU "$swift_sys/libswiftFoundation.dylib" | grep -qF " __swift_FORCE_LOAD_\$_swiftFoundation"; then
        echo "FAIL: [$arch] libswiftFoundation.dylib missing force-load marker" >&2
        missing=1
    fi
    if ! otool -l "$swift_sys/libswiftFoundation.dylib" | awk '/cmd LC_REEXPORT_DYLIB/{f=1} f && /name \/System\/Library\/Frameworks\/Foundation\.framework\/Versions\/C\/Foundation/{found=1; exit} END{exit !found}'; then
        echo "FAIL: [$arch] libswiftFoundation.dylib missing LC_REEXPORT_DYLIB to Foundation.framework" >&2
        missing=1
    fi

    for sym in \
        '_$s14CoreFoundation9_CFObjectMp' \
        '_$s14CoreFoundation9_CFObjectPAAE2eeoiySbx_xtFZ' \
        '_$s12CoreGraphics7CGFloatVMn' \
        '_$s12CoreGraphics7CGFloatVMa' \
        '__swift_FORCE_LOAD_$_swiftCoreFoundation'
    do
        if ! nm -gU "$swift_sys/libswiftCoreFoundation.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftCoreFoundation.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s5IOKit13kIOReturnBusys5Int32Vvg' \
        '_$s5IOKit14kIOReturnErrors5Int32Vvg' \
        '_$s5IOKit17kIOReturnNotFounds5Int32Vvg' \
        '__swift_FORCE_LOAD_$_swiftIOKit'
    do
        if ! nm -gU "$swift_sys/libswiftIOKit.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftIOKit.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$sSo13CATransform3DV10QuartzCoreE19_bridgeToObjectiveCSo7NSValueCyF' \
        '_$sSo16CAFrameRateRangeV10QuartzCoreE2eeoiySbAB_ABtFZ' \
        '_$sSo16CAFrameRateRangeV10QuartzCoreE7minimum7maximum9preferredABSf_S2fSgtcfC' \
        '__swift_FORCE_LOAD_$_swiftQuartzCore'
    do
        if ! nm -gU "$swift_sys/libswiftQuartzCore.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftQuartzCore.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s3XPC0A16_TYPE_DICTIONARYs13OpaquePointerVvg' \
        '_$s3XPC0A10_TYPE_BOOLs13OpaquePointerVvg' \
        '_$s3XPC0A10_BOOL_TRUESo13OS_xpc_object_pvg' \
        '_$s3XPC0A11_BOOL_FALSESo13OS_xpc_object_pvg' \
        '__swift_FORCE_LOAD_$_swiftXPC'
    do
        if ! nm -gU "$swift_sys/libswiftXPC.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftXPC.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s22UniformTypeIdentifiers6UTTypeVMa' \
        '_$s22UniformTypeIdentifiers6UTTypeVMn' \
        '_$s22UniformTypeIdentifiers6UTTypeV9plainTextACvgZ' \
        '_$s22UniformTypeIdentifiers6UTTypeV10identifierSSvg' \
        '_$s22UniformTypeIdentifiers6UTTypeV8conforms2toSbAC_tF' \
        '_$s22UniformTypeIdentifiers6UTTypeV17filenameExtension12conformingToACSgSS_ACtcfC' \
        '_$s22UniformTypeIdentifiers6UTTypeV04mimeB012conformingToACSgSS_ACtcfC' \
        '__swift_FORCE_LOAD_$_swiftUniformTypeIdentifiers'
    do
        if ! nm -gU "$swift_sys/libswiftUniformTypeIdentifiers.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftUniformTypeIdentifiers.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s5Metal15MTLLogContainerVMa' \
        '_$sSo23MTLRenderCommandEncoderP5MetalE12setViewportsyySaySo11MTLViewportaGF' \
        '_$sSo21MTLBlitCommandEncoderP5MetalE4fill6buffer5range5valueySo9MTLBuffer_p_SnySiGs5UInt8VtF' \
        '__swift_FORCE_LOAD_$_swiftMetal'
    do
        if ! nm -gU "$swift_sys/libswiftMetal.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftMetal.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s6AppKit17NSApplicationMainys5Int32VAD_SpySpys4Int8VGSgGtF' \
        '_$sSo7NSColorC6AppKitE16_colorLiteralRed5green4blue5alphaABSf_S3ftcfC' \
        '_$sSo7NSImageC6AppKitE24imageLiteralResourceNameABSS_tcfC' \
        '__swift_FORCE_LOAD_$_swiftAppKit'
    do
        if ! nm -gU "$swift_sys/libswiftAppKit.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftAppKit.dylib missing $sym" >&2
            missing=1
        fi
    done
    if [ "$appkit_has_coteditor2" -eq 1 ]; then
        for sym in \
            '_$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesVMn' \
            '_$sSo7NSColorC6AppKitE8resourceAB21DeveloperToolsSupport13ColorResourceV_tcfC' \
            '_$sSo7NSImageC6AppKitE8resourceAB21DeveloperToolsSupport13ImageResourceV_tcfC'
        do
            if ! nm -gU "$swift_sys/libswiftAppKit.dylib" | grep -qF " $sym"; then
                echo "FAIL: [$arch] libswiftAppKit.dylib missing $sym" >&2
                missing=1
            fi
        done
    fi

    for sym in \
        '_$sSo6CMTimea9CoreMediaE5value9timescaleABs5Int64V_s5Int32VtcfC' \
        '_$sSo6CMTimea9CoreMediaE7seconds18preferredTimescaleABSd_s5Int32VtcfC' \
        '_$sSo6CMTimea9CoreMediaE2leoiySbAB_ABtFZ' \
        '_$sSo6CMTimea9CoreMediaE7secondsSdvg' \
        '__swift_FORCE_LOAD_$_swiftCoreMedia'
    do
        if ! nm -gU "$swift_sys/libswiftCoreMedia.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftCoreMedia.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$s12AVFoundation15AVAsyncPropertyC6StatusO11descriptionSSvg' \
        '_$s12AVFoundation15AVAsyncPropertyC6StatusOMn' \
        '_$s12AVFoundation15AVAsyncPropertyCMn' \
        '_$s12AVFoundation18AVAnyAsyncPropertyC11descriptionSSvgTj' \
        '_$s12AVFoundation22AVPartialAsyncPropertyCAASo7AVAssetCRbzlE8durationAA07AVAsyncD0CyxSo6CMTimeaGvgZ' \
        '_$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE6status2ofAC15AVAsyncPropertyC6StatusOyxqd___GAGyxqd__G_tlF' \
        '_$s12AVFoundation22AVPartialAsyncPropertyCAASo12AVAssetTrackCRbzlE11naturalSizeAA07AVAsyncD0CyxSo6CGSizeVGvgZ' \
        '_$s12AVFoundation22AVPartialAsyncPropertyCAASo12AVAssetTrackCRbzlE18preferredTransformAA07AVAsyncD0CyxSo08CGAffineH0VGvgZ' \
        '_$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load_9isolationqd__AC15AVAsyncPropertyCyxqd__G_ScA_pSgYitYaKlF' \
        '_$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load_9isolationqd__AC15AVAsyncPropertyCyxqd__G_ScA_pSgYitYaKlFTu' \
        '_$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load___9isolationqd___qd_0_qd_1_qd_1_QptAC15AVAsyncPropertyCyxqd__G_AGyxqd_0_GAGyxqd_1_Gqd_1_QpScA_pSgYitYaKRvd_1_r1_lF' \
        '_$sSo29AVAsynchronousKeyValueLoadingP12AVFoundationE4load___9isolationqd___qd_0_qd_1_qd_1_QptAC15AVAsyncPropertyCyxqd__G_AGyxqd_0_GAGyxqd_1_Gqd_1_QpScA_pSgYitYaKRvd_1_r1_lFTu' \
        '__swift_FORCE_LOAD_$_swiftAVFoundation'
    do
        if ! nm -gU "$swift_sys/libswiftAVFoundation.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftAVFoundation.dylib missing $sym" >&2
            missing=1
        fi
    done

    for sym in \
        '_$sSo9WKWebViewC6WebKitE18evaluateJavaScript_2in12contentWorldypSgSS_So11WKFrameInfoCSgSo09WKContentJ0CtYaKF' \
        '_$sSo9WKWebViewC6WebKitE18evaluateJavaScript_2in12contentWorldypSgSS_So11WKFrameInfoCSgSo09WKContentJ0CtYaKFTu' \
        '_$sSo9WKWebViewC6WebKitE18evaluateJavaScript_2inAE17completionHandlerySS_So11WKFrameInfoCSgSo14WKContentWorldCys6ResultOyyps5Error_pGcSgtF' \
        '_$sSo9WKWebViewC6WebKitE19callAsyncJavaScript_9arguments2in12contentWorldypSgSS_SDySSypGSo11WKFrameInfoCSgSo09WKContentL0CtYaKF' \
        '_$sSo9WKWebViewC6WebKitE19callAsyncJavaScript_9arguments2in12contentWorldypSgSS_SDySSypGSo11WKFrameInfoCSgSo09WKContentL0CtYaKFTu' \
        '_$sSo9WKWebViewC6WebKitE19callAsyncJavaScript_9arguments2inAF17completionHandlerySS_SDySSypGSo11WKFrameInfoCSgSo14WKContentWorldCys6ResultOyyps5Error_pGcSgtF' \
        '__swift_FORCE_LOAD_$_swiftWebKit'
    do
        if ! nm -gU "$swift_sys/libswiftWebKit.dylib" | grep -qF " $sym"; then
            echo "FAIL: [$arch] libswiftWebKit.dylib missing $sym" >&2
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
