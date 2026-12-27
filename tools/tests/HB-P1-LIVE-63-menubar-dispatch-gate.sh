#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-63-menubar-dispatch-gate.sh — Verify SystemUIServer app-menu Mach IPC
# dispatch (Hex Fiend: File -> New opens a new window, disabled item does nothing)
# on arm64 HVF, plus host ASan/UBSan unit tests.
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

# 1. Host ASan/UBSan unit test for SUIAppMenuStore
gate_info "Running host ASan/UBSan unit test for SUIAppMenuStore"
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
    m_boot, _ = wait_for(r"W6SKY \d+ create wid=\d+ bounds=0,(\d+),800,(\d+)", timeout=70.0)
    if not report("desktop-boot", m_boot is not None):
        sys.exit(1)
    time.sleep(2.0)

    # Focus Alacritty directly (centered at x=240..1040, y=172..800; y=200 stays above Hex Fiend)
    alacritty_x, alacritty_y = 400, 200
    q.click(alacritty_x, alacritty_y)
    time.sleep(0.5)

    # Launch unmodified Hex Fiend and dump /tmp/systemuiserver.ready once File menu is active
    mark_launch = len(read_serial())
    q.type_text('(i=0; while [ $i -lt 60 ]; do grep -q "menubar\\[2\\]=File " /tmp/systemuiserver.ready 2>/dev/null && break; sleep 0.5; i=$((i+1)); done; echo "SUI_READY_BEGIN"; cat /tmp/systemuiserver.ready; echo "SUI_READY_END") >/dev/console 2>&1 &\n')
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

    m_ready, ready_txt = wait_for(r"SUI_READY_BEGIN[\s\S]*?SUI_READY_END", timeout=35.0, start_pos=mark_launch)
    ready_block = m_ready.group(0) if m_ready else ""
    m_file = re.search(r"menubar\[2\]=File\s+cx=(\d+)", ready_block)
    m_edit = re.search(r"menubar\[3\]=Edit\s+cx=(\d+)", ready_block)
    x_file = int(m_file.group(1)) if m_file else 120
    x_edit = int(m_edit.group(1)) if m_edit else 185
    all_ok &= report("menubar-ready", bool(m_file) and bool(m_edit), f"File_cx={x_file},Edit_cx={x_edit}")

    # (a) Click File -> New and verify a second Hex Fiend window is created via AppKit Mach IPC
    mark_new = len(read_serial())
    q.click(x_file, 15)
    time.sleep(0.8)
    # Row 0 ('New') center: bar(30) + gap(1) + pad(4) + 11 = 46
    q.click(x_file + 24, 46)
    m_new_win, _ = wait_for(r"W6SKY \d+ create wid=(\d+) bounds=\d+,\d+,\d+,\d+", timeout=12.0, start_pos=mark_new)
    new_wid = m_new_win.group(1) if m_new_win else ""
    all_ok &= report("file-new-window", m_new_win is not None and new_wid != hf_wid,
                     f"new_wid={new_wid}" if new_wid else "no new window")
    time.sleep(0.8)

    # (b) Open Edit menu, click Row 0 ('Undo', disabled on empty document), and verify it does nothing
    mark_dis = len(read_serial())
    q.click(x_edit, 15)
    time.sleep(0.8)
    # Row 0 ('Undo') center: bar(30) + gap(1) + pad(4) + 11 = 46 (disabled on empty doc)
    q.click(x_edit + 24, 46)
    time.sleep(1.0)
    dis_txt = read_serial()[mark_dis:]
    dis_created_win = bool(re.search(r"W6SKY \d+ create wid=\d+", dis_txt))
    all_ok &= report("disabled-item-noop", not dis_created_win,
                     "no window created" if not dis_created_win else "unexpected window created")

    # Dismiss Edit menu with Escape
    q.tap_key("esc")
    time.sleep(0.6)

    # (c) Refocus Alacritty, test unmodified lowercase typing, and inspect /tmp/systemuiserver.log
    q.click(alacritty_x, alacritty_y)
    time.sleep(0.6)
    mark_diag = len(read_serial())
    q.type_text('echo "MODIFIER_OK_abc123" >/dev/console\n')
    m_mod, _ = wait_for(r"MODIFIER_OK_abc123", timeout=10.0, start_pos=mark_diag)
    all_ok &= report("no-stuck-modifiers", m_mod is not None)

    mark_log = len(read_serial())
    q.type_text('echo "SUILOG_BEGIN" >/dev/console; cat /tmp/systemuiserver.log >/dev/console; echo "SUILOG_END" >/dev/console; echo "ALAC_READY_BEGIN" >/dev/console; cat /tmp/systemuiserver.ready >/dev/console; echo "ALAC_READY_END" >/dev/console\n')
    m_suilog, _ = wait_for(r"SUILOG_BEGIN[\s\S]*?SUILOG_END", timeout=15.0, start_pos=mark_log)
    suilog = m_suilog.group(0) if m_suilog else ""
    m_alac_ready, _ = wait_for(r"ALAC_READY_BEGIN[\s\S]*?ALAC_READY_END", timeout=10.0, start_pos=mark_log)
    alac_ready = m_alac_ready.group(0) if m_alac_ready else ""

    has_new_ipc = bool(re.search(r"SYSTEMUISERVER: activated app menu item uid=\d+ title='New'", suilog))
    has_dis_ipc = bool(re.search(r"SYSTEMUISERVER: activated app menu item uid=\d+ title='Undo'", suilog))
    all_ok &= report("dispatch-file-new-ipc", has_new_ipc)
    all_ok &= report("disabled-not-activated", not has_dis_ipc)

    # (d) Open Alacritty's app menu (winit 0.30 NSMenuItem -init + setServicesMenu:),
    # verify its rows open, and click Quit alacritty to confirm clean exit.
    m_alac_cx = re.search(r"menubar\[1\]=Alacritty\s+cx=(\d+)", alac_ready)
    x_alac = int(m_alac_cx.group(1)) if m_alac_cx else 66
    mark_alac = len(read_serial())
    q.type_text('(trap "" HUP; i=0; while [ $i -lt 40 ]; do L=$(grep "opened menu idx=1 title=.Alacritty." /tmp/systemuiserver.log 2>/dev/null | tail -n 1); [ -n "$L" ] && break; sleep 0.25; i=$((i+1)); done; echo "ALAC_OPEN=$L"; i=0; while [ $i -lt 40 ]; do grep -q "activated app menu item uid=.*title=.Quit" /tmp/systemuiserver.log 2>/dev/null && break; sleep 0.25; i=$((i+1)); done; sleep 1.0; echo "ALAC_QUIT_BEGIN"; grep "activated app menu item uid=.*title=.Quit" /tmp/systemuiserver.log 2>/dev/null | tail -n 1; echo "ALAC_ALIVE=$(ps -ax 2>/dev/null | grep -i "[a]lacritty" | wc -l | tr -d " ")"; echo "IPS_COUNT=$(ls /Library/Logs/DiagnosticReports/*.ips /Users/*/Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d " ")"; echo "ALAC_QUIT_END") </dev/null >/dev/console 2>&1 &\n')
    time.sleep(0.5)
    q.click(x_alac, 15)
    m_alac_open, _ = wait_for(r"ALAC_OPEN=.*rect=\((\d+),(\d+)\s+(\d+)x(\d+)\)\s+rows=(\d+)", timeout=12.0, start_pos=mark_alac)
    alac_rows = int(m_alac_open.group(5)) if m_alac_open else 0
    all_ok &= report("alacritty-menu-open", m_alac_open is not None and alac_rows >= 6,
                     f"rows={alac_rows}" if m_alac_open else "menu did not open")

    if m_alac_open:
        rx, ry, rw, rh = int(m_alac_open.group(1)), int(m_alac_open.group(2)), int(m_alac_open.group(3)), int(m_alac_open.group(4))
        q.click(rx + rw // 2, ry + rh - 15)

    m_alac_quit, _ = wait_for(r"ALAC_QUIT_BEGIN[\s\S]*?ALAC_QUIT_END", timeout=15.0, start_pos=mark_alac)
    alac_quit_block = m_alac_quit.group(0) if m_alac_quit else ""
    has_alac_quit_ipc = bool(re.search(r"SYSTEMUISERVER: activated app menu item uid=\d+ title='Quit alacritty'", alac_quit_block))
    m_alac_alive = re.search(r"ALAC_ALIVE=(\d+)", alac_quit_block)
    alac_alive = int(m_alac_alive.group(1)) if m_alac_alive else -1
    m_ips = re.search(r"IPS_COUNT=(\d+)", alac_quit_block)
    ips_count = int(m_ips.group(1)) if m_ips else -1

    all_ok &= report("alacritty-quit-ipc", has_alac_quit_ipc)
    all_ok &= report("alacritty-quit-clean", alac_alive == 0, f"alive={alac_alive}")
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
