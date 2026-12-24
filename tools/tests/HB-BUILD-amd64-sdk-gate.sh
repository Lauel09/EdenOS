#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Ticket: AMD64-BUILD-1 — Verify amd64 builds and gates use a real
# EdenOS-amd64.sdk directory (never a symlink to an arm64 SDK), zero
# libraries in EdenOS-amd64.sdk are arm64-only, AppKit links for x86_64,
# kbuild-amd64.sh has no arm64 fallback, and cold-build-gate.sh derives
# the forbidden arch from --arch.
# Host-only gate: NEVER boots a VM of any architecture.

set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "AMD64-BUILD-1-amd64-sdk" "$@"
gate_arch_vars amd64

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

BUILD="${EDEN_BUILD_DIR:-$GATE_BUILD}"
GATE_SDK="$EDEN_SDK"
TC_CMAKE="$GATE_ROOT/cmake/toolchains/eden-x86_64.cmake"
KBUILD="$GATE_ROOT/tools/kbuild-amd64.sh"
COLD_GATE="$GATE_ROOT/tools/cold-build-gate.sh"
NINJA_CACHE="$BUILD/ninja-x86_64/CMakeCache.txt"

_tmp=$(mktemp -d "${TMPDIR:-/tmp}/hb-amd64-sdk-gate-XXXXXX")
trap 'rm -rf "$_tmp"' EXIT

gate_info "Host-only amd64 SDK gate (build=$BUILD, gate_sdk=$GATE_SDK)"

# (a) Resolve the amd64 SDK used by gate-common.sh and the CMake build;
# FAIL if either is a symlink or resolves to an arm64 SDK.
if [ -L "$GATE_SDK" ]; then
    _gate_sdk_real=$(CDPATH= cd -- "$GATE_SDK" 2>/dev/null && pwd -P || echo "unresolvable")
    fail "gate-common.sh amd64 EDEN_SDK is a symlink ($GATE_SDK -> $_gate_sdk_real)"
elif [ ! -d "$GATE_SDK" ]; then
    fail "gate-common.sh amd64 EDEN_SDK directory missing: $GATE_SDK"
else
    _gate_sdk_real=$(CDPATH= cd -- "$GATE_SDK" && pwd -P)
    case "$_gate_sdk_real" in
        *arm64*|*aarch64*)
            fail "gate-common.sh amd64 EDEN_SDK resolves to an arm64 SDK: $_gate_sdk_real"
            ;;
        */EdenOS-amd64.sdk)
            pass "gate-common.sh amd64 EDEN_SDK is real directory EdenOS-amd64.sdk ($_gate_sdk_real)"
            ;;
        *)
            fail "gate-common.sh amd64 EDEN_SDK is not named EdenOS-amd64.sdk: $_gate_sdk_real"
            ;;
    esac
fi

if [ -f "$NINJA_CACHE" ]; then
    _cache_sdk=$(awk -F= '/^EDEN_SDKROOT:PATH=/{print $2; exit}' "$NINJA_CACHE" || true)
    if [ -z "$_cache_sdk" ]; then
        fail "ninja-x86_64 CMakeCache.txt missing EDEN_SDKROOT"
    elif [ -L "$_cache_sdk" ]; then
        _cache_real=$(CDPATH= cd -- "$_cache_sdk" 2>/dev/null && pwd -P || echo "unresolvable")
        fail "ninja-x86_64 EDEN_SDKROOT is a symlink ($_cache_sdk -> $_cache_real)"
    elif [ ! -d "$_cache_sdk" ]; then
        fail "ninja-x86_64 EDEN_SDKROOT missing on disk: $_cache_sdk"
    else
        _cache_real=$(CDPATH= cd -- "$_cache_sdk" && pwd -P)
        case "$_cache_real" in
            *arm64*|*aarch64*)
                fail "ninja-x86_64 EDEN_SDKROOT resolves to an arm64 SDK: $_cache_real"
                ;;
            */EdenOS-amd64.sdk)
                pass "ninja-x86_64 EDEN_SDKROOT resolves to real EdenOS-amd64.sdk ($_cache_real)"
                ;;
            *)
                fail "ninja-x86_64 EDEN_SDKROOT is not named EdenOS-amd64.sdk: $_cache_real"
                ;;
        esac
    fi
