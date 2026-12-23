#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-63-menubar-dispatch-gate.sh — Verify SystemUIServer menu bar action
# dispatch (File -> Open..., Edit -> Copy, File -> Close Window) to frontmost
# unmodified Hex Fiend 2.18.1 on arm64 HVF, plus host ASan/UBSan unit tests.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "p1-live-63-menubar-dispatch" "$@"

if [ "$GATE_ARCH_MODE" != "arm64" ]; then
    gate_die "P1-LIVE-63 live HVF gate supports --arch arm64 only (got $GATE_ARCH_MODE)"
fi

gate_arch_vars "arm64"
ROOT="$GATE_ROOT"
ARCH="$EDEN_ARCH"
SYSROOT_DIR="$EDEN_SYSROOT"

FAILS=0
check() {
    key="$1"
    val="$2"
    printf 'CHECK %s: %s\n' "$key" "$val"
    case "$val" in
        FAIL*) FAILS=$((FAILS + 1)) ;;
    esac
}

# 1. Host ASan/UBSan unit test for MenuActionDispatch.h
gate_info "Running host ASan/UBSan unit test for MenuActionDispatch.h"
UNIT_SRC="$ROOT/tools/tests/unittests/systemuiserver/p1_live63_menu_dispatch_test.c"
if sh "$ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC"; then
    check "host-unit-asan" "PASS"
else
    check "host-unit-asan" "FAIL"
fi

# 2. Verify Hex Fiend.app is present in sysroot
HEX_FIEND_BIN="$SYSROOT_DIR/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend"
if [ ! -x "$HEX_FIEND_BIN" ]; then
    gate_die "Hex Fiend.app binary missing from sysroot: $HEX_FIEND_BIN"
fi

# 3. Build temporary arm64 desktop image
WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/hb-p1-live63.XXXXXX")
IMG_DIR="$WORKDIR/img"
SERIAL_LOG="$WORKDIR/serial.log"
QMP_PREFIX="$WORKDIR/qmp"
cleanup() {
    rm -rf "$WORKDIR"
}
trap cleanup EXIT INT TERM

gate_info "Booting $ARCH HVF VM via eden-desktop.sh and exercising SystemUIServer menu bar dispatch on Hex Fiend"
mkdir -p "$IMG_DIR"
mkfifo "${QMP_PREFIX}.in" "${QMP_PREFIX}.out"

set +e
python3 - "$ROOT" "$ARCH" "$SYSROOT_DIR" "$IMG_DIR" "$SERIAL_LOG" "$QMP_PREFIX" <<'PYEOF'
import os
import re
import subprocess
import sys
import time

root, arch, sysroot_dir, img_dir, serial_log, qmp_prefix = sys.argv[1:7]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

