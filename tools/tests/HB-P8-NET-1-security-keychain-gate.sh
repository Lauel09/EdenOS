#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-NET-1-security-keychain-gate.sh -- Dual-arch verification gate for P8-NET-1
# (OpenSSL 3.5 LTS + nghttp2/ngtcp2/nghttp3/c-ares + Security.framework + securityd).
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
PROBE_SRC="$HERE/HB-P8-NET-1-probe.c"

ARCH_ARG="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_ARG="$2"; shift 2 ;;
        --arch=*) ARCH_ARG="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_ARG" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "Unknown --arch: $ARCH_ARG" >&2; exit 2 ;;
esac

TOTAL_PASS=0
TOTAL_FAIL=0

record_output() {
    while IFS= read -r line; do
        printf '%s\n' "$line"
        case "$line" in
            PASS:*) TOTAL_PASS=$((TOTAL_PASS + 1)) ;;
            FAIL:*) TOTAL_FAIL=$((TOTAL_FAIL + 1)) ;;
        esac
    done
}

check_hygiene() {
    arch="$1"
    sysroot="$2"
    exp_macho="$3"
    bad=0
    for f in \
        "$sysroot/usr/lib/libcrypto.3.dylib" \
        "$sysroot/usr/lib/libssl.3.dylib" \
        "$sysroot/usr/lib/libnghttp2.14.dylib" \
        "$sysroot/usr/lib/libngtcp2.16.dylib" \
        "$sysroot/usr/lib/libngtcp2_crypto_ossl.0.dylib" \
        "$sysroot/usr/lib/libnghttp3.9.dylib" \
        "$sysroot/usr/lib/libcares.2.dylib" \
        "$sysroot/System/Library/Frameworks/Security.framework/Versions/A/Security" \
        "$sysroot/usr/libexec/securityd"
    do
        if [ ! -f "$f" ]; then
            printf 'FAIL: [%s] hygiene.exists (%s missing)\n' "$arch" "$f"
            TOTAL_FAIL=$((TOTAL_FAIL + 1))
            bad=1
            continue
        fi
        got_arch=$(lipo -archs "$f" 2>/dev/null || echo "unknown")
        if [ "$got_arch" != "$exp_macho" ]; then
            printf 'FAIL: [%s] hygiene.arch (%s expected=%s got=%s)\n' "$arch" "$(basename "$f")" "$exp_macho" "$got_arch"
            TOTAL_FAIL=$((TOTAL_FAIL + 1))
            bad=1
        fi
        leaks=$( { otool -D "$f" 2>/dev/null | tail -n +2; otool -L "$f" 2>/dev/null | tail -n +2; } | grep -E '/opt/homebrew|/usr/local|/Users/' || true )
        if [ -n "$leaks" ]; then
            printf 'FAIL: [%s] hygiene.no_host_leaks (%s: %s)\n' "$arch" "$(basename "$f")" "$leaks"
            TOTAL_FAIL=$((TOTAL_FAIL + 1))
            bad=1
        fi
    done
    if [ "$bad" -eq 0 ]; then
        printf 'PASS: [%s] hygiene.all_binaries_clean_and_isolated\n' "$arch"
        TOTAL_PASS=$((TOTAL_PASS + 1))
    fi
}