else
    fail "ninja-x86_64 CMakeCache.txt not found at $NINJA_CACHE"
fi

# (b) Verify toolchain, kbuild-amd64.sh, cold-build-gate.sh, and real EdenOS-amd64.sdk folder.
if grep -q 'SDKs/EdenOS-amd64\.sdk' "$TC_CMAKE" && ! grep -q 'SDKs/EdenOS\.sdk' "$TC_CMAKE"; then
    pass "cmake/toolchains/eden-x86_64.cmake points at EdenOS-amd64.sdk"
else
    fail "cmake/toolchains/eden-x86_64.cmake does not point at EdenOS-amd64.sdk"
fi

if grep -Eq '/Users/|/home/|/opt/homebrew' "$TC_CMAKE"; then
    fail "cmake/toolchains/eden-x86_64.cmake contains hardcoded host path"
else
    pass "cmake/toolchains/eden-x86_64.cmake has zero hardcoded host paths"
fi

if grep -q 'SRCSDK=.*ravynOS-arm64\.sdk' "$KBUILD" || grep -q 'SDKs/EdenOS\.sdk' "$KBUILD"; then
    fail "tools/kbuild-amd64.sh still has arm64 or EdenOS.sdk fallback"
else
    pass "tools/kbuild-amd64.sh has no arm64 SDK fallback"
fi

_missing_out=$(EDEN_SDKROOT="$_tmp/missing-amd64.sdk" REPO="$GATE_ROOT" BUILD="$BUILD" sh "$KBUILD" 2>&1 || true)
if printf '%s\n' "$_missing_out" | grep -qi 'amd64 SDK missing'; then
    pass "tools/kbuild-amd64.sh stops with clear error when amd64 SDK is missing"
else
    fail "tools/kbuild-amd64.sh did not stop with clear missing-SDK error"
fi

mkdir -p "$_tmp/real-sdk/usr/include"
ln -s "$_tmp/real-sdk" "$_tmp/sym-amd64.sdk"
_sym_out=$(EDEN_SDKROOT="$_tmp/sym-amd64.sdk" REPO="$GATE_ROOT" BUILD="$BUILD" sh "$KBUILD" 2>&1 || true)
if printf '%s\n' "$_sym_out" | grep -qi 'not a symlink'; then
    pass "tools/kbuild-amd64.sh rejects symlinked amd64 SDK"
else
    fail "tools/kbuild-amd64.sh did not reject symlinked amd64 SDK"
fi

if grep -q 'SDKs/EdenOS-amd64\.sdk' "$COLD_GATE" && ! grep -q 'case "\$_sdk_real"' "$COLD_GATE"; then
    pass "tools/cold-build-gate.sh derives forbidden arch from --arch and targets EdenOS-amd64.sdk"
else
    fail "tools/cold-build-gate.sh does not derive forbidden arch from --arch"
fi

# Negative check: cold-build-gate.sh --arch amd64 must reject symlinked SDK.
_fake_build="$_tmp/fake-build"
mkdir -p "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib"
ln -s ravynOS-arm64.sdk "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
if EDEN_BUILD_DIR="$_fake_build" sh "$COLD_GATE" --arch amd64 --sdk-check-only >/dev/null 2>&1; then
    fail "cold-build-gate.sh --arch amd64 accepted symlinked EdenOS-amd64.sdk"
else
    pass "cold-build-gate.sh --arch amd64 rejects symlinked EdenOS-amd64.sdk"
fi