vm_env = os.environ.copy()
vm_env["EDEN_SYSROOT_ARM64"] = sysroot_dir
vm_cmd = [
    "sh",
    os.path.join(root, "tools", "qemu", "eden-desktop.sh"),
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
proc = subprocess.Popen(vm_cmd, env=vm_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def read_serial():
    if not os.path.exists(serial_log):
        return ""
    with open(serial_log, "r", errors="replace") as f:
        return f.read()

def wait_for(pattern, timeout=60.0, start_pos=0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        txt = read_serial()[start_pos:]
        m = re.search(pattern, txt)
        if m:
            return m, txt
        time.sleep(0.4)
    return None, read_serial()[start_pos:]

def report(key, ok, detail=""):
    status = "PASS" if ok else "FAIL"
    if detail:
        print(f"CHECK {key}: {status} ({detail})", flush=True)
    else:
        print(f"CHECK {key}: {status}", flush=True)
    return ok

all_ok = True
q = None
try:
    q = QMPDriver.connect_pipe(qmp_prefix)
    m_boot, _ = wait_for(r"W6SKY .* create wid=\d+ bounds=0,168,800,632", timeout=70.0)
    if not report("desktop-boot", m_boot is not None):
        sys.exit(1)
    time.sleep(2.0)

    # Focus Alacritty directly (bounds=0,168,800,632)
    q.click(300, 400)
    time.sleep(0.5)

    # Launch unmodified Hex Fiend and dump /tmp/systemuiserver.ready once Hex Fiend is frontmost
    mark_launch = len(read_serial())
    q.type_text('(sleep 8; echo "SUI_READY_BEGIN"; cat /tmp/systemuiserver.ready; echo "SUI_READY_END") >/dev/console 2>&1 &\n')
    time.sleep(0.3)
    q.type_text('"/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend" >/dev/console 2>&1 &\n')

    m_hf, launch_txt = wait_for(r"W6SKY \d+ create wid=(\d+) bounds=(\d+),(\d+),(\d+),(\d+)", timeout=30.0, start_pos=mark_launch)
    hf_wid = m_hf.group(1) if m_hf else ""
    all_ok &= report("hexfiend-launch", m_hf is not None, f"wid={hf_wid}" if hf_wid else "no window")
    if not m_hf:
        sys.exit(1)

    # Click inside Hex Fiend's window to ensure it is frontmost and holds keyboard focus
    hf_x = int(m_hf.group(2)) + int(m_hf.group(4)) // 2
    hf_y = int(m_hf.group(3)) + int(m_hf.group(5)) // 2
    time.sleep(1.0)
    q.click(hf_x, hf_y)
    time.sleep(0.8)

    m_ready, ready_txt = wait_for(r"SUI_READY_BEGIN[\s\S]*?SUI_READY_END", timeout=20.0, start_pos=mark_launch)
    ready_block = m_ready.group(0) if m_ready else ""
    m_file = re.search(r"menubar\[2\]=File\s+cx=(\d+)", ready_block)
    m_edit = re.search(r"menubar\[3\]=Edit\s+cx=(\d+)", ready_block)
    x_file = int(m_file.group(1)) if m_file else 120
    x_edit = int(m_edit.group(1)) if m_edit else 154
    all_ok &= report("menubar-ready", bool(m_file and m_edit), f"File_cx={x_file} Edit_cx={x_edit}")

    # (a) Click File -> Open... and verify W10FilePanel opens (new window created)
    mark_open = len(read_serial())
    q.click(x_file, 14)
    time.sleep(0.7)
    q.click(x_file + 20, 97)
    m_panel, open_txt = wait_for(r"W6SKY \d+ create wid=(\d+) bounds=\d+,\d+,\d+,\d+", timeout=10.0, start_pos=mark_open)
    panel_wid = m_panel.group(1) if m_panel else ""
    all_ok &= report("file-open-panel", m_panel is not None, f"panel_wid={panel_wid}" if panel_wid else "no panel window")
    time.sleep(0.8)

    # Dismiss open panel with Escape so Hex Fiend main window is active again
    q.tap_key("esc")
    time.sleep(1.0)

    # (b) Click Edit -> Copy
    q.click(x_edit, 14)
    time.sleep(0.7)
    q.click(x_edit + 20, 130)
    time.sleep(1.0)

    # (c) Click File -> Close Window
    mark_close = len(read_serial())
    q.click(x_file, 14)
    time.sleep(0.7)
    q.click(x_file + 20, 154)
    time.sleep(1.5)
    close_txt = read_serial()[mark_close:]

    # (d) Refocus Alacritty, test unmodified lowercase typing (proves no stuck Cmd/Shift),
    # and dump /tmp/systemuiserver.log + .ips count to console.
    q.click(300, 400)
    time.sleep(0.6)
    mark_diag = len(read_serial())
    q.type_text('echo "MODIFIER_OK_abc123" >/dev/console\n')
    m_mod, _ = wait_for(r"MODIFIER_OK_abc123", timeout=10.0, start_pos=mark_diag)
    all_ok &= report("no-stuck-modifiers", m_mod is not None)

    mark_log = len(read_serial())
    q.type_text('echo "SUILOG_BEGIN" >/dev/console; cat /tmp/systemuiserver.log >/dev/console; echo "SUILOG_END" >/dev/console; echo "IPS_COUNT=$(ls /Library/Logs/DiagnosticReports/*.ips /Users/*/Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d " ")" >/dev/console\n')
    m_suilog, _ = wait_for(r"SUILOG_BEGIN[\s\S]*?SUILOG_END", timeout=15.0, start_pos=mark_log)
    suilog = m_suilog.group(0) if m_suilog else ""
    m_ips, _ = wait_for(r"IPS_COUNT=(\d+)", timeout=8.0, start_pos=mark_log)
    ips_count = int(m_ips.group(1)) if m_ips else -1

    has_open_disp = bool(re.search(r"SYSTEMUISERVER: dispatched menu action 'Open\.\.\.' -> hid_usage=0x12 mods=0x1", suilog))
    has_copy_disp = bool(re.search(r"SYSTEMUISERVER: dispatched menu action 'Copy' -> hid_usage=0x06 mods=0x1", suilog))
    has_close_disp = bool(re.search(r"SYSTEMUISERVER: dispatched menu action 'Close Window' -> hid_usage=0x1a mods=0x1", suilog))
    all_ok &= report("dispatch-file-open", has_open_disp)
    all_ok &= report("dispatch-edit-copy", has_copy_disp)
    all_ok &= report("dispatch-file-close", has_close_disp)
    all_ok &= report("zero-ips-crashes", ips_count == 0, f"ips={ips_count}")

    if not all_ok:
        print("--- W2HIDD-DISPATCH lines ---", flush=True)
        for line in read_serial().splitlines():
            if "W2HIDD-DISPATCH" in line or "W6SKY" in line:
                print(line, flush=True)
        print("--- SystemUIServer log excerpt ---", flush=True)
        for line in suilog.splitlines()[-40:]:
            print(line, flush=True)
    sys.exit(0 if all_ok else 1)
finally:
    if q is not None:
        try:
            q.quit()
        except Exception:
            pass
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
PYEOF
PY_RC=$?
set -e

if [ "$PY_RC" -ne 0 ]; then
    FAILS=$((FAILS + 1))
fi

# 4. Verify serial log is free of kernel panics / SIGSEGV / SIGABRT
if gate_assert_serial_clean "$SERIAL_LOG"; then
    check "serial-clean" "PASS"
else
    check "serial-clean" "FAIL"
fi

if [ "$FAILS" -ne 0 ]; then
    gate_die "HB-P1-LIVE-63-menubar-dispatch-gate FAILED ($FAILS failure(s))"
fi

gate_info "PASS: P1-LIVE-63 menu bar action dispatch verified on host + $ARCH HVF"
