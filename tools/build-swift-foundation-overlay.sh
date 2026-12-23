#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# build-swift-foundation-overlay.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS libswiftFoundation.dylib + FoundationEssentials.swiftmodule/.swiftinterface
# built directly from in-tree Apache-2.0 swift-foundation + P7/P8 ObjC bridges.
#
# Usage:
#   tools/build-swift-foundation-overlay.sh [--arch arm64|amd64|both]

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

    echo "==> [build-swift-foundation-overlay][$arch] Relinking Foundation.framework with Swift Foundation payload"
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
    local slice_arch target sysroot objdir fdn_dir cc_extra swift_extra

    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        sysroot="$EDEN_SYSROOT"
    else
        sysroot="$BUILD/sysroot-$arch"
    fi
    objdir="$BUILD/obj-swift-foundation-$arch"

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos15.0"
        fdn_dir="$SWIFT_SRC/build-foundation-arm64"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos15.0"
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
    # Also substitute EdenFoundationBridge.swift so CharacterSet.contains(_:) delegates
    # non-whitespace/newline handles to eden_charset_contains_scalar in EdenFoundationBridgeP7ObjC.m.
    # Rewrite any stale absolute swift-src prefix in fe_files.rsp to the current $SWIFT_SRC
    # so a relocated build tree or fresh clone compiles cleanly.
    sed "s|^\"[^\"]*/swift-src/|\"$SWIFT_SRC/|" "$fe_rsp" > "$objdir/fe_files.rsp"
    local use_fe_rsp="$objdir/fe_files.rsp"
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
        sed "s|.*/RegexPatternCache\.swift|$objdir/RegexPatternCache.swift|" "$use_fe_rsp" > "$use_fe_rsp.tmp"
        mv -f "$use_fe_rsp.tmp" "$use_fe_rsp"
    fi
    if [ -f "$SWIFT_SRC/overlay-src/EdenFoundationBridge.swift" ]; then
        cat > "$objdir/EdenFoundationBridge.swift" << 'BRIDGE_EOF'
import Darwin

