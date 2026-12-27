#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Ticket: AMD64-BUILD-1 — Verify EdenOS-amd64.sdk is a real x86_64 SDK
# (not a symlink, zero arm64-only libraries), kbuild-amd64.sh has no arm64
# fallback, and cold-build-gate.sh derives the forbidden arch from --arch.
# Host-only gate: never boots any VM.

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}"
ARCH="arm64"

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            [ $# -ge 2 ] || { echo "usage: $0 [--arch arm64|amd64]" >&2; exit 2; }
            ARCH="$2"
            shift 2
            ;;
        --arch=*)
            ARCH="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "usage: $0 [--arch arm64|amd64]"
            exit 0
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64]" >&2
            exit 2
            ;;
    esac
done

PASS=0
FAILS=0

pass() {
    PASS=$((PASS + 1))
    echo "PASS: $1"
}

fail() {
    FAILS=$((FAILS + 1))
    echo "FAIL: $1"
}

echo "=== HB-BUILD-amd64-sdk-arch-gate (arch=$ARCH, build=$BUILD) ==="

# 1. Toolchain points at real EdenOS-amd64.sdk with zero hardcoded host paths.
TC_CMAKE="$ROOT/cmake/toolchains/eden-x86_64.cmake"
if grep -q 'SDKs/EdenOS-amd64\.sdk' "$TC_CMAKE" && ! grep -q 'SDKs/EdenOS\.sdk' "$TC_CMAKE"; then
    pass "eden-x86_64.cmake targets EdenOS-amd64.sdk"
else
    fail "eden-x86_64.cmake does not target EdenOS-amd64.sdk"
fi

if grep -Eq '/Users/|/home/|/opt/homebrew' "$TC_CMAKE"; then
    fail "eden-x86_64.cmake contains hardcoded host path"
else
    pass "eden-x86_64.cmake has zero hardcoded host paths"
fi

# 2. kbuild-amd64.sh removes arm64 SDK fallback and rejects missing/symlinked SDK.
KBUILD="$ROOT/tools/kbuild-amd64.sh"
if grep -q 'SRCSDK=.*ravynOS-arm64\.sdk' "$KBUILD" || grep -q 'SDKs/EdenOS\.sdk' "$KBUILD"; then
    fail "kbuild-amd64.sh still references arm64 or EdenOS.sdk fallback"
else
    pass "kbuild-amd64.sh has no arm64 SDK fallback"
fi

_tmp=$(mktemp -d "${TMPDIR:-/tmp}/hb-amd64-sdk-XXXXXX")
trap 'rm -rf "$_tmp"' EXIT

# 2a. Missing amd64 SDK must stop with a clear error.
_missing_out=$(EDEN_SDKROOT="$_tmp/nonexistent-sdk" REPO="$ROOT" BUILD="$BUILD" sh "$KBUILD" 2>&1 || true)
if printf '%s\n' "$_missing_out" | grep -qi 'amd64 SDK missing'; then
    pass "kbuild-amd64.sh stops with clear error when amd64 SDK is missing"
else
    fail "kbuild-amd64.sh did not report clear missing-SDK error"
fi

# 2b. Symlinked amd64 SDK must stop with a clear error.
mkdir -p "$_tmp/real-dir/usr/include"
ln -s "$_tmp/real-dir" "$_tmp/sym-sdk"
_sym_out=$(EDEN_SDKROOT="$_tmp/sym-sdk" REPO="$ROOT" BUILD="$BUILD" sh "$KBUILD" 2>&1 || true)
if printf '%s\n' "$_sym_out" | grep -qi 'not a symlink'; then
    pass "kbuild-amd64.sh rejects symlinked amd64 SDK"
else
    fail "kbuild-amd64.sh did not reject symlinked amd64 SDK"
fi

# 3. cold-build-gate.sh derives forbidden arch from --arch, never from resolved SDK path.
COLD_GATE="$ROOT/tools/cold-build-gate.sh"
if grep -q 'SDKs/EdenOS-amd64\.sdk' "$COLD_GATE" && ! grep -q 'case "\$_sdk_real"' "$COLD_GATE"; then
    pass "cold-build-gate.sh derives forbidden arch from --arch and targets EdenOS-amd64.sdk"
else
    fail "cold-build-gate.sh still derives forbidden arch from resolved SDK name or uses EdenOS.sdk"
fi

# 3a. Negative test: cold-build-gate.sh --arch amd64 --sdk-check-only must reject a symlinked SDK.
_fake_build="$_tmp/fake-build"
mkdir -p "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib"
ln -s ravynOS-arm64.sdk "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
if EDEN_BUILD_DIR="$_fake_build" sh "$COLD_GATE" --arch amd64 --sdk-check-only >/dev/null 2>&1; then
    fail "cold-build-gate.sh --arch amd64 accepted a symlinked EdenOS-amd64.sdk"
else
    pass "cold-build-gate.sh --arch amd64 rejects symlinked EdenOS-amd64.sdk"
fi

# 3b. Negative test: cold-build-gate.sh --arch amd64 --sdk-check-only must reject an arm64-only Mach-O
# even when placed inside a real EdenOS-amd64.sdk directory.
_arm64_sample=""
if [ -d "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib" ]; then
    _arm64_sample=$(find "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib" -maxdepth 2 -type f -name '*.dylib' 2>/dev/null | head -n 1 || true)
