#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-eden-swift-sdk.sh — Stages clean, isolated, dual-arch EdenOS Swift SDK trees at:
#   ../build/sdk-edenos-arm64/
#   ../build/sdk-edenos-amd64/
#
# Each SDK tree contains:
#   - SDKSettings.json (valid Swift/clang SDK metadata for EdenOS)
#   - System/Library/Frameworks/{Combine,SwiftUICore,SwiftUI}.framework/
#       (.tbd v4 stubs via tapi stubify, .swiftmodule, .swiftinterface, Headers, modulemaps)
#   - System/Library/PrivateFrameworks/AttributeGraph.framework/
#       (.tbd v4 stub, AttributeGraph.swiftmodule, OpenAttributeGraphShims.swiftmodule, Headers, modulemap)
#   - usr/lib/swift/libswiftObservation.tbd + Observation.swiftmodule/
#   - Forwarding symlinks for base Darwin/Cocoa headers, libraries, and frameworks
#
# Usage:
#   tools/build-eden-swift-sdk.sh [--arch arm64|amd64|both]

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
COORD="${EDEN_COORD_DIR:-$PARENT/coord}"
LOCK="${EDEN_BUILDLOCK:-$COORD/buildlock}"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
TAPI=$(eden_find_tool tapi)

OC_INC="$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
OAG_SRC="$ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
SUICORE_INC="$ROOT/Frameworks/SwiftUICore/EdenSwiftUICore/include"
SPI_SRC="$ROOT/Frameworks/SwiftUICore/OpenSwiftUI/Sources/OpenSwiftUI_SPI"

mkdir -p "$COORD"

