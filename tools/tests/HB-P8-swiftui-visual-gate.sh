#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-swiftui-visual-gate.sh — Dual-arch (arm64 + amd64) SDK compile, ABI audit,
# binary hygiene (verify-bin.sh: lipo/otool/0-AVX), sysroot staging, and QEMU MCP
# image prep gate for P8-SUI-4 (Harmony SwiftUI Showcase).
#
# Usage:
#   sh tools/tests/HB-P8-swiftui-visual-gate.sh [--arch arm64|amd64|both] [--skip-sdk] [--skip-image] [--reuse-img]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SKIP_SDK=0
SKIP_IMAGE=0
REUSE_IMG=0
GATE_ARGS=""
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            [ $# -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
            GATE_ARGS="$GATE_ARGS --arch $2"
            shift 2
            ;;
        --arch=*)
            GATE_ARGS="$GATE_ARGS $1"
            shift
            ;;
        --host-only)
            GATE_ARGS="$GATE_ARGS --host-only"
            shift
            ;;
        --skip-sdk) SKIP_SDK=1; shift ;;
        --skip-image) SKIP_IMAGE=1; shift ;;
        --reuse-img) REUSE_IMG=1; shift ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--skip-sdk] [--skip-image] [--reuse-img]"
            exit 0
            ;;
        *) gate_die "unknown argument: $1" ;;
    esac
done

# shellcheck disable=SC2086
gate_init "HB-P8-swiftui-visual" $GATE_ARGS

OUT_BASE="${P8_SUI4_OUT:-/tmp/hb-p8-sui-4-gate}"
APP_SRC="$GATE_ROOT/tools/tests/HB-P8-swiftui-visual-app.swift"
mkdir -p "$OUT_BASE"

FAILS=0
emit_check() {
    _key="$1"
    _val="$2"
    printf 'CHECK %s: %s\n' "$_key" "$_val"
}

if [ "$SKIP_SDK" = 0 ]; then
    gate_info "1/4 Staging Dual-Arch EdenOS Swift SDK ($GATE_ARCH_MODE)"
    if sh "$GATE_ROOT/tools/build-eden-swift-sdk.sh" --arch "$GATE_ARCH_MODE"; then
        emit_check "sdk_stage_${GATE_ARCH_MODE}" "PASS"
    else
        emit_check "sdk_stage_${GATE_ARCH_MODE}" "FAIL"
        FAILS=$((FAILS + 1))
    fi
else
    emit_check "sdk_stage_${GATE_ARCH_MODE}" "SKIPPED"
fi

gate_info "2/4 Running Tier-1 SwiftUI ABI Symbol Audit"
if python3 "$GATE_ROOT/tools/tests/HB-P8-swiftui-abi-audit.py"; then
    emit_check "swiftui_abi_audit" "PASS"
else
    emit_check "swiftui_abi_audit" "FAIL"
    FAILS=$((FAILS + 1))
fi

gate_info "3/4 Compiling & Verifying HB-P8-swiftui-visual-app strictly against sdk-edenos-<arch>"
for _a in $GATE_ARCHES; do
    gate_arch_vars "$_a"
    if [ "$_a" = "arm64" ]; then
        _slice="arm64"
        _target="arm64-apple-macos14.0"
        _swift_extra=""
        _preset="2560x1600"
        _hidpi="2"
    else
        _slice="x86_64"
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
        _preset="1280x800"
        _hidpi="1"
    fi

    _sdk="$GATE_BUILD/sdk-edenos-$_a"
    _sr="$EDEN_SYSROOT"
    _out="$OUT_BASE/$_a"
    mkdir -p "$_out"
    _bin="$_out/HB-P8-swiftui-visual-app"

    [ -f "$_sdk/SDKSettings.json" ] || gate_die "[$_a] missing staged SDK at $_sdk"

    xcrun swiftc -O -parse-as-library \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -sdk "$_sdk" \
        -target "$_target" $_swift_extra \
        -F "$_sdk/System/Library/PrivateFrameworks" \
        -L "$_sdk/usr/lib/swift" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        "$APP_SRC" \
        -framework SwiftUI -framework SwiftUICore -framework Combine -framework AppKit -framework QuartzCore -framework CoreGraphics -framework CoreText -framework Foundation -lswiftObservation \
        -o "$_bin"

    for dep in libswiftCore.dylib libswiftDarwin.dylib libswiftDispatch.dylib libswiftObjectiveC.dylib \
               libswiftCoreFoundation.dylib libswiftCoreGraphics.dylib libswiftFoundation.dylib \
               libswiftObservation.dylib libswiftQuartzCore.dylib libswiftAppKit.dylib \
               libswift_Concurrency.dylib libswift_StringProcessing.dylib libswift_errno.dylib; do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$_bin" 2>/dev/null || true
    done
    codesign -f -s - "$_bin" 2>/dev/null || true

    # Stage binary into sysroot-<arch>/usr/local/bin/
    gate_acquire_lock
    mkdir -p "$_sr/usr/local/bin"
    cp -f "$_bin" "$_sr/usr/local/bin/HB-P8-swiftui-visual-app"
    chmod 755 "$_sr/usr/local/bin/HB-P8-swiftui-visual-app"
    gate_release_lock

    # Mandatory verify-bin.sh hygiene check (arch, 0 host/@rpath leaks, 0 AVX/AVX2/FMA on amd64)
    gate_verify_bin "$_a" "$_sr/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"
    emit_check "verify_bin_swiftui_${_a}" "PASS"

    gate_verify_bin "$_a" "$_sr/usr/local/bin/HB-P8-swiftui-visual-app"
    emit_check "verify_bin_app_${_a}" "PASS"

    emit_check "compile_app_${_a}" "PASS"

    if [ "$SKIP_IMAGE" = 0 ]; then
        gate_info "4/4 [$_a] Preparing QEMU guest image (${_preset}@${_hidpi}x) & MCP boot args"
        _reuse_flag=""
        [ "$REUSE_IMG" = 1 ] && _reuse_flag="--reuse-img"
        _mcp_json="$_out/mcp-boot-args.json"
        sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
            --arch "$_a" \
            --preset "$_preset" \
            --hidpi "$_hidpi" \
            --autologin \
            --img-dir "$_out/img" \
            $_reuse_flag \
            --prepare-img \
            --print-mcp-args > "$_mcp_json"
        [ -s "$_mcp_json" ] || gate_die "[$_a] empty MCP boot args JSON"
        emit_check "qemu_img_prep_${_a}" "PASS"
    else
        emit_check "qemu_img_prep_${_a}" "SKIPPED"
    fi
done

emit_check "FAILS" "$FAILS"
if [ "$FAILS" -ne 0 ]; then
    echo "HB-P8-SWIFTUI-VISUAL-GATE: FAIL arches=$GATE_ARCH_MODE FAILS=$FAILS" >&2
    exit 1
fi
echo "HB-P8-SWIFTUI-VISUAL-GATE: PASS arches=$GATE_ARCH_MODE FAILS=0"