run_arch() {
    arch="$1"
    if [ "$arch" = "arm64" ]; then
        macho="arm64"
        target="arm64-apple-macos14.0"
    else
        macho="x86_64"
        target="x86_64-apple-macos14.0"
    fi
    runner=""
    sysroot="$BUILD/sysroot-$arch"
    echo "============================================================"
    echo "P8-NET-1 Gate — arch=$arch (sysroot=$sysroot)"
    echo "============================================================"

    check_hygiene "$arch" "$sysroot" "$macho"

    TMP=$(mktemp -d "/tmp/hb-p8-net-1-$arch.XXXXXX")
    SECD_PID=""
    cleanup_arch() {
        if [ -n "$SECD_PID" ]; then kill "$SECD_PID" 2>/dev/null || true; wait "$SECD_PID" 2>/dev/null || true; fi
        rm -rf "$TMP"
    }
    trap cleanup_arch EXIT INT TERM

    mkdir -p "$TMP/fw" "$TMP/lib" "$TMP/home/Library/Keychains" "$TMP/home/Library/Preferences"
    ln -s "$sysroot/System/Library/Frameworks/Security.framework" "$TMP/fw/Security.framework"
    for dl in libcrypto.3.dylib libssl.3.dylib libnghttp2.14.dylib libngtcp2.16.dylib libngtcp2_crypto_ossl.0.dylib libnghttp3.9.dylib libcares.2.dylib; do
        ln -s "$sysroot/usr/lib/$dl" "$TMP/lib/$dl"
    done

    SDK=$(xcrun --show-sdk-path)
    PROBE_BIN="$TMP/HB-P8-NET-1-probe"

    clang -target "$target" -isysroot "$SDK" -O2 -fblocks -Wall -Wextra -Wno-deprecated-declarations \
        -F"$TMP/fw" \
        -I"$sysroot/System/Library/Frameworks/Security.framework/Versions/A/Headers" \
        -I"$sysroot/usr/include" \
        "$PROBE_SRC" \
        "$sysroot/System/Library/Frameworks/Security.framework/Versions/A/Security" \
        "$sysroot/usr/lib/libssl.3.dylib" \
        "$sysroot/usr/lib/libcrypto.3.dylib" \
        -framework CoreFoundation \
        -o "$PROBE_BIN"

    export HOME="$TMP/home"
    export EDEN_SECURITYD_SOCK="$TMP/home/Library/Keychains/.securityd.sock"
    export DYLD_FRAMEWORK_PATH="$TMP/fw"
    export DYLD_LIBRARY_PATH="$TMP/lib"

    start_secd() {
        rm -f "$EDEN_SECURITYD_SOCK"
        if [ -n "$runner" ]; then
            $runner "$sysroot/usr/libexec/securityd" "$EDEN_SECURITYD_SOCK" >/dev/null 2>&1 &
        else
            "$sysroot/usr/libexec/securityd" "$EDEN_SECURITYD_SOCK" >/dev/null 2>&1 &
        fi
        SECD_PID=$!
        i=0
        while [ ! -S "$EDEN_SECURITYD_SOCK" ] && [ "$i" -lt 50 ]; do
            sleep 0.05
            i=$((i + 1))
        done
        if [ ! -S "$EDEN_SECURITYD_SOCK" ]; then
            printf 'FAIL: [%s] securityd.start (socket %s not ready)\n' "$arch" "$EDEN_SECURITYD_SOCK"
            TOTAL_FAIL=$((TOTAL_FAIL + 1))
            return 1
        fi
        return 0
    }

    stop_secd() {
        if [ -n "$SECD_PID" ]; then
            kill "$SECD_PID" 2>/dev/null || true
            wait "$SECD_PID" 2>/dev/null || true
            SECD_PID=""
        fi
    }

    run_probe() {
        out_file="$TMP/out.txt"
        set +e
        if [ -n "$runner" ]; then
            $runner "$PROBE_BIN" "$@" > "$out_file" 2>&1
        else
            "$PROBE_BIN" "$@" > "$out_file" 2>&1
        fi
        rc=$?
        set -e
        while IFS= read -r line; do
            printf '[%s] %s\n' "$arch" "$line"
            case "$line" in
                PASS:*) TOTAL_PASS=$((TOTAL_PASS + 1)) ;;
                FAIL:*) TOTAL_FAIL=$((TOTAL_FAIL + 1)) ;;
            esac
        done < "$out_file"
        if [ "$rc" -ne 0 ]; then
            if ! grep -q '^FAIL:' "$out_file"; then
                printf 'FAIL: [%s] probe.exit (rc=%d args=%s)\n' "$arch" "$rc" "$*"
                TOTAL_FAIL=$((TOTAL_FAIL + 1))
            fi
        fi
    }

    # Phase 1: Start securityd -> write sentinel -> inspect raw DB bytes
    if start_secd; then
        run_probe --kc-write
        stop_secd
    fi

    # Phase 2: Restart securityd -> verify persistence + update + delete + concurrent writes
    if start_secd; then
        run_probe --kc-verify
        stop_secd
    fi

    # Phase 3: Trust, Crypto, TLS 1.3, and Upstream Dylibs
    run_probe --crypto-trust-dylibs "$sysroot"

    cleanup_arch
    trap - EXIT INT TERM
}

for a in $ARCHES; do
    run_arch "$a"
done

echo "============================================================"
echo "P8-NET-1 GATE SUMMARY: PASSES=$TOTAL_PASS FAILS=$TOTAL_FAIL"
echo "============================================================"
[ "$TOTAL_FAIL" -eq 0 ]
