#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# build-swift-foundation-overlay.sh: Reproducible dual-arch (arm64 + amd64) builder/stager for
# EdenOS libswiftFoundation.dylib + FoundationEssentials.swiftmodule/.swiftinterface
# built directly from swift-foundation + in-tree Libraries/SwiftOverlays/Foundation/ bridges.
#
# Usage:
#   tools/build-swift-foundation-overlay.sh [--arch arm64|amd64|both] [--relink-only]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

ARCH_MODE="both"
RELINK_ONLY=0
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
        --relink-only)
            RELINK_ONLY=1
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--relink-only]"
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
ALIAS_LIST="$SRC_DIR/swift-foundation-aliases.txt"
SWIFT_SRC="$BUILD/swift-src"

# Every source file referenced below must be tracked by git so a clean clone
# can build the Foundation overlay without untracked files from a dev tree.
if git -C "$ROOT" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    for _src_ref in $(grep -o '\$SRC_DIR/[A-Za-z0-9_./-][A-Za-z0-9_./-]*' \
            "$ROOT/tools/build-swift-foundation-overlay.sh" | \
            sed 's|^\$SRC_DIR/||' | sort -u); do
        if ! git -C "$ROOT" ls-files -- "Libraries/SwiftOverlays/Foundation/$_src_ref" | grep -q .; then
            echo "FAIL: source referenced by build-swift-foundation-overlay.sh is not tracked by git: Libraries/SwiftOverlays/Foundation/$_src_ref" >&2
            exit 1
        fi
    done
fi

SWIFT_FOUNDATION_TAG="${EDEN_SWIFT_FOUNDATION_TAG:-swift-6.2-RELEASE}"
SWIFT_FOUNDATION_COMMIT="${EDEN_SWIFT_FOUNDATION_COMMIT:-a1c611f6ecc0164b5a489f23013e5c637e9e5cd1}"
SWIFT_FOUNDATION_URL="${EDEN_SWIFT_FOUNDATION_URL:-https://github.com/swiftlang/swift-foundation.git}"

if [ -n "${EDEN_SWIFT_FOUNDATION_SRC:-}" ] && [ -d "${EDEN_SWIFT_FOUNDATION_SRC}/Sources/FoundationEssentials" ]; then
    SF_ROOT="$EDEN_SWIFT_FOUNDATION_SRC"
elif [ -d "$SWIFT_SRC/swift-foundation/Sources/FoundationEssentials" ]; then
    SF_ROOT="$SWIFT_SRC/swift-foundation"
elif [ -d "$ROOT/Libraries/swift-foundation/Sources/FoundationEssentials" ]; then
    SF_ROOT="$ROOT/Libraries/swift-foundation"
else
    SF_ROOT="$SWIFT_SRC/swift-foundation"
    if [ "${EDEN_OFFLINE:-0}" = "1" ]; then
        echo "FAIL: missing $SF_ROOT/Sources/FoundationEssentials (EDEN_OFFLINE=1)" >&2
        exit 1
    fi
    command -v git >/dev/null 2>&1 || { echo "FAIL: git not found to clone swift-foundation" >&2; exit 1; }
    mkdir -p "$SWIFT_SRC"
    echo "==> [build-swift-foundation-overlay] Cloning swift-foundation ($SWIFT_FOUNDATION_TAG) into $SF_ROOT"
    git clone --depth 1 --branch "$SWIFT_FOUNDATION_TAG" "$SWIFT_FOUNDATION_URL" "$SF_ROOT"
fi
_fdn_got=$(git -C "$SF_ROOT" rev-parse HEAD 2>/dev/null || true)
if [ "$_fdn_got" != "$SWIFT_FOUNDATION_COMMIT" ]; then
    echo "FAIL: [build-swift-foundation-overlay] swift-foundation commit mismatch at $SF_ROOT: got '${_fdn_got:-none}', expected $SWIFT_FOUNDATION_COMMIT ($SWIFT_FOUNDATION_TAG)" >&2
    exit 1