fi
if [ -n "$_arm64_sample" ] && [ -f "$_arm64_sample" ]; then
    rm -f "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
    mkdir -p "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/usr/lib"
    cp -f "$_arm64_sample" "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/usr/lib/libbad_arm64.dylib"
    if EDEN_BUILD_DIR="$_fake_build" sh "$COLD_GATE" --arch amd64 --sdk-check-only >/dev/null 2>&1; then
        fail "cold-build-gate.sh --arch amd64 failed to reject arm64-only Mach-O in EdenOS-amd64.sdk"
    else
        pass "cold-build-gate.sh --arch amd64 rejects arm64-only Mach-O in EdenOS-amd64.sdk"
    fi
else
    echo "INFO: skipped synthetic arm64-sample negative test (no arm64 dylib sample in $BUILD)"
fi

# 4. Verify real EdenOS-amd64.sdk in $BUILD has 0 arm64-only libraries and >= 1 x86_64 binary.
AMD64_SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
if [ -L "$AMD64_SDK" ]; then
    fail "EdenOS-amd64.sdk is a symlink: $AMD64_SDK"
elif [ ! -d "$AMD64_SDK" ] || [ ! -d "$AMD64_SDK/usr/include" ]; then
    fail "EdenOS-amd64.sdk missing or lacks usr/include: $AMD64_SDK"
else
    pass "EdenOS-amd64.sdk is a real directory with usr/include"

    _bad_list="$_tmp/bad-arm64.txt"
    _x64_list="$_tmp/x86_64-ok.txt"
    : > "$_bad_list"
    : > "$_x64_list"

    find "$AMD64_SDK/System/Library" "$AMD64_SDK/usr/lib" -type f \
        ! -name '*.h' ! -name '*.plist' ! -name '*.tbd' ! -name '*.modulemap' \
        ! -name '*.swiftinterface' ! -name '*.swiftdoc' ! -name '*.swiftmodule' \
        ! -name '*.conf' ! -name '*.json' ! -name '*.txt' ! -name '*.sql' 2>/dev/null | \
    while IFS= read -r _f; do
        _info=$(file -b "$_f" 2>/dev/null || true)
        case "$_info" in
            *Mach-O*|*"ar archive"*)
                _lipo=$(lipo -info "$_f" 2>/dev/null || true)
                _check="${_lipo:-$_info}"
                case "$_check" in
                    *arm64*)
                        case "$_check" in
                            *x86_64*) printf '%s (%s)\n' "$_f" "$_check" >> "$_x64_list" ;;
                            *) printf '%s (%s)\n' "$_f" "$_check" >> "$_bad_list" ;;
                        esac
                        ;;
                    *x86_64*)
                        printf '%s (%s)\n' "$_f" "$_check" >> "$_x64_list"
                        ;;
                esac
                ;;
        esac
    done

    _bad_count=$(wc -l < "$_bad_list" | tr -d ' ')
    _x64_count=$(wc -l < "$_x64_list" | tr -d ' ')

    if [ "$_bad_count" -gt 0 ]; then
        fail "EdenOS-amd64.sdk contains $_bad_count arm64-only library/binary file(s)"
        head -n 20 "$_bad_list"
    else
        pass "EdenOS-amd64.sdk has 0 arm64-only libraries/binaries"
    fi

    if [ "$_x64_count" -gt 0 ]; then
        pass "EdenOS-amd64.sdk contains $_x64_count x86_64 Mach-O/archive library/binary file(s)"
    else
        fail "EdenOS-amd64.sdk contains 0 x86_64 libraries/binaries (unpopulated)"
    fi
fi

# 5. Live cold-build-gate.sh --arch amd64 --sdk-check-only on real $BUILD must PASS.
if EDEN_BUILD_DIR="$BUILD" sh "$COLD_GATE" --arch amd64 --sdk-check-only; then
    pass "cold-build-gate.sh --arch amd64 --sdk-check-only PASS on $BUILD"
else
    fail "cold-build-gate.sh --arch amd64 --sdk-check-only FAILED on $BUILD"
fi

# 6. Verify AppKit linked for amd64 (Mach-O x86_64) in EdenOS-amd64.sdk and sysroot-amd64.
_appkit_sdk="$AMD64_SDK/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
_appkit_sysroot="$BUILD/sysroot-amd64/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
if [ -f "$_appkit_sdk" ] && [ -f "$_appkit_sysroot" ]; then
    _ak_sdk_info=$(file -b "$_appkit_sdk" 2>/dev/null || true)
    _ak_sys_info=$(file -b "$_appkit_sysroot" 2>/dev/null || true)
    case "$_ak_sdk_info" in
        *Mach-O*x86_64*)
            case "$_ak_sys_info" in
                *Mach-O*x86_64*) pass "AppKit linked as Mach-O x86_64 in EdenOS-amd64.sdk and sysroot-amd64" ;;
                *) fail "AppKit in sysroot-amd64 is not Mach-O x86_64: $_ak_sys_info" ;;
            esac
            ;;
        *)
            fail "AppKit in EdenOS-amd64.sdk is not Mach-O x86_64: $_ak_sdk_info"
            ;;
    esac
else
    fail "AppKit x86_64 binary missing in EdenOS-amd64.sdk or sysroot-amd64"
fi

echo "SUMMARY: PASS=$PASS FAILS=$FAILS"
[ "$FAILS" -eq 0 ]