@_silgen_name("eden_nsstring_from_utf8")
internal func _eden_nsstring_from_utf8(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject

@_silgen_name("eden_nsstring_utf8_bytes")
internal func _eden_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_nsurl_from_file_path")
internal func _eden_nsurl_from_file_path(_ utf8: UnsafePointer<UInt8>, _ len: Int, _ isDir: Int32) -> AnyObject

@_silgen_name("eden_nserror_code")
internal func _eden_nserror_code(_ err: AnyObject) -> Int

@_silgen_name("eden_nserror_domain")
internal func _eden_nserror_domain(_ err: AnyObject) -> AnyObject?

@_silgen_name("eden_charset_contains_scalar")
internal func _eden_charset_contains_scalar(_ handle: Int, _ scalar: UInt32) -> Int32

public struct CharacterSet: Equatable, Hashable, Sendable {
    internal let _kind: Int
    internal init(_kind: Int) { self._kind = _kind }
    public static var whitespaces: CharacterSet { CharacterSet(_kind: 1) }
    public static var newlines: CharacterSet { CharacterSet(_kind: 2) }
    public static var whitespacesAndNewlines: CharacterSet { CharacterSet(_kind: 3) }
    public func contains(_ scalar: Unicode.Scalar) -> Bool {
        let v = scalar.value
        let isWS = (v == 0x20 || v == 0x09 || v == 0x0B || v == 0x0C)
        let isNL = (v == 0x0A || v == 0x0D || v == 0x85 || v == 0x2028 || v == 0x2029)
        switch _kind {
        case 1: return isWS
        case 2: return isNL
        case 3: return isWS || isNL
        default: return _eden_charset_contains_scalar(_kind, v) != 0
        }
    }
}

extension String {
    public func trimmingCharacters(in set: CharacterSet) -> String {
        var scalars = Array(self.unicodeScalars)
        while let first = scalars.first, set.contains(first) { scalars.removeFirst() }
        while let last = scalars.last, set.contains(last) { scalars.removeLast() }
        return String(String.UnicodeScalarView(scalars))
    }
}

public struct _EdenBridgedNSError: Error, CustomStringConvertible {
    public let domain: String
    public let code: Int
    public var description: String { "\(domain)(\(code))" }
}

@_silgen_name("$s10Foundation22_convertNSErrorToErrorys0E0_pSo0C0CSgF")
public func _eden_convertNSErrorToError(_ error: AnyObject?) -> Error {
    guard let err = error else { return _EdenBridgedNSError(domain: "NSCocoaErrorDomain", code: 0) }
    let code = _eden_nserror_code(err)
    var domain = "NSCocoaErrorDomain"
    if let domObj = _eden_nserror_domain(err) {
        var len = 0
        let cstr = _eden_nsstring_utf8_bytes(domObj, &len)
        domain = String(cString: cstr)
    }
    return _EdenBridgedNSError(domain: domain, code: code)
}

extension URL {
    @_silgen_name("$s10Foundation3URLV19_bridgeToObjectiveCSo5NSURLCyF")
    public func _eden_url_bridgeToObjectiveC() -> AnyObject {
        let p = self.path
        return p.utf8.withContiguousStorageIfAvailable { buf in
            _eden_nsurl_from_file_path(buf.baseAddress!, buf.count, self.hasDirectoryPath ? 1 : 0)
        } ?? {
            let bytes = Array(p.utf8)
            return bytes.withUnsafeBufferPointer { buf in
                _eden_nsurl_from_file_path(buf.baseAddress!, buf.count, self.hasDirectoryPath ? 1 : 0)
            }
        }()
    }
}

// String._bridgeToObjectiveC() -> NSString
@_silgen_name("$sSS10FoundationE19_bridgeToObjectiveCSo8NSStringCyF")
public func _eden_string_bridgeToObjectiveC(_ s: String) -> AnyObject {
    let bytes = Array(s.utf8)
    if bytes.isEmpty {
        var zero: UInt8 = 0
        return _eden_nsstring_from_utf8(&zero, 0)
    }
    return bytes.withUnsafeBufferPointer { buf in
        _eden_nsstring_from_utf8(buf.baseAddress!, buf.count)
    }
}

// String._unconditionallyBridgeFromObjectiveC(_ source: NSString?) -> String
@_silgen_name("$sSS10FoundationE36_unconditionallyBridgeFromObjectiveCySSSo8NSStringCSgFZ")
public func _eden_string_unconditionallyBridgeFromObjectiveC(_ source: AnyObject?) -> String {
    guard let obj = source else { return "" }
    var len = 0
    let cstr = _eden_nsstring_utf8_bytes(obj, &len)
    return String(cString: cstr)
}

extension Data {
    @_silgen_name("$s10Foundation4DataV10contentsOf7optionsAcA3URLVh_So20NSDataReadingOptionsVtKcfC")
    public init(_eden_contentsOf url: borrowing URL, options: UInt) throws {
        try self.init(contentsOf: url, options: Data.ReadingOptions(rawValue: options))
    }

    @_silgen_name("$s10Foundation4DataV5write2to7optionsyAA3URLV_So20NSDataWritingOptionsVtKF")
    public func _eden_write(to url: borrowing URL, options: UInt) throws {
        try self.write(to: url, options: Data.WritingOptions(rawValue: options))
    }
}
BRIDGE_EOF
        sed "s|.*/EdenFoundationBridge\.swift|$objdir/EdenFoundationBridge.swift|" "$use_fe_rsp" > "$use_fe_rsp.tmp"
        mv -f "$use_fe_rsp.tmp" "$use_fe_rsp"
    fi

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -whole-module-optimization -parse-as-library -enable-library-evolution \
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

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -Onone -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationOverlayP7.swift" -o "$objdir/EdenFoundationOverlayP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name _EdenFoundationURLDataBridgeP7 \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationURLDataBridgeP7.swift" -o "$objdir/EdenFoundationURLDataBridgeP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationCharacterSetErrorP7.swift" -o "$objdir/EdenFoundationCharacterSetErrorP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationIndexSetP7.swift" -o "$objdir/EdenFoundationIndexSetP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationAsyncWSP8.swift" -o "$objdir/EdenFoundationAsyncWSP8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor1P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor2P8.o"

    local combine_mod="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Modules"
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor3P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor4P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor5P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor5P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor6P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor5P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor6P8.o"

    local fdn_extra_objs=""
    if [ -f "$SWIFT_SRC/overlay-src/EdenFoundationBridgeExtra.swift" ]; then
        "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
            -module-name EdenFoundationBridgeExtra \
            -target "$target" -sdk "$SDK" $swift_extra \
            -c "$SWIFT_SRC/overlay-src/EdenFoundationBridgeExtra.swift" -o "$objdir/EdenFoundationBridgeExtra.o"
        fdn_extra_objs="$objdir/EdenFoundationBridgeExtra.o"
    elif [ -f "$fdn_dir/EdenFoundationBridgeExtra.o" ]; then
        fdn_extra_objs="$fdn_dir/EdenFoundationBridgeExtra.o"
    fi

    # 4. Archive Swift Foundation payload, relink Foundation.framework, and build thin libswiftFoundation.dylib
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/foundation_force_load.c" -o "$objdir/foundation_force_load.o"

    local payload_archive="$objdir/libswiftFoundationPayload.a"
    libtool -static -o "$payload_archive" \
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
        "$objdir/EdenFoundationIndexSetP7.o" \
        "$objdir/EdenFoundationAsyncWSP8.o" \
        "$objdir/EdenFoundationCotEditor1P8.o" \
        "$objdir/EdenFoundationCotEditor2P8.o" \
        "$objdir/EdenFoundationCotEditor3P8.o" \
        "$objdir/EdenFoundationCotEditor4P8.o" \
        "$objdir/EdenFoundationCotEditor5P8.o" \
        "$objdir/EdenFoundationCotEditor6P8.o"

    relink_foundation_framework "$arch" "$slice_arch" "$sysroot" "$objdir" "$payload_archive" "$cc_extra"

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

    # 5. Stage dylib + swiftmodule/swiftinterface into target sysroot under buildlock
    echo "==> [build-swift-foundation-overlay][$arch] Staging into $swift_sys"
    acquire_lock
    trap release_lock EXIT
    cp -f "$objdir/libswiftFoundation.dylib" "$swift_sys/libswiftFoundation.dylib"
    mkdir -p "$swift_sys/FoundationEssentials.swiftmodule"
    cp -f "$objdir/FoundationEssentials.swiftmodule" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/FoundationEssentials.swiftinterface" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    cp -f "$objdir/FoundationEssentials.private.swiftinterface" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.private.swiftinterface"
    release_lock
    trap - EXIT

    # 6. Verify required exported symbols in Foundation.framework + re-export from libswiftFoundation.dylib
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
        '_$sSy10FoundationE32localizedCaseInsensitiveContainsySbqd__SyRd__lF' \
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
    if ! otool -l "$swift_sys/libswiftFoundation.dylib" | awk '/cmd LC_REEXPORT_DYLIB/{f=1} f && /name \/System\/Library\/Frameworks\/Foundation\.framework\/Versions\/C\/Foundation/{found=1; exit} END{exit !found}'; then
        echo "FAIL: [$arch] libswiftFoundation.dylib missing LC_REEXPORT_DYLIB to Foundation.framework" >&2
        missing=1
    fi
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
