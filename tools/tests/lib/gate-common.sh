#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# gate-common.sh -- Canonical shared library for EdenOS verification gates.
# Source this from any gate script under tools/tests/:
#
#   . "$(dirname -- "$0")/lib/gate-common.sh"   # or ../lib/gate-common.sh
#   gate_init "MY-GATE-ID" "$@"
#
# Provides:
#   - Standard CLI parsing: --arch <arm64|amd64|both>, --host-only
#   - Canonical paths: GATE_ROOT, GATE_BUILD, GATE_COORD, GATE_TC, GATE_OUT
#   - Stale-safe build lock: gate_acquire_lock / gate_release_lock
#   - Per-arch toolchain vars: gate_arch_vars <arm64|amd64>
#   - Mandatory hygiene: gate_verify_bin <arm64|amd64> <binary>
#   - Mandatory static check: gate_verify_code <files...>
#   - Serial crash scanner: gate_assert_serial_clean <serial.log>
#   - Differential oracle wrapper: gate_diff_host <probe.c> <host.out> [flags...]
#                                  gate_diff_compare <host.out> <eden.out> [label]

for _p in /usr/local/bin /opt/homebrew/bin /usr/bin /bin /usr/sbin /sbin; do
    [ -d "$_p" ] && case ":$PATH:" in *":$_p:"*) ;; *) PATH="$_p:$PATH" ;; esac
done
export PATH

GATE_ID="EDEN-GATE"
GATE_ARCH_MODE="both"
GATE_ARCHES="arm64 amd64"
GATE_HOST_ONLY=0
GATE_ROOT=""
GATE_BUILD=""
GATE_COORD=""
GATE_TC=""
GATE_LOCK=""
GATE_OUT=""

gate_die() {
    echo "GATE-FAIL [${GATE_ID}]: $*" >&2
    exit 1
}

gate_info() {
    echo "=== [${GATE_ID}] $* ==="
}

gate_init() {
    GATE_ID="$1"
    shift || true

    GATE_ARCH_MODE="both"
    GATE_HOST_ONLY=0
    while [ "$#" -gt 0 ]; do
        case "$1" in
            --arch)
                [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
                GATE_ARCH_MODE="$2"
                shift 2
                ;;
            --arch=*)
                GATE_ARCH_MODE="${1#--arch=}"
                shift
                ;;
            --host-only)
                GATE_HOST_ONLY=1
                shift
                ;;
            -h|--help)
                echo "Usage: $0 [--arch arm64|amd64|both] [--host-only]"
                exit 0
                ;;
            *)
                gate_die "Unknown argument: $1 (expected --arch arm64|amd64|both | --host-only)"
                ;;
        esac
    done

    case "$GATE_ARCH_MODE" in
        arm64) GATE_ARCHES="arm64" ;;
        amd64) GATE_ARCHES="amd64" ;;
        both)  GATE_ARCHES="arm64 amd64" ;;
        *)     gate_die "Unknown --arch: $GATE_ARCH_MODE (use arm64|amd64|both)" ;;
    esac

    # Locate repo root from git or script location.
    if GATE_ROOT=$(git rev-parse --show-toplevel 2>/dev/null); then
        :
    else
        GATE_ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
    fi
    _build_cand="${EDEN_BUILD_DIR:-$GATE_ROOT/../build}"
    if [ -d "$_build_cand" ]; then
        GATE_BUILD=$(CDPATH= cd -- "$_build_cand" && pwd -P)
    else
        GATE_BUILD="$_build_cand"
    fi
    GATE_COORD="${EDEN_COORD_DIR:-$GATE_ROOT/../coord}"

    GATE_TC="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
    [ -x "$GATE_TC/usr/bin/clang" ] || \
        GATE_TC="$GATE_BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
    if [ ! -d "$GATE_COORD" ]; then
        if ! mkdir -p "$GATE_COORD" 2>/dev/null; then
            GATE_COORD="$GATE_BUILD/.coord"
            if ! mkdir -p "$GATE_COORD" 2>/dev/null; then
                GATE_COORD="${TMPDIR:-/tmp}/eden-coord"
                mkdir -p "$GATE_COORD"
            fi
        fi
    fi
    if [ "${GATE_REQUIRE_TC:-1}" != "0" ]; then
        [ -x "$GATE_TC/usr/bin/clang" ] || gate_die "EdenOS clang not found in $GATE_TC"
    fi

    GATE_LOCK="${EDEN_BUILDLOCK:-$GATE_COORD/buildlock}"
    GATE_OUT="${GATE_OUT:-/tmp/eden-gate-${GATE_ID}}"
    mkdir -p "$GATE_OUT"
}

