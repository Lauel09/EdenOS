#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-29-unlock-strip-gate.sh -- P2-LIVE-29 SystemUIServer post-unlock
# status strip gate (eliminates bare fallback clock flash after Ctrl+Cmd+Q -> unlock).
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-29-unlock-strip-gate.sh --self-test
#   sh tools/tests/HB-P2-LIVE-29-unlock-strip-gate.sh --arch arm64
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
PASS_ARGS=""
for arg in "$@"; do
    case "$arg" in
        --self-test)
            SELF_TEST=1
            ;;
        *)
            PASS_ARGS="$PASS_ARGS $arg"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P2-LIVE-29-UNLOCK-STRIP" --arch both
else
    # shellcheck disable=SC2086
    gate_init "P2-LIVE-29-UNLOCK-STRIP" $PASS_ARGS
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/systemuiserver/p2_live29_unlock_strip_test.c"
LOCK_HDR="$GATE_ROOT/CoreServices/SystemUIServer/StatusStripLockState.h"
SUI_SRC="$GATE_ROOT/CoreServices/SystemUIServer/SystemUIServer.m"

# 1. Host ASan/UBSan unit test (proves pre-fix failure + post-fix invariants) + static checks
gate_info "Running P2-LIVE-29 host ASan/UBSan unit test"
gate_verify_code --asan "$UNIT_SRC"
gate_info "Running static analysis on StatusStripLockState.h and SystemUIServer.m"
gate_verify_code "$LOCK_HDR" "$SUI_SRC"

# 2. Source-level wiring assertions
gate_info "Checking StatusStripLockState wiring in SystemUIServer.m"
grep -q '#include "StatusStripLockState.h"' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing #include \"StatusStripLockState.h\""
grep -q 'sui_lock_transition(' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing sui_lock_transition() call"
grep -q 'sui_lock_input_allowed(' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing sui_lock_input_allowed() guards"
grep -q 'kept strip alive' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing lock-shield keep-alive log marker"
grep -q 'rendered before order-above' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing unlock render-before-order-above log marker"

# 3. Binary hygiene on all requested architectures
for arch in $GATE_ARCHES; do
    gate_arch_vars "$arch"
    SUI_BIN="$EDEN_SYSROOT/System/Library/CoreServices/SystemUIServer"
    [ -f "$SUI_BIN" ] || gate_die "Missing $arch SystemUIServer binary: $SUI_BIN"
    gate_info "Verifying $arch SystemUIServer binary hygiene"
    gate_verify_bin "$arch" "$SUI_BIN"
done

if [ "$SELF_TEST" -eq 1 ] || [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS: P2-LIVE-29-UNLOCK-STRIP self-test (FAILS=0)"
    exit 0
fi

# 4. Live arm64 VM nightly path (Ctrl+Cmd+Q lock -> eden unlock -> verify no bare-clock flash)
ARCH="arm64"
for arch in $GATE_ARCHES; do
    ARCH="$arch"
    break
done
gate_arch_vars "$ARCH"

IMG="$GATE_BUILD/images/edenos-${ARCH}.img"
[ -f "$IMG" ] || gate_die "Missing disk image for $ARCH: $IMG"

SERIAL="$GATE_OUT/serial-${ARCH}.log"
QMP_SOCK="$GATE_OUT/qmp-${ARCH}.sock"
rm -f "$SERIAL" "$QMP_SOCK"

gate_info "Booting $ARCH desktop for live lock/unlock status-strip verification"
python3 - "$GATE_ROOT" "$ARCH" "$SERIAL" "$QMP_SOCK" <<'PY'
import json, os, socket, subprocess, sys, time

root, arch, serial_log, qmp_sock = sys.argv[1:5]
cmd = [
    "sh", os.path.join(root, "tools/qemu/eden-desktop.sh"),
    "--arch", arch,
    "--autologin",
    "--serial-log", serial_log,
    "--qmp-sock", qmp_sock,
    "--headless",
]
proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def qmp_connect(path, timeout=90):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(path):
            try:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.connect(path)
                s.settimeout(5.0)
                s.recv(4096)
                s.sendall(b'{"execute":"qmp_capabilities"}\n')
                s.recv(4096)
                return s
            except OSError:
                pass
        time.sleep(0.5)
    raise RuntimeError("QMP socket did not come up")

def qmp_send_keys(sock, keys):
    payload = {
        "execute": "send-key",
        "arguments": {"keys": [{"type": "qcode", "data": k} for k in keys]},
    }
    sock.sendall((json.dumps(payload) + "\n").encode("utf-8"))
    sock.recv(4096)

def wait_serial(needle, timeout=90):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(serial_log):
            with open(serial_log, "r", errors="replace") as f:
                data = f.read()
            if needle in data:
                return data
        time.sleep(0.5)
    raise RuntimeError(f"Timed out waiting for serial marker: {needle}")

try:
    qmp = qmp_connect(qmp_sock, timeout=90)
    wait_serial("SYSTEMUISERVER: ready", timeout=90)
    time.sleep(2.0)

    # Lock screen with Ctrl+Cmd+Q
    qmp_send_keys(qmp, ["ctrl", "meta_l", "q"])
    wait_serial("SYSTEMUISERVER: shielded for lock screen (kept strip alive", timeout=30)
    time.sleep(1.0)

    # Unlock by typing password "eden" + Enter
    for ch in "eden":
        qmp_send_keys(qmp, [ch])
        time.sleep(0.12)
    qmp_send_keys(qmp, ["ret"])
    data = wait_serial(
        "SYSTEMUISERVER: restored top bar after unlock (rendered before order-above",
        timeout=30,
    )
    if "ordered out wid=" in data:
        raise RuntimeError("Regression: SystemUIServer still ordered out status strip on lock")
finally:
    proc.terminate()
    try:
        proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        proc.kill()
PY

gate_assert_serial_clean "$SERIAL"
echo "PASS: P2-LIVE-29-UNLOCK-STRIP ($ARCH live lock/unlock verified, FAILS=0)"
