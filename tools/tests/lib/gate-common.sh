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
#   - Desktop VM image with test files added:
#                                  gate_vm_image <img-dir> <host-file>:</guest/path>...
#                                  then use lib/eden_vm.py to start and drive the VM
#   - Differential oracle wrapper: gate_diff_host <probe.c> <host.out> [flags...]
#                                  gate_diff_compare <host.out> <eden.out> [label]

# Keep the caller's PATH order first; append host fallbacks only.
export PATH="${PATH:+$PATH:}/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

# Source the one QEMU/firmware selector shared by all tools.
_gc_root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
while [ "$_gc_root" != "/" ] && [ ! -f "$_gc_root/tools/lib/qemu.sh" ]; do
    _gc_root=$(dirname -- "$_gc_root")
done
. "$_gc_root/tools/lib/qemu.sh"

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
    GATE_BUILD=$(CDPATH= cd -- "$GATE_ROOT/../build" && pwd -P)
    GATE_COORD="$GATE_ROOT/../coord"
    mkdir -p "$GATE_COORD"

    GATE_TC="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
    [ -x "$GATE_TC/usr/bin/clang" ] || \
        GATE_TC="$GATE_BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
    [ -x "$GATE_TC/usr/bin/clang" ] || gate_die "EdenOS clang not found in $GATE_TC"

    GATE_LOCK="$GATE_COORD/buildlock"
    GATE_OUT="${GATE_OUT:-/tmp/eden-gate-${GATE_ID}}"
    mkdir -p "$GATE_OUT"
}

gate_acquire_lock() {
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
            EDEN_SYSROOT="$GATE_BUILD/sysroot-arm64"
            EDEN_SDK="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
            EDEN_CFLAGS="-target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 -isysroot $EDEN_SYSROOT"
            ;;
        amd64|x86_64)
            EDEN_ARCH="amd64"
            EDEN_TRIPLE="x86_64-apple-darwin"
            EDEN_SYSROOT="$GATE_BUILD/sysroot-amd64"
            EDEN_SDK="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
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

gate_diff_host() {
    sh "$GATE_ROOT/tools/tests/diff-oracle.sh" run-host "$@" || gate_die "host oracle failed"
}

gate_diff_compare() {
    sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare "$@" || gate_die "host-vs-Eden diff mismatch"
}

# Makes an arm64 desktop image in <img-dir> from a copy of the sysroot, with test
# files added. The sysroot is $EDEN_SYSROOT_ARM64 or ../build/sysroot-arm64, the
# screen is $GATE_VM_SIZE at $GATE_VM_HIDPI (1280x800 at 1); eden_vm.py uses the same.
# Runs in a subshell so the build lock and the copy are gone on every exit path.
# gate_dock_probe OUT: build the arm64 guest program that eden_vm.py waits with.
gate_dock_probe() {
    _sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" \
        --target=aarch64-apple-darwin --sysroot="$_sdk" -mmacosx-version-min=10.15 -O2 \
        -Wno-incompatible-sysroot -I"$GATE_ROOT/CoreServices/SkyLightServer" \
        -I"$GATE_ROOT/CoreServices/Dock" -o "$1" "$GATE_ROOT/tools/tests/lib/dock_window.c" -lSystem ||
        gate_die "Could not build the Dock window probe"
}

gate_vm_image() (
    _img="$1"
    shift
    _src="${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}"
    _stage="$_img/stage-sysroot"
    [ -d "$_src/System/Library" ] || gate_die "No arm64 sysroot at $_src"
    mkdir -p "$_img"
    gate_acquire_lock
    trap 'rm -rf "$_stage" "$GATE_LOCK"' EXIT
    trap 'exit 143' INT TERM
    rm -rf "$_stage"
    cp -cR "$_src" "$_stage" 2>/dev/null || {
        rm -rf "$_stage"
        cp -R "$_src" "$_stage" || gate_die "Could not copy $_src"
    }
    gate_dock_probe "$_img/eden_dock_window"
    for _pair in "$_img/eden_dock_window:/usr/local/bin/eden_dock_window" "$@"; do
        _dst="$_stage${_pair#*:}"
        mkdir -p "$(dirname -- "$_dst")" && cp "${_pair%%:*}" "$_dst" || gate_die "Could not add $_pair"
    done
    EDEN_SYSROOT_ARM64="$_stage" sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
        --arch arm64 --autologin --headless --no-audio \
        --preset "${GATE_VM_SIZE:-1280x800}" --hidpi "${GATE_VM_HIDPI:-1}" \
        --img-dir "$_img" --prepare-img >"$_img/prepare-img.log" 2>&1 || {
        tail -n 30 "$_img/prepare-img.log" >&2
        gate_die "Could not make the desktop image"
    }
    echo "${GATE_VM_SIZE:-1280x800} ${GATE_VM_HIDPI:-1}" >"$_img/vm-mode"
)