fi
SF_SRC="$SF_ROOT/Sources"

[ -d "$SF_SRC/FoundationEssentials" ] || { echo "FAIL: missing $SF_SRC/FoundationEssentials" >&2; exit 1; }
[ -f "$ALIAS_LIST" ] || { echo "FAIL: missing $ALIAS_LIST" >&2; exit 1; }
for _req_in_tree in \
    EdenFoundationBridge.swift \
    EdenFoundationBridgeExtra.swift \
    FoundationBridgeObjC.m \
    overlay_markers.c \
    foundation_force_load.c
do
    [ -f "$SRC_DIR/$_req_in_tree" ] || { echo "FAIL: missing in-tree source $SRC_DIR/$_req_in_tree" >&2; exit 1; }
done

acquire_lock() {
    mkdir -p "$(dirname "$LOCK")"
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
    sh "$ROOT/tools/verify-bin.sh" "$verify_arch" "$dylib"
}

generate_fe_rsp() {
    local fe_root="$1"
    local objdir="$2"
    local swift_sys="$3"
    local out_rsp="$4"

    local codable_src="$fe_root/Codable.swift"
    local codable_out="$objdir/Codable_nocombine.swift"
    [ -f "$codable_src" ] || { echo "FAIL: missing $codable_src" >&2; exit 1; }
    sed 's/^#if canImport(Combine)/#if false \/\/ canImport(Combine) disabled for EdenOS/' \
        "$codable_src" > "$codable_out"

    local use_regex_override=0
    if ! nm -gU "$swift_sys/libswift_StringProcessing.dylib" 2>/dev/null | grep -qF '_$s17_StringProcessing21RegexWordBoundaryKindV6simpleACvgZ'; then
        use_regex_override=1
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
    fi

    : > "$out_rsp"
    find "$fe_root" -type f -name '*.swift' | LC_ALL=C sort | while IFS= read -r f; do
        rel="${f#"$fe_root"/}"
        case "$rel" in
            Predicate/*) continue ;;
            AttributedString/Collection\ Stdlib\ Defaults.swift) ;;
            AttributedString/*) continue ;;
            URL/URLTemplate*.swift) continue ;;
            WASILibc+Extensions.swift|WinSDK+Extensions.swift) continue ;;
            Codable.swift)
                printf '"%s"\n' "$codable_out" >> "$out_rsp"
                continue
                ;;
            String/RegexPatternCache.swift)
                if [ "$use_regex_override" -eq 1 ]; then
                    printf '"%s"\n' "$objdir/RegexPatternCache.swift" >> "$out_rsp"
                    continue
                fi
                ;;
        esac
        printf '"%s"\n' "$f" >> "$out_rsp"
    done
    printf '"%s"\n' "$SRC_DIR/EdenFoundationBridge.swift" >> "$out_rsp"
}

ensure_initial_combine_stub() {
    local arch="$1"
    local slice_arch="$2"
    local sysroot="$3"
    local objdir="$4"
    local payload_archive="$5"
    local combine_bin="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Combine"

    if [ -f "$combine_bin" ]; then
        return 0
    fi
    local combine_fw_dir
    combine_fw_dir=$(dirname "$(dirname "$(dirname "$combine_bin")")")
    local combine_mod="$combine_fw_dir/Modules"
    [ -d "$combine_mod/Combine.swiftmodule" ] || {
        echo "FAIL: [$arch] missing Combine module at $combine_mod/Combine.swiftmodule" >&2
        exit 1
    }
    local syms="$objdir/combine_stub_syms.txt"
    local asm="$objdir/combine_stub.s"
    local stub_obj="$objdir/combine_stub.o"
    nm -u "$payload_archive" 2>/dev/null | awk '{print $NF}' | \
        grep -E '^_\$s.*7Combine|^_\$s.*Combine.*Tl' | sort -u > "$syms" || true
    [ -s "$syms" ] || { echo "FAIL: [$arch] no Combine symbols found in $payload_archive for initial link stub" >&2; exit 1; }
    {
        echo ".text"
        printf '.globl __eden_combine_link_stub\n__eden_combine_link_stub:\n\tret\n'
        while IFS= read -r _sym; do
            case "$_sym" in
                _\$s*)
                    printf '.globl %s\n%s:\n\tret\n' "$_sym" "$_sym"
                    ;;
            esac
        done < "$syms"
    } > "$asm"
    echo "==> [build-swift-foundation-overlay][$arch] Creating temporary Combine link stub ($(wc -l < "$syms" | tr -d ' ') symbols) for first Foundation link"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" \
        -c "$asm" -o "$stub_obj"
    mkdir -p "$(dirname "$combine_bin")" "$combine_fw_dir/Versions/A/Resources"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -dynamiclib \
        -install_name /System/Library/Frameworks/Combine.framework/Versions/A/Combine \
        -current_version 1.0.0 -compatibility_version 1.0.0 \
        -Wl,-adhoc_codesign \
        "$stub_obj" \
        -lSystem \
        -o "$combine_bin"
    ln -sfn A "$combine_fw_dir/Versions/Current"
    ln -sfn Versions/Current/Resources "$combine_fw_dir/Resources"
    ln -sfn Versions/Current/Modules "$combine_fw_dir/Modules"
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
        elif [ -d "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" ]; then
            eden_sdkroot=$(CDPATH= cd -P -- "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" && cd ../.. && pwd -P)
        elif [ -d "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/include" ]; then
            eden_sdkroot="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        else
            eden_sdkroot="$BUILD/sdk-edenos-arm64"
        fi
    else
        bmake_arch="x86_64"
        target_triple="x86_64-apple-darwin"
        local base_sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "${EDEN_SDKROOT}/usr/include" ] && [ ! -L "$EDEN_SDKROOT" ]; then
            base_sdk="$EDEN_SDKROOT"
        fi
        if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "${EDEN_SDKROOT}/usr/include" ] && [ ! -L "$EDEN_SDKROOT" ]; then
            eden_sdkroot="$EDEN_SDKROOT"
        elif [ -d "$base_sdk/usr/include" ] && [ ! -L "$base_sdk" ]; then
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
            echo "FAIL: amd64 SDK missing or symlinked at $BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk (refusing to fall back to arm64)" >&2
            exit 1
        fi
    fi
    [ -d "$eden_sdkroot/usr/include" ] || { echo "FAIL: missing EdenOS SDK at $eden_sdkroot" >&2; exit 1; }

    local ninja_dir="$BUILD/ninja-$bmake_arch"
    local cc_wrap="$ninja_dir/tools/cc"
    local cxx_wrap="$ninja_dir/tools/cxx"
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

    local makeobjdirprefix="$ninja_dir/bmake-obj"
    mkdir -p "$makeobjdirprefix"

    local jobs
    jobs=$(sysctl -n hw.ncpu 2>/dev/null || echo 8)

    local host_cc host_cxx
    host_cc=$(eden_find_host_clang)
    host_cxx=$(eden_find_host_clangxx)

    echo "==> [build-swift-foundation-overlay][$arch] Relinking Foundation.framework with Swift Foundation payload"
    acquire_lock
    trap release_lock EXIT
    # Force ld64 to relink: the Swift payload archive is passed via
    # SWIFT_FDN_PAYLOAD rather than a Makefile prerequisite, so an existing
    # framework binary from an earlier base build would look up to date.
    rm -rf "$makeobjdirprefix$ROOT/Frameworks/Foundation/Foundation.framework"
    MAKESYSPATH="$ROOT/BSD/share/mk" \
    MAKEOBJDIRPREFIX="$makeobjdirprefix" \
    CC="$cc_wrap" \
    CXX="$cxx_wrap" \
    TARGET_CLANG="$cc_wrap" \
    "$bmake_bin" -C "$ROOT" -j"$jobs" \
        TARGET_ARCH="$bmake_arch" \
        ROOT_BINARY_DIR="$BUILD" \
        SYSROOT_DIR="$sysroot" \
        EDEN_SDKROOT="$eden_sdkroot" \
        MAKEOBJDIRPREFIX="$makeobjdirprefix" \
        SWIFT_FDN_PAYLOAD="$payload_archive" \
        SWIFT_FDN_ALIAS_LIST="$ALIAS_LIST" \
        REQUIRE_COREAUTOLAYOUT_REEXPORT=yes \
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
    local slice_arch target sysroot objdir cc_extra swift_extra swift_frontend_extra

    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        sysroot="$EDEN_SYSROOT"
    else
        sysroot="$BUILD/sysroot-$arch"
    fi
    objdir="$BUILD/obj-$arch/swift-foundation"

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos15.0"
        cc_extra=""
        if xcrun swiftc -frontend -help-hidden 2>/dev/null | grep -q -- "-disable-objc-msgsend-selector-stubs"; then
            swift_extra="-Xfrontend -disable-objc-msgsend-selector-stubs"
            swift_frontend_extra="-disable-objc-msgsend-selector-stubs"
        else
            swift_extra=""
            swift_frontend_extra=""
        fi
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos15.0"
        cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
        swift_frontend_extra="$swift_extra"
    fi

    local swift_sys="$sysroot/usr/lib/swift"
    local eden_fdn_fw="$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -d "$swift_sys" ] || { echo "FAIL: missing $swift_sys" >&2; exit 1; }
    for _req_swift_lib in \
        libswiftCore.dylib \
        libswiftDarwin.dylib \
        libswift_errno.dylib \
        libswiftos.dylib \
        libswift_StringProcessing.dylib \
        libswiftObjectiveC.dylib
    do
        [ -f "$swift_sys/$_req_swift_lib" ] || { echo "FAIL: [$arch] missing $swift_sys/$_req_swift_lib (run tools/build-swift-overlays.sh --base-only --arch $arch first)" >&2; exit 1; }
    done

    local combine_mod="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Modules"
    if [ "$RELINK_ONLY" -eq 1 ]; then
        local payload_archive="$objdir/libswiftFoundationPayload.a"
        [ -f "$payload_archive" ] || { echo "FAIL: [$arch] missing $payload_archive for --relink-only" >&2; exit 1; }
        [ -f "$objdir/foundation_force_load.o" ] || { echo "FAIL: [$arch] missing $objdir/foundation_force_load.o for --relink-only" >&2; exit 1; }
        relink_foundation_framework "$arch" "$slice_arch" "$sysroot" "$objdir" "$payload_archive" "$cc_extra"
        [ -f "$eden_fdn_fw" ] || { echo "FAIL: missing $eden_fdn_fw after relink" >&2; exit 1; }
        verify_dylib "$eden_fdn_fw" "$slice_arch" "/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
        if otool -L "$eden_fdn_fw" | tail -n +2 | grep -qE "libswiftFoundation\.dylib|libswiftDispatch\.dylib"; then
            echo "FAIL: [$arch] circular dependency in Foundation.framework:" >&2
            otool -L "$eden_fdn_fw" >&2
            exit 1
        fi
        if ! otool -L "$eden_fdn_fw" | grep -q 'Combine.framework/Versions/A/Combine'; then
            echo "FAIL: [$arch] Foundation.framework relink did not link Combine.framework" >&2
            otool -L "$eden_fdn_fw" >&2
            exit 1
        fi
        if ! otool -L "$eden_fdn_fw" | grep -q 'libswift_Concurrency.dylib'; then
            echo "FAIL: [$arch] Foundation.framework relink missing libswift_Concurrency.dylib" >&2
            otool -L "$eden_fdn_fw" >&2
            exit 1
        fi
        if ! otool -l "$eden_fdn_fw" | awk '/cmd LC_REEXPORT_DYLIB/{f=1; next} /cmd /{f=0} f && /name \/System\/Library\/PrivateFrameworks\/CoreAutoLayout\.framework\/Versions\/A\/CoreAutoLayout/{found=1; exit} END{exit !found}'; then
            echo "FAIL: [$arch] Foundation.framework relink missing LC_REEXPORT_DYLIB for CoreAutoLayout.framework" >&2
            otool -l "$eden_fdn_fw" >&2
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
        acquire_lock
        trap release_lock EXIT
        cp -f "$objdir/libswiftFoundation.dylib" "$swift_sys/libswiftFoundation.dylib"
        release_lock
        trap - EXIT
        echo "BUILD-SWIFT-FOUNDATION-RELINK-PASS [$arch]"
        return 0
    fi
    if [ ! -d "$combine_mod/Combine.swiftmodule" ]; then
        echo "FAIL: [$arch] missing Combine module at $combine_mod/Combine.swiftmodule (run tools/build-combine-observation.sh --module-only --arch $arch first)" >&2
        exit 1
    fi

    mkdir -p "$objdir"
    echo "==> [build-swift-foundation-overlay][$arch] Building FoundationEssentials + ObjC bridges ($target)"

    # 1. Build _FoundationCShims + in-tree C/ObjC shims directly into $objdir
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -I"$SF_SRC/_FoundationCShims/include" \
        -c "$SF_SRC/_FoundationCShims/platform_shims.c" -o "$objdir/shim_platform_shims.o"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -I"$SF_SRC/_FoundationCShims/include" \
        -c "$SF_SRC/_FoundationCShims/string_shims.c" -o "$objdir/shim_string_shims.o"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -I"$SF_SRC/_FoundationCShims/include" \
        -c "$SF_SRC/_FoundationCShims/uuid.c" -o "$objdir/shim_uuid.o"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -fno-objc-arc -c "$SRC_DIR/FoundationBridgeObjC.m" -o "$objdir/FoundationBridgeObjC.o"
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/overlay_markers.c" -o "$objdir/overlay_markers.o"

    # 2. Generate fe_files.rsp dynamically from swift-foundation and compile FoundationEssentials.o
    local use_fe_rsp="$objdir/fe_files.rsp"
    generate_fe_rsp "$SF_SRC/FoundationEssentials" "$objdir" "$swift_sys" "$use_fe_rsp"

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

    # 3. Build in-tree P7/P8 ObjC + Swift Foundation bridges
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
        -I "$objdir" \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationCharacterSetErrorP7.swift" -o "$objdir/EdenFoundationCharacterSetErrorP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationIndexSetP7.swift" -o "$objdir/EdenFoundationIndexSetP7.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationAsyncWSP8.swift" -o "$objdir/EdenFoundationAsyncWSP8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_frontend_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor1P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -target "$target" -sdk "$SDK" $swift_frontend_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor2P8.o"

    local combine_mod="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Modules"
    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_frontend_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor3P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_frontend_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor4P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_frontend_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor5P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor5P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -frontend -O -parse-as-library -enable-library-evolution \
        -module-name Foundation -import-underlying-module \
        -I "$objdir" \
        -I "$swift_sys" \
        -I "$combine_mod" \
        -I "$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include" \
        -target "$target" -sdk "$SDK" $swift_frontend_extra \
        -c -primary-file "$SRC_DIR/EdenFoundationCotEditor6P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor1P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor2P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor3P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor4P8.swift" \
        "$SRC_DIR/EdenFoundationCotEditor5P8.swift" \
        "$SRC_DIR/EdenFoundationOverlayP7.swift" \
        -o "$objdir/EdenFoundationCotEditor6P8.o"

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library -enable-library-evolution \
        -module-name EdenFoundationBridgeExtra \
        -target "$target" -sdk "$SDK" $swift_extra \
        -c "$SRC_DIR/EdenFoundationBridgeExtra.swift" -o "$objdir/EdenFoundationBridgeExtra.o"

    # 4. Archive Swift Foundation payload, relink Foundation.framework, and build thin libswiftFoundation.dylib
    clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra \
        -c "$SRC_DIR/foundation_force_load.c" -o "$objdir/foundation_force_load.o"

    local payload_archive="$objdir/libswiftFoundationPayload.a"
    libtool -static -o "$payload_archive" \
        "$objdir/FoundationEssentials.o" \
        "$objdir/EdenFoundationBridgeExtra.o" \
        "$objdir/FoundationBridgeObjC.o" \
        "$objdir/shim_platform_shims.o" \
        "$objdir/shim_string_shims.o" \
        "$objdir/shim_uuid.o" \
        "$objdir/overlay_markers.o" \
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

    ensure_initial_combine_stub "$arch" "$slice_arch" "$sysroot" "$objdir" "$payload_archive"
    relink_foundation_framework "$arch" "$slice_arch" "$sysroot" "$objdir" "$payload_archive" "$cc_extra"

    [ -f "$eden_fdn_fw" ] || { echo "FAIL: missing $eden_fdn_fw after relink" >&2; exit 1; }
    verify_dylib "$eden_fdn_fw" "$slice_arch" "/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    if otool -L "$eden_fdn_fw" | tail -n +2 | grep -qE "libswiftFoundation\.dylib|libswiftDispatch\.dylib"; then
        echo "FAIL: [$arch] circular dependency in Foundation.framework:" >&2
        otool -L "$eden_fdn_fw" >&2
        exit 1
    fi
    if ! otool -l "$eden_fdn_fw" | awk '/cmd LC_REEXPORT_DYLIB/{f=1; next} /cmd /{f=0} f && /name \/System\/Library\/PrivateFrameworks\/CoreAutoLayout\.framework\/Versions\/A\/CoreAutoLayout/{found=1; exit} END{exit !found}'; then
        echo "FAIL: [$arch] Foundation.framework relink missing LC_REEXPORT_DYLIB for CoreAutoLayout.framework" >&2
        otool -l "$eden_fdn_fw" >&2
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
    #    and stage libswiftFoundationPayload.a into the EdenOS SDK so later
    #    Foundation.framework rebuilds (including in CMake or worktrees) find it
    #    even when obj-$arch/swift-foundation is absent.
    local eden_sdk_swift
    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SDKROOT:-}" ]; then
        eden_sdk_swift="$EDEN_SDKROOT/usr/lib/swift"
    else
        eden_sdk_swift="$BUILD/EdenOS-$arch.sdk/usr/lib/swift"
    fi
    echo "==> [build-swift-foundation-overlay][$arch] Staging into $swift_sys"
    acquire_lock
    trap release_lock EXIT
    cp -f "$objdir/libswiftFoundation.dylib" "$swift_sys/libswiftFoundation.dylib"
    mkdir -p "$swift_sys/FoundationEssentials.swiftmodule"
    cp -f "$objdir/FoundationEssentials.swiftmodule" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$objdir/FoundationEssentials.swiftinterface" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    cp -f "$objdir/FoundationEssentials.private.swiftinterface" "$swift_sys/FoundationEssentials.swiftmodule/${slice_arch}-apple-macos.private.swiftinterface"
    mkdir -p "$eden_sdk_swift"
    cp -f "$payload_archive" "$eden_sdk_swift/libswiftFoundationPayload.a"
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
    while read -r _src_sym _alias_sym _rest; do
        case "$_src_sym" in
            ""|\#*) continue ;;
        esac
        if ! nm -gU "$eden_fdn_fw" | grep -qF " $_alias_sym"; then
            echo "FAIL: [$arch] Foundation.framework missing alias $_alias_sym (from $ALIAS_LIST)" >&2
            missing=1
        fi
    done < "$ALIAS_LIST"
    if ! nm -gU "$swift_sys/libswiftFoundation.dylib" | grep -qF " __swift_FORCE_LOAD_\$_swiftFoundation"; then
        echo "FAIL: [$arch] libswiftFoundation.dylib missing force-load marker" >&2
        missing=1
    fi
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
