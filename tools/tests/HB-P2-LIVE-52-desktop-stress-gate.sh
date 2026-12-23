#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-52-desktop-stress-gate.sh -- Nightly arm64 desktop stress gate (P2-LIVE-52).
#
# Modes:
#   --self-test: host-only verification (zero QEMU/VM). Compiles the watchdog for
#       macOS host + EdenOS arm64 + EdenOS amd64, runs verify-bin.sh on both guest
#       binaries, runs watchdog --selftest on host, and runs desktop_stress_driver.py
#       --self-test (clean + panic/crash/lost_shell/hang fault injection).
#   --arch arm64 [--duration <sec>] [--host-load-workers <n>]: full nightly arm64
#       desktop stress run (default 600s) under host CPU load, preserving serial.log
#       and panic_capture.py all-CPU backtrace on failure.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
DURATION=600
HOST_LOAD_WORKERS=2
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --self-test)
            SELF_TEST=1
            shift
            ;;
        --duration)
            [ "$#" -ge 2 ] || gate_die "--duration requires seconds"
            DURATION="$2"
            shift 2
            ;;
        --duration=*)
            DURATION="${1#--duration=}"
            shift
            ;;
        --host-load-workers)
            [ "$#" -ge 2 ] || gate_die "--host-load-workers requires a count"
            HOST_LOAD_WORKERS="$2"
            shift 2
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        --host-only)
            SELF_TEST=1
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--self-test] [--arch arm64] [--duration <sec>] [--host-load-workers <n>]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P2-LIVE-52-desktop-stress" --arch both --host-only
else
    gate_init "P2-LIVE-52-desktop-stress" --arch "$ARCH_ARG"
fi

WATCHDOG_SRC="$GATE_ROOT/tools/tests/unittests/desktop/p2_live52_stress_watchdog.c"
DRIVER_PY="$GATE_ROOT/tools/tests/desktop-e2e/desktop_stress_driver.py"
LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"
SDK_EDEN="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
[ -f "$WATCHDOG_SRC" ] || gate_die "missing watchdog source: $WATCHDOG_SRC"
[ -f "$DRIVER_PY" ] || gate_die "missing driver script: $DRIVER_PY"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-52.XXXXXX")
SLOT=""
QEMU_PID=""

cleanup() {
    _rc=$?
    if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
        kill -TERM "$QEMU_PID" 2>/dev/null || true
        _w=0
        while [ "$_w" -lt 20 ] && kill -0 "$QEMU_PID" 2>/dev/null; do
            sleep 0.2
            _w=$((_w + 1))
        done
        kill -KILL "$QEMU_PID" 2>/dev/null || true
        wait "$QEMU_PID" 2>/dev/null || true
    fi
    [ -z "$SLOT" ] || rm -rf "${GATE_COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${TMP_RUN:?}"
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

compile_guest_watchdog() {
    _arch="$1"
    _out="$2"
    gate_arch_vars "$_arch"
    case "$_arch" in
        arm64)
            _tflags="--target=arm64-apple-macos11.0"
            ;;
        amd64)
            _tflags="--target=x86_64-apple-macos11.0 -march=penryn -mno-avx -mno-avx2 -mno-fma"
            ;;
        *)
            gate_die "unsupported guest arch: $_arch"
            ;;
    esac
    # shellcheck disable=SC2086
    "$GATE_TC/usr/bin/clang" $_tflags --sysroot="$SDK_EDEN" \
        --ld-path="$GATE_TC/usr/bin/ld64" -O2 -std=c17 -Wall -Wextra \
        -I"$GATE_ROOT/include" -I"$GATE_ROOT/Kernel/Extensions/IOAudioFamily" \
        "$WATCHDOG_SRC" -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" -lSystem \
        -o "$_out" || gate_die "failed to compile $_arch watchdog"
    gate_verify_bin "$_arch" "$_out"
}