# Negative check: cold-build-gate.sh --arch amd64 must reject an arm64-only Mach-O inside real EdenOS-amd64.sdk.
_arm64_sample=$(find "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/lib" -maxdepth 2 -type f -name '*.dylib' 2>/dev/null | head -n 1 || true)
if [ -n "$_arm64_sample" ] && [ -f "$_arm64_sample" ]; then
    rm -f "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
    mkdir -p "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/usr/lib"
    cp -f "$_arm64_sample" "$_fake_build/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk/usr/lib/libarm64_probe.dylib"
    if EDEN_BUILD_DIR="$_fake_build" sh "$COLD_GATE" --arch amd64 --sdk-check-only >/dev/null 2>&1; then
        fail "cold-build-gate.sh --arch amd64 accepted arm64-only Mach-O in EdenOS-amd64.sdk"
    else
        pass "cold-build-gate.sh --arch amd64 rejects arm64-only Mach-O in EdenOS-amd64.sdk"
    fi
fi

# (c) Verify staged EdenOS-amd64.sdk via lipo/otool: 0 arm64-only libraries, >0 x86_64,
# and AppKit links for x86_64.
AMD64_SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
if [ -L "$AMD64_SDK" ] || [ ! -d "$AMD64_SDK/usr/include" ]; then
    fail "EdenOS-amd64.sdk is missing, symlinked, or lacks usr/include: $AMD64_SDK"
else
    pass "EdenOS-amd64.sdk is a real directory with usr/include"

    _bad_list="$_tmp/arm64-only.txt"
    _x64_list="$_tmp/x86_64-libs.txt"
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
        pass "lipo check: 0 arm64-only libraries in EdenOS-amd64.sdk"
    fi

    if [ "$_x64_count" -gt 0 ]; then
        pass "lipo check: $_x64_count x86_64 Mach-O/archive files in EdenOS-amd64.sdk"
    else
        fail "lipo check: 0 x86_64 files in EdenOS-amd64.sdk"
    fi
fi

if EDEN_BUILD_DIR="$BUILD" sh "$COLD_GATE" --arch amd64 --sdk-check-only; then
    pass "cold-build-gate.sh --arch amd64 --sdk-check-only PASS on $BUILD"
else
    fail "cold-build-gate.sh --arch amd64 --sdk-check-only FAILED on $BUILD"
fi

# Verify AppKit linked for x86_64 via lipo + otool + verify-bin.sh.
_appkit_sdk="$AMD64_SDK/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
_appkit_sysroot="$BUILD/sysroot-amd64/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
if [ -f "$_appkit_sdk" ] && [ -f "$_appkit_sysroot" ]; then
    _ak_archs=$(lipo -archs "$_appkit_sysroot" 2>/dev/null || true)
    _ak_hdr=$(otool -hv "$_appkit_sysroot" 2>/dev/null || true)
    _ak_sdk_archs=$(lipo -archs "$_appkit_sdk" 2>/dev/null || true)
    if [ "$_ak_archs" = "x86_64" ] && [ "$_ak_sdk_archs" = "x86_64" ] && printf '%s\n' "$_ak_hdr" | grep -q 'X86_64'; then
        pass "lipo/otool: AppKit linked for x86_64 in EdenOS-amd64.sdk and sysroot-amd64"
    else
        fail "AppKit arch mismatch (sysroot=$_ak_archs, sdk=$_ak_sdk_archs)"
    fi
    if otool -L "$_appkit_sysroot" >/dev/null 2>&1; then
        pass "otool -L: AppKit Mach-O load commands valid"
    else
        fail "otool -L failed on $_appkit_sysroot"
    fi
    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$_appkit_sysroot"; then
        pass "verify-bin.sh amd64 PASS on AppKit (0 leaks, 0 AVX)"
    else
        fail "verify-bin.sh amd64 FAILED on AppKit"
    fi
else
    fail "AppKit binary missing in EdenOS-amd64.sdk or sysroot-amd64"
fi

echo "SUMMARY: PASS=$PASS FAILS=$FAILS"
[ "$FAILS" -eq 0 ]
