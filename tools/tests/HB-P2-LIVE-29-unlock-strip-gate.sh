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

WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/hb-p2-live29.XXXXXX")
IMG_DIR="$WORKDIR/img"
SERIAL="$GATE_OUT/serial-${ARCH}.log"
QMP_PREFIX="$WORKDIR/qmp"
cleanup() {
    rm -rf "$WORKDIR"
}
trap cleanup EXIT INT TERM
mkdir -p "$IMG_DIR"
rm -f "$SERIAL"
mkfifo "${QMP_PREFIX}.in" "${QMP_PREFIX}.out"

gate_info "Booting $ARCH desktop for live lock/unlock status-strip verification"
python3 - "$GATE_ROOT" "$ARCH" "$EDEN_SYSROOT" "$IMG_DIR" "$SERIAL" "$QMP_PREFIX" <<'PY'
import os, re, subprocess, sys, time

root, arch, sysroot_dir, img_dir, serial_log, qmp_prefix = sys.argv[1:7]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

vm_env = os.environ.copy()
vm_env["EDEN_SYSROOT_ARM64"] = sysroot_dir
cmd = [
    "sh", os.path.join(root, "tools/qemu/eden-desktop.sh"),
    "--arch", arch,
    "--autologin",
    "--headless",
    "--preset", "1280x800",
    "--hidpi", "1",
    "--no-audio",
    "--img-dir", img_dir,
    "--qmp", f"pipe:{qmp_prefix}",
    "--serial-log", serial_log,
]
proc = subprocess.Popen(cmd, env=vm_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def read_serial():
    if not os.path.exists(serial_log):
        return ""
    with open(serial_log, "r", errors="replace") as f:
        return f.read()

def wait_serial(pattern, timeout=90.0, start_pos=0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        txt = read_serial()[start_pos:]
        m = re.search(pattern, txt)
        if m:
            return m, txt
        time.sleep(0.4)
    raise RuntimeError(f"Timed out waiting for serial pattern: {pattern}")

qmp = None
try:
    qmp = QMPDriver.connect_pipe(qmp_prefix)
    wait_serial(r"W6SKY .* create wid=\d+ bounds=0,168,800,632", timeout=90.0)
    time.sleep(3.0)

    # Lock screen with Ctrl+Cmd+Q
    qmp.ctrl_cmd_q()
    time.sleep(4.0)

    # Unlock by typing password "eden" + Enter
    qmp.type_text("eden\n")
    time.sleep(5.0)

    # Focus Alacritty and dump /tmp/systemuiserver.log to console
    qmp.click(300, 400)
    time.sleep(0.6)
    mark = len(read_serial())
    qmp.type_text('echo "SUILOG_BEGIN" >/dev/console; cat /tmp/systemuiserver.log >/dev/console; echo "SUILOG_END" >/dev/console\n')
    m_log, _ = wait_serial(r"SUILOG_BEGIN[\s\S]*?SUILOG_END", timeout=25.0, start_pos=mark)
    suilog = m_log.group(0)

    if "SYSTEMUISERVER: ready" not in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Missing 'SYSTEMUISERVER: ready' in /tmp/systemuiserver.log")
    if "SYSTEMUISERVER: shielded for lock screen (kept strip alive" not in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Missing lock-shield keep-alive marker in /tmp/systemuiserver.log")
    if "SYSTEMUISERVER: restored top bar after unlock (rendered before order-above" not in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Missing unlock render-before-order-above marker in /tmp/systemuiserver.log")
    if "ordered out wid=" in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Regression: SystemUIServer still ordered out status strip on lock")
finally:
    if qmp is not None:
        try:
            qmp.quit()
            qmp.close()
        except Exception:
            pass
    proc.terminate()
    try:
        proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        proc.kill()
PY

gate_assert_serial_clean "$SERIAL"
echo "PASS: P2-LIVE-29-UNLOCK-STRIP ($ARCH live lock/unlock verified, FAILS=0)"
