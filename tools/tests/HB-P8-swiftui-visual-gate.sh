#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-swiftui-visual-gate.sh — Dual-arch (arm64 + amd64) SDK compile, ABI audit,
# binary hygiene (lipo/otool/0-AVX), sysroot staging, and QEMU MCP image prep gate
# for P8-SUI-4 (Harmony SwiftUI Showcase).
#
# Usage:
#   sh tools/tests/HB-P8-swiftui-visual-gate.sh [--arch arm64|amd64|both] [--skip-sdk] [--skip-image] [--reuse-img]

set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
SKIP_SDK=0
SKIP_IMAGE=0
REUSE_IMG=0
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --skip-sdk) SKIP_SDK=1; shift ;;
        --skip-image) SKIP_IMAGE=1; shift ;;
        --reuse-img) REUSE_IMG=1; shift ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--skip-sdk] [--skip-image] [--reuse-img]"
            exit 0
            ;;
        *) echo "FAIL: unknown argument: $1" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
COORD="${EDEN_COORD_DIR:-$PARENT/coord}"
LOCK="${EDEN_BUILDLOCK:-$COORD/buildlock}"
OUT_BASE="${P8_SUI4_OUT:-/tmp/hb-p8-sui-4-gate}"
APP_SRC="$ROOT/tools/tests/HB-P8-swiftui-visual-app.swift"

mkdir -p "$OUT_BASE" "$COORD"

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
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock timeout" >&2; exit 1; }
        sleep 1
    done
    BL=1
    printf 'HB-P8-swiftui-visual-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}

release_lock() {
    [ "$BL" = 0 ] || { rm -rf "$LOCK"; BL=0; }
}
trap release_lock EXIT INT TERM

check_zero_avx() {
    local bin="$1"
    local label="$2"
    local avx_hits
    avx_hits=$(xcrun objdump -d --x86-asm-syntax=intel "$bin" 2>/dev/null | \
        grep -E '\b(ymm[0-9]+|zmm[0-9]+|vfmadd|vfnmadd|vfmsub|vfnmsub|vzeroupper|vzerouppers|vbroadcast|vpbroadcast|vmovdqu|vmovaps|vmovups|vmovapd|vmovupd|vaddps|vaddpd|vmulps|vmulpd|vpxor|vpadd|vpsub)\b' | \
        head -n 5 || true)
    if [ -n "$avx_hits" ]; then
        echo "FAIL: AVX/AVX2/FMA instruction detected in $label ($bin):" >&2
        printf '%s\n' "$avx_hits" >&2
        exit 1
    fi
}

if [ "$SKIP_SDK" = 0 ]; then
    echo "=== HB-P8-SUI-4: 1/4 Staging Dual-Arch EdenOS Swift SDK ($ARCH_MODE) ==="
    sh "$ROOT/tools/build-eden-swift-sdk.sh" --arch "$ARCH_MODE"
fi

echo "=== HB-P8-SUI-4: 2/4 Running Tier-1 SwiftUI ABI Symbol Audit ==="
python3 "$ROOT/tools/tests/HB-P8-swiftui-abi-audit.py"

echo "=== HB-P8-SUI-4: 3/4 Compiling HB-P8-swiftui-visual-app strictly against sdk-edenos-<arch> ==="
for _a in $ARCHES; do
    if [ "$_a" = "arm64" ]; then
        _slice="arm64"
        _target="arm64-apple-macos14.0"
        _swift_extra=""
    else
        _slice="x86_64"
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi

    _sdk="$BUILD/sdk-edenos-$_a"
    _sr="$BUILD/sysroot-$_a"
    _out="$OUT_BASE/$_a"
    mkdir -p "$_out"
    _bin="$_out/HB-P8-swiftui-visual-app"

    [ -f "$_sdk/SDKSettings.json" ] || { echo "FAIL [$_a]: missing staged SDK at $_sdk" >&2; exit 1; }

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

    _la=$(lipo -archs "$_bin")
    [ "$_la" = "$_slice" ] || { echo "FAIL [$_a]: lipo=$_la != $_slice" >&2; exit 1; }
    if otool -L "$_bin" | tail -n +2 | grep -qE '/Users/|/opt/homebrew|/usr/local|@rpath|/Library/Developer|/Applications/Xcode'; then
        echo "FAIL [$_a]: forbidden host/rpath linkage in $_bin:" >&2
        otool -L "$_bin" >&2
        exit 1
    fi
    if [ "$_slice" = "x86_64" ]; then
        check_zero_avx "$_bin" "[$_a] HB-P8-swiftui-visual-app"
    fi

    echo "  [$_a] compiled HB-P8-swiftui-visual-app strictly against $_sdk (arch=$_la, host_leaks=0, avx=0): PASS"

    # Stage binary into sysroot-<arch>/usr/local/bin/
    acquire_lock
    mkdir -p "$_sr/usr/local/bin"
    cp -f "$_bin" "$_sr/usr/local/bin/HB-P8-swiftui-visual-app"
    chmod 755 "$_sr/usr/local/bin/HB-P8-swiftui-visual-app"
    release_lock

    if [ "$SKIP_IMAGE" = 0 ]; then
        echo "=== HB-P8-SUI-4: 4/4 [$_a] Preparing QEMU guest image & MCP boot args ==="
        _reuse_flag=""
        [ "$REUSE_IMG" = 1 ] && _reuse_flag="--reuse-img"
        _mcp_json="$_out/mcp-boot-args.json"
        sh "$ROOT/tools/qemu/eden-desktop.sh" --arch "$_a" --img-dir "$_out/img" $_reuse_flag --prepare-img --print-mcp-args > "$_mcp_json"
        [ -s "$_mcp_json" ] || { echo "FAIL [$_a]: empty MCP boot args JSON" >&2; exit 1; }
        echo "  [$_a] MCP boot args written to $_mcp_json"
    fi
done

echo "HB-P8-SWIFTUI-VISUAL-GATE: PASS arches=$ARCH_MODE"