BL=0
acquire_lock() {
    local dl=$(( $(date +%s) + 300 ))
    until mkdir "$LOCK" 2>/dev/null; do
        local o
        o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then
            rm -rf "$LOCK"
            continue
        fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: timeout waiting for buildlock $LOCK" >&2; exit 1; }
        sleep 1
    done
    BL=1
    printf 'build-eden-swift-sdk %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}

release_lock() {
    [ "$BL" = 0 ] || { rm -rf "$LOCK"; BL=0; }
}
trap release_lock EXIT INT TERM

check_zero_avx() {
    local bin="$1"
    local label="$2"
    # Disassemble x86_64 and ensure zero AVX/AVX2/FMA vector instructions (ymm/zmm/vfmadd/vfnmadd/vfmsub/vfnmsub/vzeroupper/vbroadcast/vpbroadcast)
    local avx_hits
    avx_hits=$("$(eden_find_tool llvm-objdump || eden_find_tool objdump)" -d --x86-asm-syntax=intel "$bin" 2>/dev/null | \
        grep -E '\b(ymm[0-9]+|zmm[0-9]+|vfmadd|vfnmadd|vfmsub|vfnmsub|vzeroupper|vzerouppers|vbroadcast|vpbroadcast|vmovdqu|vmovaps|vmovups|vmovapd|vmovupd|vaddps|vaddpd|vmulps|vmulpd|vpxor|vpadd|vpsub)\b' | \
        head -n 5 || true)
    if [ -n "$avx_hits" ]; then
        echo "FAIL: AVX/AVX2/FMA instruction detected in $label ($bin):" >&2
        printf '%s\n' "$avx_hits" >&2
        exit 1
    fi
}

verify_sysroot_binary() {
    local bin="$1"
    local expected_arch="$2"
    local expected_id="$3"
    local label="$4"

    [ -f "$bin" ] || { echo "FAIL: missing $label at $bin" >&2; exit 1; }
    local got_arch got_id
    got_arch=$(lipo -archs "$bin")
    [ "$got_arch" = "$expected_arch" ] || { echo "FAIL: $label arch=$got_arch != $expected_arch" >&2; exit 1; }
    got_id=$(otool -D "$bin" | tail -n +2 | head -n 1)
    [ "$got_id" = "$expected_id" ] || { echo "FAIL: $label id=$got_id != $expected_id" >&2; exit 1; }
    if otool -L "$bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|@rpath|/Users/|/Library/Developer|/Applications/Xcode'; then
        echo "FAIL: $label has forbidden host/rpath linkage:" >&2
        otool -L "$bin" >&2
        exit 1
    fi
    if [ "$expected_arch" = "x86_64" ]; then
        check_zero_avx "$bin" "$label"
    fi
}

generate_tbd() {
    local dylib="$1"
    local out_tbd="$2"
    local expected_arch="$3"

    rm -f "$out_tbd"
    "$TAPI" stubify --filetype=tbd-v4 --no-uuids -o "$out_tbd" "$dylib" >/dev/null 2>&1
    [ -s "$out_tbd" ] || { echo "FAIL: tapi stubify produced empty $out_tbd" >&2; exit 1; }
    if grep -qE '/opt/homebrew|/usr/local|/Users/|/Library/Developer|/Applications/Xcode|@rpath' "$out_tbd"; then
        echo "FAIL: host/rpath leak in generated TBD $out_tbd:" >&2
        grep -nE '/opt/homebrew|/usr/local|/Users/|/Library/Developer|/Applications/Xcode|@rpath' "$out_tbd" | head -n 10 >&2
        exit 1
    fi
    if ! grep -q "targets:.*${expected_arch}-macos" "$out_tbd"; then
        echo "FAIL: $out_tbd missing expected target ${expected_arch}-macos" >&2
        head -n 20 "$out_tbd" >&2
        exit 1
    fi
}

stage_arch() {
    local arch="$1"
    local slice_arch target sysroot sdk_dir swift_extra

    if [ "$ARCH_MODE" != "both" ] && [ -n "${EDEN_SYSROOT:-}" ]; then
        sysroot="$EDEN_SYSROOT"
    else
        sysroot="$BUILD/sysroot-$arch"
    fi
    sdk_dir="$BUILD/sdk-edenos-$arch"

    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        target="arm64-apple-macos15.0"
        swift_extra=""
    else
        slice_arch="x86_64"
        target="x86_64-apple-macos15.0"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
    fi

    echo "==> [build-eden-swift-sdk][$arch] Verifying sysroot binaries ($slice_arch)"
    local obs_bin="$sysroot/usr/lib/swift/libswiftObservation.dylib"
    local comb_bin="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
    local ag_bin="$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph"
    local core_bin="$sysroot/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"
    local ui_bin="$sysroot/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"

    verify_sysroot_binary "$obs_bin"  "$slice_arch" "/usr/lib/swift/libswiftObservation.dylib" "[$arch] Observation"
    verify_sysroot_binary "$comb_bin" "$slice_arch" "/System/Library/Frameworks/Combine.framework/Versions/A/Combine" "[$arch] Combine"
    verify_sysroot_binary "$ag_bin"   "$slice_arch" "/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph" "[$arch] AttributeGraph"
    verify_sysroot_binary "$core_bin" "$slice_arch" "/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore" "[$arch] SwiftUICore"
    verify_sysroot_binary "$ui_bin"   "$slice_arch" "/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI" "[$arch] SwiftUI"

    echo "==> [build-eden-swift-sdk][$arch] Staging clean isolated SDK at $sdk_dir"
    acquire_lock

    local stage_tmp="${sdk_dir}.staging.$$"
    rm -rf "$stage_tmp"
    mkdir -p \
        "$stage_tmp/usr/include" \
        "$stage_tmp/usr/lib/swift/Observation.swiftmodule" \
        "$stage_tmp/System/Library/Frameworks" \
        "$stage_tmp/System/Library/PrivateFrameworks"

    # 1. SDKSettings.json (valid Swift/clang SDK metadata for EdenOS)
    cat > "$stage_tmp/SDKSettings.json" << EOF
{
  "CanonicalName": "edenos15.0-${arch}",
  "DisplayName": "EdenOS 15.0 (${arch})",
  "MinimalDisplayName": "15.0",
  "Version": "15.0",
  "IsBaseSDK": "YES",
  "DefaultVariant": "macos",
  "DefaultDeploymentTarget": "15.0",
  "MaximumDeploymentTarget": "26.0.99",
  "DefaultProperties": {
    "PLATFORM_NAME": "macosx",
    "MACOSX_DEPLOYMENT_TARGET": "15.0",
    "DEFAULT_COMPILER": "com.apple.compilers.llvm.clang.1_0",
    "AD_HOC_CODE_SIGNING_ALLOWED": "YES",
    "CODE_SIGNING_REQUIRED": "NO"
  },
  "SupportedTargets": {
    "macosx": {
      "Archs": ["${slice_arch}"],
      "BuildVersionPlatformID": "1",
      "ClangRuntimeLibraryPlatformName": "osx",
      "DefaultDeploymentTarget": "15.0",
      "DeploymentTargetSettingName": "MACOSX_DEPLOYMENT_TARGET",
      "LLVMTargetTripleEnvironment": "",
      "LLVMTargetTripleSys": "macos",
      "LLVMTargetTripleVendor": "apple",
      "MaximumDeploymentTarget": "26.0.99",
      "MinimumDeploymentTarget": "14.0",
      "PlatformFamilyDisplayName": "macOS",
      "PlatformFamilyName": "macOS",
      "RecommendedDeploymentTarget": "15.0",
      "SwiftConcurrencyMinimumDeploymentTarget": "12.0",
      "SwiftOSRuntimeMinimumDeploymentTarget": "10.14.4",
      "SystemPrefix": "",
      "ValidDeploymentTargets": ["14.0", "14.1", "14.2", "14.3", "14.4", "14.5", "14.6", "15.0", "15.1", "15.2", "15.3", "15.4", "15.5", "15.6", "26.0"]
    }
  },
  "Variants": [
    {
      "Name": "macos",
      "BuildSettings": {
        "LLVM_TARGET_TRIPLE_OS_VERSION": "macos15.0",
        "LLVM_TARGET_TRIPLE_SUFFIX": ""
      }
    }
  ]
}
EOF

    # 2. usr/include forwarding + EdenOS SwiftUI/Combine/AttributeGraph C/C++ support headers & modulemap
    for entry in "$HOST_SDK/usr/include"/*; do
        local name
        name=$(basename "$entry")
        [ "$name" = "module.modulemap" ] && continue
        ln -sfn "$entry" "$stage_tmp/usr/include/$name"
    done
    cp -f "$HOST_SDK/usr/include/module.modulemap" "$stage_tmp/usr/include/module.modulemap"

    # Stage COpenCombineHelpers, EdenOpenSwiftUISPI, and OpenAttributeGraphCxx headers cleanly inside SDK usr/include
    mkdir -p "$stage_tmp/usr/include/COpenCombineHelpers" \
             "$stage_tmp/usr/include/EdenOpenSwiftUISPI/Util"
    cp -f "$OC_INC/COpenCombineHelpers.h" "$stage_tmp/usr/include/COpenCombineHelpers/"
    cp -f "$SUICORE_INC/EdenOpenSwiftUISPI.h" "$stage_tmp/usr/include/EdenOpenSwiftUISPI/"
    if [ -d "$SPI_SRC" ]; then
        cp -f "$SPI_SRC/OpenSwiftUIBase.h" "$SPI_SRC/OpenSwiftUITargetConditionals.h" "$stage_tmp/usr/include/EdenOpenSwiftUISPI/"
        cp -f "$SPI_SRC/Util/MovableLock.h" "$SPI_SRC/Util/TLS.h" "$SPI_SRC/Util/RenderUtil.h" "$stage_tmp/usr/include/EdenOpenSwiftUISPI/Util/"
        ln -sfn EdenOpenSwiftUISPI/Util "$stage_tmp/usr/include/Util"
        ln -sfn EdenOpenSwiftUISPI/OpenSwiftUIBase.h "$stage_tmp/usr/include/OpenSwiftUIBase.h"
        ln -sfn EdenOpenSwiftUISPI/OpenSwiftUITargetConditionals.h "$stage_tmp/usr/include/OpenSwiftUITargetConditionals.h"
    fi
    cp -R "$OAG_SRC/Platform/include/platform" "$stage_tmp/usr/include/"
    cp -R "$OAG_SRC/Utilities/include/Utilities" "$stage_tmp/usr/include/"
    cp -R "$OAG_SRC/OpenAttributeGraphCxx/include/OpenAttributeGraph" "$stage_tmp/usr/include/"

    cat >> "$stage_tmp/usr/include/module.modulemap" << 'EOF'

// EdenOS Swift SDK overlay modules (MPL-2.0 / MIT)
module COpenCombineHelpers {
    header "COpenCombineHelpers/COpenCombineHelpers.h"
    export *
}

module EdenOpenSwiftUISPI {
    header "EdenOpenSwiftUISPI/EdenOpenSwiftUISPI.h"
    export *
}

module Platform {
    header "platform/platform.h"
    export *
}

module Utilities {
    header "Utilities/Utilities.hpp"
    requires cplusplus
    export *
}

module OpenAttributeGraphCxx {
    export *
}

module OpenAttributeGraphCxx.C {
    umbrella header "OpenAttributeGraph/OpenAttributeGraph.h"
    export *
}
EOF

    # 3. usr/lib forwarding + EdenOS libswiftObservation.tbd & Observation.swiftmodule
    for entry in "$HOST_SDK/usr/lib"/*; do
        local name
        name=$(basename "$entry")
        [ "$name" = "swift" ] && continue
        ln -sfn "$entry" "$stage_tmp/usr/lib/$name"
    done

    for entry in "$HOST_SDK/usr/lib/swift"/*; do
        local name
        name=$(basename "$entry")
        case "$name" in
            Observation.swiftmodule|libswiftObservation.tbd|libswiftObservation.dylib) continue ;;
        esac
        ln -sfn "$entry" "$stage_tmp/usr/lib/swift/$name"
    done

    cp -f "$sysroot/usr/lib/swift/Observation.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
          "$stage_tmp/usr/lib/swift/Observation.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
    cp -f "$sysroot/usr/lib/swift/Observation.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
          "$stage_tmp/usr/lib/swift/Observation.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    generate_tbd "$obs_bin" "$stage_tmp/usr/lib/swift/libswiftObservation.tbd" "$slice_arch"

    # 4. System/Library/Frameworks forwarding + EdenOS Combine, SwiftUICore, SwiftUI
    for entry in "$HOST_SDK/System/Library/Frameworks"/*; do
        local name
        name=$(basename "$entry")
        case "$name" in
            Combine.framework|SwiftUICore.framework|SwiftUI.framework) continue ;;
        esac
        ln -sfn "$entry" "$stage_tmp/System/Library/Frameworks/$name"
    done

    # Helper for staging an EdenOS framework into the SDK
    stage_framework() {
        local fw_name="$1"
        local src_fw="$2"
        local dst_fw="$3"
        local bin_path="$4"

        mkdir -p "$dst_fw/Versions/A/Modules/${fw_name}.swiftmodule" \
                 "$dst_fw/Versions/A/Headers" \
                 "$dst_fw/Versions/A/Resources"

        generate_tbd "$bin_path" "$dst_fw/Versions/A/${fw_name}.tbd" "$slice_arch"

        cp -f "$src_fw/Versions/A/Modules/${fw_name}.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
              "$dst_fw/Versions/A/Modules/${fw_name}.swiftmodule/${slice_arch}-apple-macos.swiftmodule"
        cp -f "$src_fw/Versions/A/Modules/${fw_name}.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
              "$dst_fw/Versions/A/Modules/${fw_name}.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
        if [ -f "$src_fw/Versions/A/Resources/Info.plist" ]; then
            cp -f "$src_fw/Versions/A/Resources/Info.plist" "$dst_fw/Versions/A/Resources/Info.plist"
        fi
        if [ -d "$src_fw/Versions/A/Headers" ]; then
            cp -R "$src_fw/Versions/A/Headers/"* "$dst_fw/Versions/A/Headers/" 2>/dev/null || true
        fi

        ln -sfn A "$dst_fw/Versions/Current"
        ln -sfn "Versions/Current/${fw_name}.tbd" "$dst_fw/${fw_name}.tbd"
        ln -sfn Versions/Current/Modules "$dst_fw/Modules"
        ln -sfn Versions/Current/Headers "$dst_fw/Headers"
        ln -sfn Versions/Current/Resources "$dst_fw/Resources"
    }

    stage_framework "Combine" \
        "$sysroot/System/Library/Frameworks/Combine.framework" \
        "$stage_tmp/System/Library/Frameworks/Combine.framework" \
        "$comb_bin"

    stage_framework "SwiftUICore" \
        "$sysroot/System/Library/Frameworks/SwiftUICore.framework" \
        "$stage_tmp/System/Library/Frameworks/SwiftUICore.framework" \
        "$core_bin"
    cp -f "$SUICORE_INC/EdenOpenSwiftUISPI.h" \
          "$stage_tmp/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Headers/"

    stage_framework "SwiftUI" \
        "$sysroot/System/Library/Frameworks/SwiftUI.framework" \
        "$stage_tmp/System/Library/Frameworks/SwiftUI.framework" \
        "$ui_bin"

    # 5. System/Library/PrivateFrameworks/AttributeGraph.framework
    stage_framework "AttributeGraph" \
        "$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework" \
        "$stage_tmp/System/Library/PrivateFrameworks/AttributeGraph.framework" \
        "$ag_bin"

    # Also copy OpenAttributeGraphShims.swiftmodule if staged
    if [ -d "$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule" ]; then
        mkdir -p "$stage_tmp/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule"
        cp -f "$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule/${slice_arch}-apple-macos.swiftmodule" \
              "$stage_tmp/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule/"
        cp -f "$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
              "$stage_tmp/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/OpenAttributeGraphShims.swiftmodule/"
    fi

    # Atomic swap into final sdk_dir
    rm -rf "${sdk_dir}.old"
    if [ -d "$sdk_dir" ]; then
        mv "$sdk_dir" "${sdk_dir}.old"
    fi
    mv "$stage_tmp" "$sdk_dir"
    rm -rf "${sdk_dir}.old"
    release_lock

    # 6. Hygiene scan on all staged .swiftinterface and .tbd files
    echo "==> [build-eden-swift-sdk][$arch] Scanning staged .swiftinterface and .tbd files for host leaks"
    local leak_files=""
    for f in \
        "$sdk_dir/usr/lib/swift/Observation.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        "$sdk_dir/usr/lib/swift/libswiftObservation.tbd" \
        "$sdk_dir/System/Library/Frameworks/Combine.framework/Versions/A/Combine.tbd" \
        "$sdk_dir/System/Library/Frameworks/Combine.framework/Versions/A/Modules/Combine.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        "$sdk_dir/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph.tbd" \
        "$sdk_dir/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/AttributeGraph.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        "$sdk_dir/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore.tbd" \
        "$sdk_dir/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules/SwiftUICore.swiftmodule/${slice_arch}-apple-macos.swiftinterface" \
        "$sdk_dir/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI.tbd" \
        "$sdk_dir/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules/SwiftUI.swiftmodule/${slice_arch}-apple-macos.swiftinterface"
    do
        [ -s "$f" ] || { echo "FAIL: [$arch] missing staged SDK artifact $f" >&2; exit 1; }
        if grep -qE '/opt/homebrew|/usr/local|/Users/|/Library/Developer|/Applications/Xcode|@rpath' "$f"; then
            echo "FAIL: [$arch] host/rpath leak in $f" >&2
            grep -nE '/opt/homebrew|/usr/local|/Users/|/Library/Developer|/Applications/Xcode|@rpath' "$f" | head -n 5 >&2
            leak_files="$leak_files $f"
        fi
    done
    [ -z "$leak_files" ] || exit 1

    # 7. Standalone compile-test strictly against ../build/sdk-edenos-<arch>
    echo "==> [build-eden-swift-sdk][$arch] Running standalone SDK compile self-test ($target)"
    local test_dir="/tmp/eden-sdk-selftest-${arch}.$$"
    mkdir -p "$test_dir"
    cat > "$test_dir/smoke.swift" << 'SWIFT'
import Foundation
import AppKit
import Observation
import Combine
import SwiftUICore
import SwiftUI

@Observable
final class SmokeModel {
    var count: Int = 0
}

struct SmokeView: View {
    let model: SmokeModel
    var body: some View {
        VStack(spacing: 12) {
            Text("EdenOS SDK Smoke \(model.count)")
                .font(.headline)
                .foregroundColor(.primary)
            Button("Tap") {
                model.count += 1
            }
            .buttonStyle(.borderedProminent)
        }
        .padding(16)
        .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 12))
    }
}

@main
struct SmokeEntry {
    static func main() {
        let model = SmokeModel()
        let subject = PassthroughSubject<Int, Never>()
        let cancellable = subject.sink { model.count = $0 }
        subject.send(42)
        cancellable.cancel()
        let hv = NSHostingView(rootView: SmokeView(model: model))
        print("SMOKE_OK count=\(model.count) fit=\(Int(hv.fittingSize.width))x\(Int(hv.fittingSize.height))")
    }
}
SWIFT

    "${SWIFTC_BIN:-$(eden_find_swiftc)}" -O -parse-as-library \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -sdk "$sdk_dir" \
        -target "$target" $swift_extra \
        -F "$sdk_dir/System/Library/PrivateFrameworks" \
        -L "$sdk_dir/usr/lib/swift" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        "$test_dir/smoke.swift" \
        -framework SwiftUI -framework SwiftUICore -framework Combine -framework AppKit -framework Foundation -lswiftObservation \
        -o "$test_dir/smoke"

    for dep in libswiftCore.dylib libswiftDarwin.dylib libswiftDispatch.dylib libswiftObjectiveC.dylib \
               libswiftCoreFoundation.dylib libswiftCoreGraphics.dylib libswiftFoundation.dylib \
               libswiftObservation.dylib libswiftQuartzCore.dylib libswiftAppKit.dylib \
               libswift_Concurrency.dylib libswift_StringProcessing.dylib libswift_errno.dylib; do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$test_dir/smoke" 2>/dev/null || true
    done

    local smoke_arch
    smoke_arch=$(lipo -archs "$test_dir/smoke")
    [ "$smoke_arch" = "$slice_arch" ] || { echo "FAIL: [$arch] smoke arch=$smoke_arch != $slice_arch" >&2; rm -rf "$test_dir"; exit 1; }
    if otool -L "$test_dir/smoke" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|@rpath|/Users/|/Library/Developer|/Applications/Xcode'; then
        echo "FAIL: [$arch] smoke binary has forbidden linkage:" >&2
        otool -L "$test_dir/smoke" >&2
        rm -rf "$test_dir"
        exit 1
    fi
    if [ "$slice_arch" = "x86_64" ]; then
        check_zero_avx "$test_dir/smoke" "[$arch] smoke binary"
    fi
    rm -rf "$test_dir"

    echo "BUILD-EDEN-SWIFT-SDK-PASS [$arch] sdk=$sdk_dir arch=$slice_arch host_leaks=0 avx_leaks=0 smoke_compile=PASS"
}

case "$ARCH_MODE" in
    arm64) stage_arch arm64 ;;
    amd64) stage_arch amd64 ;;
    both)
        stage_arch arm64
        stage_arch amd64
        echo "BUILD-EDEN-SWIFT-SDK-ALL-PASS arches=arm64,amd64"
        ;;
esac