gate_acquire_lock() {
    mkdir -p "$(dirname -- "$GATE_LOCK")"
    while ! mkdir "$GATE_LOCK" 2>/dev/null; do
        _owner_pid=$(awk '{print $2; exit}' "$GATE_LOCK/owner" 2>/dev/null || true)
        if [ -n "$_owner_pid" ] && ! kill -0 "$_owner_pid" 2>/dev/null; then
            rm -rf "$GATE_LOCK"
            continue
        fi
        sleep 2
    done
    printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$GATE_LOCK/owner"
    trap 'rm -rf "$GATE_LOCK"' EXIT INT TERM
}

gate_release_lock() {
    rm -rf "$GATE_LOCK"
    trap - EXIT INT TERM
}

# Sets: EDEN_ARCH, EDEN_TRIPLE, EDEN_SYSROOT, EDEN_SDK, EDEN_CFLAGS, EDEN_LDFLAGS
gate_arch_vars() {
    _a="$1"
    case "$_a" in
        arm64)
            EDEN_ARCH="arm64"
            EDEN_TRIPLE="aarch64-apple-darwin"
            EDEN_SYSROOT="${GATE_SYSROOT_ARM64:-$GATE_BUILD/sysroot-${EDEN_ARCH}}"
            EDEN_SDK="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
            EDEN_CFLAGS="-target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 -isysroot $EDEN_SYSROOT"
            ;;
        amd64|x86_64)
            EDEN_ARCH="amd64"
            EDEN_TRIPLE="x86_64-apple-darwin"
            EDEN_SYSROOT="${GATE_SYSROOT_AMD64:-$GATE_BUILD/sysroot-${EDEN_ARCH}}"
            EDEN_SDK="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
            EDEN_CFLAGS="-target x86_64-apple-darwin -arch x86_64 -march=penryn -mno-avx -mno-avx2 -mno-fma -mmacosx-version-min=10.15 -isysroot $EDEN_SYSROOT"
            ;;
        *)
            gate_die "gate_arch_vars: unsupported arch '$_a'"
            ;;
    esac
    EDEN_LDFLAGS="-isysroot $EDEN_SYSROOT -L$EDEN_SYSROOT/usr/lib -F$EDEN_SYSROOT/System/Library/Frameworks"
}

gate_verify_bin() {
    _arch="$1"
    _bin="$2"
    sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_bin" || gate_die "verify-bin failed: $_arch $_bin"
}

gate_verify_code() {
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" "$@" || gate_die "verify-code failed"
}

gate_assert_serial_clean() {
    _log="$1"
    [ -f "$_log" ] || gate_die "Serial log missing: $_log"
    if grep -E -q 'panic\(|Kernel Panic|Debugger called|SIGSEGV|EXC_BAD_ACCESS|EXC_BAD_INSTRUCTION|EXC_CRASH|corpse|EDEN_ASSERT_FAIL' "$_log"; then
        echo "=== FATAL MARKERS IN $_log ===" >&2
        grep -E -n 'panic\(|Kernel Panic|Debugger called|SIGSEGV|EXC_BAD_ACCESS|EXC_BAD_INSTRUCTION|EXC_CRASH|corpse|EDEN_ASSERT_FAIL' "$_log" | head -n 20 >&2
        gate_die "Fatal crash/panic/assertion marker detected in $_log"
    fi
}

gate_is_aqua_session() {
    sh "$GATE_ROOT/tools/tests/diff-oracle.sh" is-aqua
}

gate_oracle_cache_dir() {
    printf '%s\n' "${EDEN_ORACLE_CACHE_DIR:-$GATE_BUILD/oracle-cache}"
}

gate_diff_host() {
    _has_cache_key=0
    case "${1:-}" in
        --cache-key|--cache-key=*) _has_cache_key=1 ;;
    esac
    if [ "$_has_cache_key" -eq 0 ] && [ -n "${GATE_ORACLE_CACHE_KEY:-}" ]; then
        EDEN_BUILD_DIR="$GATE_BUILD" sh "$GATE_ROOT/tools/tests/diff-oracle.sh" run-host \
            --cache-key "$GATE_ORACLE_CACHE_KEY" "$@" || gate_die "host oracle failed"
    else
        EDEN_BUILD_DIR="$GATE_BUILD" sh "$GATE_ROOT/tools/tests/diff-oracle.sh" run-host "$@" || gate_die "host oracle failed"
    fi
}

gate_diff_host_cached() {
    _key="$1"
    shift || gate_die "gate_diff_host_cached requires <cache-key> <probe> <out-log> [-- flags...]"
    gate_diff_host --cache-key "$_key" "$@"
}

gate_diff_compare() {
    sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare "$@" || gate_die "host-vs-Eden diff mismatch"
}