if [ "$SELF_TEST" -eq 1 ]; then
    gate_info "Step 1: Compile watchdog for host + arm64 + amd64 and run verify-bin.sh"
    HOST_CLANG=$(command -v clang || echo /usr/bin/clang)
    HOST_WD="$TMP_RUN/watchdog-host"
    "$HOST_CLANG" -O2 -std=c17 -Wall -Wextra \
        -I"$GATE_ROOT/include" -I"$GATE_ROOT/Kernel/Extensions/IOAudioFamily" \
        "$WATCHDOG_SRC" -o "$HOST_WD" || gate_die "failed to compile host watchdog"
    echo "CHECK watchdog-host-compile: PASS"

    compile_guest_watchdog arm64 "$TMP_RUN/watchdog-arm64"
    echo "CHECK watchdog-arm64-verify-bin: PASS"

    compile_guest_watchdog amd64 "$TMP_RUN/watchdog-amd64"
    echo "CHECK watchdog-amd64-verify-bin: PASS"

    gate_info "Step 2: Run host watchdog --selftest"
    "$HOST_WD" --selftest || gate_die "host watchdog --selftest failed"
    echo "CHECK watchdog-host-selftest: PASS"

    gate_info "Step 3: Run desktop_stress_driver.py --self-test (clean + 4 fault modes)"
    python3 "$DRIVER_PY" --self-test --evidence-dir "$TMP_RUN/selftest-evidence" \
        || gate_die "desktop_stress_driver.py --self-test failed"
    echo "CHECK driver-selftest-all-detectors: PASS"

    echo "CHECK p2-live-52-self-test: PASS"
    gate_info "PASS"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live desktop stress gate runs on --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"

gate_info "Step 1: Compile & verify arm64 stress watchdog"
WD_ARM="$TMP_RUN/watchdog-arm64"
compile_guest_watchdog arm64 "$WD_ARM"
echo "CHECK watchdog-arm64-verify-bin: PASS"

gate_info "Step 2: Acquire boot slot and launch arm64 HVF desktop VM"
_tries=0
while [ -z "$SLOT" ]; do
    for _i in ${BOOT_SLOTS:-1 2}; do
        if mkdir "$GATE_COORD/bootslot.$_i" 2>/dev/null; then
            SLOT="$_i"
            break
        fi
    done
    [ -n "$SLOT" ] || {
        _tries=$((_tries + 1))
        [ "$_tries" -lt 300 ] || gate_die "timed out waiting for boot slot"
        sleep 2
    }
done
printf 'P2-LIVE-52 %s stress\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

gate_arch_vars arm64
QMP_PREFIX="$TMP_RUN/qmp"
mkfifo "${QMP_PREFIX}.in" "${QMP_PREFIX}.out"
SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
STAGE_SYSROOT="$TMP_RUN/sysroot-arm64"
IMG_DIR="$TMP_RUN/img"
EVIDENCE_DIR="${EDEN_P2_LIVE_52_EVIDENCE_DIR:-$GATE_BUILD/evidence/p2-live52-stress-arm64}"
KERNEL_BIN="$EDEN_SYSROOT/System/Library/Kernels/kernel"
KEXTS_DIR="$EDEN_SYSROOT/System/Library/Extensions"

# Stage an isolated APFS CoW sysroot copy with the stress watchdog LaunchDaemon
if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi
mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons"
cp "$WD_ARM" "$STAGE_SYSROOT/usr/local/bin/p2-live52-watchdog"
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live52-watchdog"
WD_DUR=$((DURATION + 300))
cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.p2-live52-watchdog.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.p2-live52-watchdog</string>
	<key>ProgramArguments</key>
	<array>
		<string>/usr/local/bin/p2-live52-watchdog</string>
		<string>--run</string>
		<string>--duration</string>
		<string>${WD_DUR}</string>
		<string>--interval</string>
		<string>2000</string>
	</array>
	<key>StandardOutPath</key>
	<string>/dev/console</string>
	<key>StandardErrorPath</key>
	<string>/dev/console</string>
	<key>RunAtLoad</key>
	<true/>
</dict>
</plist>
PLIST

EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" EDEN_QEMU_REL_MOUSE=1 \
sh "$LAUNCHER" --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --qmp "pipe:$QMP_PREFIX" --serial-log "$SERIAL_LOG" \
    > "$QEMU_LOG" 2>&1 </dev/null &
QEMU_PID=$!

gate_info "Step 3: Drive ${DURATION}s desktop stress with ${HOST_LOAD_WORKERS} host CPU workers"
if ! python3 "$DRIVER_PY" \
    --qmp "pipe:$QMP_PREFIX" \
    --serial "$SERIAL_LOG" \
    --duration "$DURATION" \
    --host-load-workers "$HOST_LOAD_WORKERS" \
    --evidence-dir "$EVIDENCE_DIR" \
    --kernel "$KERNEL_BIN" \
    --kexts "$KEXTS_DIR"; then
    [ -f "$QEMU_LOG" ] && tail -n 30 "$QEMU_LOG" >&2 || true
    gate_die "desktop stress run failed (evidence preserved in $EVIDENCE_DIR)"
fi

if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
    kill -TERM "$QEMU_PID" 2>/dev/null || true
    wait "$QEMU_PID" 2>/dev/null || true
fi
QEMU_PID=""

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics-and-crashes: PASS"
echo "CHECK p2-live-52-desktop-stress: PASS"
gate_info "PASS"
