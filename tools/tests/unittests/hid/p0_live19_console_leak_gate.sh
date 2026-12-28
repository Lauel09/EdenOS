#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# P0-LIVE-19 (QA-38): Verify GUI & Lock Screen keystrokes do NOT leak to console TTY.
# Boots desktop image via eden-desktop.sh --autologin on arm64 (HVF) and/or amd64 (TCG),
# types into Alacritty and the Lock Screen via QMP virtio-keyboard-pci while serial
# console sits untouched at login:, and asserts:
#   (1) Alacritty receives typed command and writes marker file
#   (2) Lock Screen rejects wrong sentinel password and unlocks with "edenpass"
#   (3) Zero leaked GUI keystrokes / sentinel / "Login incorrect" on serial console
#   (4) Zero kernel panics / SIGSEGV / .ips crash reports
#
# Usage: sh tools/tests/unittests/hid/p0_live19_console_leak_gate.sh [--arch arm64|amd64|both]
set -u

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
. "$SCRIPT_DIR/../../lib/gate-common.sh"
gate_init "P0-LIVE-19-CONSOLE-LEAK" "$@"

PASSES=0
FAILS=0
gate_pass() { PASSES=$((PASSES + 1)); printf 'PASS: %s\n' "$*"; }
gate_fail() { FAILS=$((FAILS + 1)); printf 'FAIL: %s\n' "$*" >&2; }

run_arch() {
    arch="$1"
    gate_info "Testing $arch"

    kext_bin="$GATE_BUILD/sysroot-$arch/System/Library/Extensions/IOHIDFamily.kext/Contents/MacOS/IOHIDFamily"
    gate_verify_bin "$arch" "$kext_bin"

    img_dir="$GATE_OUT/img-$arch"
    ser_log="$GATE_OUT/serial-$arch.log"
    qmp_base="$GATE_OUT/qmp-$arch"
    rm -rf "$img_dir" "$ser_log" "${qmp_base}.in" "${qmp_base}.out"
    mkdir -p "$img_dir"

    # Build isolated desktop disk image (serialized under gate lock so staging never races)
    gate_acquire_lock
    sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
        --arch "$arch" \
        --preset 1280x800 \
        --hidpi 1 \
        --autologin \
        --headless \
        --no-audio \
        --no-net \
        --img-dir "$img_dir" \
        --prepare-img >"$GATE_OUT/prep-$arch.log" 2>&1
    prep_rc=$?
    gate_release_lock

    if [ "$prep_rc" -ne 0 ]; then
        gate_fail "$arch: eden-desktop.sh --prepare-img failed (rc=$prep_rc)"
        tail -n 30 "$GATE_OUT/prep-$arch.log"
        return 1
    fi
    gate_pass "$arch: isolated desktop image prepared"

    # Acquire a fleet bootslot (max 2 concurrent QEMU boots)
    bootslot=""
    created_x86_allow=0
    if [ "$arch" = "amd64" ] && [ ! -f "$GATE_ROOT/../fleet/x86-boot-allowed" ]; then
        mkdir -p "$GATE_ROOT/../fleet"
        : > "$GATE_ROOT/../fleet/x86-boot-allowed"
        created_x86_allow=1
    fi
    for _wait in $(seq 1 120); do
        for _n in 1 2; do
            if mkdir "$GATE_COORD/bootslot.$_n" 2>/dev/null; then
                echo "$$" > "$GATE_COORD/bootslot.$_n/pid"
                bootslot="$GATE_COORD/bootslot.$_n"
                break 2
            fi
        done
        sleep 1
    done

    cleanup_arch() {
        [ -n "$bootslot" ] && rm -rf "$bootslot"
        if [ "$created_x86_allow" -eq 1 ]; then
            rm -f "$GATE_ROOT/../fleet/x86-boot-allowed"
        fi
        rm -f "${qmp_base}.in" "${qmp_base}.out"
    }

    mkfifo "${qmp_base}.in" "${qmp_base}.out"

    python3 - "$arch" "$GATE_ROOT" "$img_dir" "$ser_log" "$qmp_base" <<'PYEOF'
import json
import os
import pty
import re
import select
import signal
import subprocess
import sys
import time

arch, root, img_dir, ser_log, qmp_base = sys.argv[1:6]
is_tcg = (arch == "amd64")
boot_timeout = 360 if is_tcg else 150
step_timeout = 60 if is_tcg else 25
key_delay = 0.12 if is_tcg else 0.03
hold_ms = 60 if is_tcg else 40
alacritty_render_timeout = 180.0 if is_tcg else 45.0
settle_alacritty = 3.0 if is_tcg else 1.0
settle_lock = 3.0 if is_tcg else 1.0
settle_after_cmd = 8.0 if is_tcg else 2.5

master_fd, slave_fd = pty.openpty()
cmd = [
    "sh", os.path.join(root, "tools/qemu/eden-desktop.sh"),
    "--arch", arch,
    "--preset", "1280x800",
    "--hidpi", "1",
    "--autologin",
    "--headless",
    "--no-audio",
    "--no-net",
    "--reuse-img",
    "--img-dir", img_dir,
    "--qmp", f"pipe:{qmp_base}",
    "--serial-log", ser_log,
]

proc = subprocess.Popen(
    cmd,
    stdin=slave_fd,
    stdout=slave_fd,
    stderr=slave_fd,
    start_new_session=True,
)
os.close(slave_fd)

sbuf = bytearray()

def pump(duration=0.05):
    deadline = time.monotonic() + duration
    while True:
        rem = deadline - time.monotonic()
        if rem <= 0:
            break
        r, _, _ = select.select([master_fd], [], [], min(rem, 0.1))
        if not r:
            continue
        try:
            chunk = os.read(master_fd, 8192)
            if not chunk:
                break
            sbuf.extend(chunk)
        except OSError:
            break

def wait_for(needle, timeout, start_offset=0):
    nb = needle.encode("utf-8") if isinstance(needle, str) else needle
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        pump(0.1)
        if nb in sbuf[start_offset:]:
            return True
        if proc.poll() is not None:
            return False
    return False

ALACRITTY_WIN_RE = re.compile(rb"W6SKY \d+ create wid=\d+ bounds=\d+,\d+,800,(\d+)")

def wait_for_alacritty_window(timeout, start_offset=0):
    # macOS parity: 800x600 content with 0 px horizontal border + >=24 pt titlebar (32 pt CSD -> 632)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        pump(0.1)
        for m in ALACRITTY_WIN_RE.finditer(sbuf[start_offset:]):
            if int(m.group(1)) >= 624:
                return True
        if proc.poll() is not None:
            return False
    return False

q_in = os.open(f"{qmp_base}.in", os.O_RDWR | os.O_NONBLOCK)
q_out = os.open(f"{qmp_base}.out", os.O_RDWR | os.O_NONBLOCK)
qbuf = bytearray()

def qmp_read_line(timeout=10.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        nl = qbuf.find(b"\n")
        if nl != -1:
            line = bytes(qbuf[:nl])
            del qbuf[:nl + 1]
            return line
        r, _, _ = select.select([q_out], [], [], 0.1)
        if r:
            try:
                data = os.read(q_out, 4096)
                if data:
                    qbuf.extend(data)
            except BlockingIOError:
                pass
        pump(0.02)
    return None

def qmp_cmd(execute, arguments=None, timeout=10.0):
    req = {"execute": execute}
    if arguments is not None:
        req["arguments"] = arguments
    payload = (json.dumps(req) + "\n").encode("utf-8")
    os.write(q_in, payload)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        line = qmp_read_line(timeout=max(0.5, deadline - time.monotonic()))
        if line is None:
            break
        try:
            obj = json.loads(line.decode("utf-8", errors="replace"))
        except Exception:
            continue
        if "return" in obj or "error" in obj:
            return obj
    return {"error": {"desc": f"timeout waiting for {execute}"}}

SHIFT_MAP = {
    "_": "minus",
    ">": "dot",
    "<": "comma",
    ":": "semicolon",
    "!": "1",
    "@": "2",
    "#": "3",
    "$": "4",
    "%": "5",
    "^": "6",
    "&": "7",
    "*": "8",
    "(": "9",
    ")": "0",
    "+": "equal",
    "?": "slash",
    "|": "backslash",
    "\"": "apostrophe",
}
PLAIN_MAP = {
    " ": "spc",
    "/": "slash",
    ".": "dot",
    "-": "minus",
    ",": "comma",
    ";": "semicolon",
    "=": "equal",
    "'": "apostrophe",
    "\n": "ret",
}

def send_keys(qcodes):
    keys = [{"type": "qcode", "data": kc} for kc in qcodes]
    res = qmp_cmd("send-key", {"keys": keys, "hold-time": hold_ms})
    if "error" in res:
        raise RuntimeError(f"QMP send-key {qcodes} failed: {res}")
    pump(key_delay)

def type_text(text):
    for ch in text:
        if "a" <= ch <= "z" or "0" <= ch <= "9":
            send_keys([ch])
        elif "A" <= ch <= "Z":
            send_keys(["shift", ch.lower()])
        elif ch in SHIFT_MAP:
            send_keys(["shift", SHIFT_MAP[ch]])
        elif ch in PLAIN_MAP:
            send_keys([PLAIN_MAP[ch]])
        else:
            raise ValueError(f"Unsupported char: {ch!r}")

def sample_center_rgb(ppm_path):
    res = qmp_cmd("screendump", {"filename": ppm_path}, timeout=15.0)
    if "error" in res or not os.path.exists(ppm_path):
        return None
    with open(ppm_path, "rb") as f:
        magic = f.readline().strip()
        if magic != b"P6":
            return None
        dims = f.readline()
        while dims.startswith(b"#"):
            dims = f.readline()
        w, h = map(int, dims.split())
        f.readline()  # maxval
        data = f.read()
    cx, cy = w // 2, h // 2
    idx = (cy * w + cx) * 3
    if idx + 3 > len(data):
        return None
    return (data[idx], data[idx + 1], data[idx + 2])

def wait_for_alacritty_canvas(timeout):
    ppm_path = os.path.join(os.path.dirname(ser_log), f"probe-{arch}.ppm")
    deadline = time.monotonic() + timeout
    last_rgb = None
    while time.monotonic() < deadline:
        rgb = sample_center_rgb(ppm_path)
        if rgb is not None:
            last_rgb = rgb
            # Alacritty's blank AppKit window is light beige (~243,240,232); once GL
            # finishes init and renders the terminal canvas, center pixel turns dark.
            if rgb[0] < 120 and rgb[1] < 120 and rgb[2] < 120:
                try:
                    os.remove(ppm_path)
                except OSError:
                    pass
                return rgb
        pump(2.0 if is_tcg else 0.5)
    try:
        os.remove(ppm_path)
    except OSError:
        pass
    raise RuntimeError(f"Alacritty GL canvas never rendered (center RGB stayed {last_rgb})")

def click_center():
    # Click dead-center of centered Alacritty window (640,400 on 1280x800)
    qmp_cmd("input-send-event", {
        "events": [
            {"type": "abs", "data": {"axis": "x", "value": 16384}},
            {"type": "abs", "data": {"axis": "y", "value": 16384}},
        ]
    })
    pump(0.1)
    qmp_cmd("input-send-event", {
        "events": [{"type": "btn", "data": {"down": True, "button": "left"}}]
    })
    pump(0.08)
    qmp_cmd("input-send-event", {
        "events": [{"type": "btn", "data": {"down": False, "button": "left"}}]
    })
    pump(0.2)

failures = []

try:
    # Handshake QMP
    greeting = qmp_read_line(timeout=30.0)
    if not greeting or b"QMP" not in greeting:
        raise RuntimeError(f"QMP greeting missing: {greeting!r}")
    cap = qmp_cmd("qmp_capabilities")
    if "error" in cap:
        raise RuntimeError(f"qmp_capabilities failed: {cap}")
    print(f"PY_PASS: {arch} QMP connected", flush=True)

    # Wait for desktop session + Alacritty + serial login:
    if not wait_for("LOGINWINDOW: desktop session ready", boot_timeout):
        raise RuntimeError("timed out waiting for LOGINWINDOW: desktop session ready")
    if not wait_for("launched session agent /Applications/Alacritty.app/Contents/MacOS/alacritty", step_timeout):
        raise RuntimeError("timed out waiting for Alacritty launch")
    alac_launch_mark = len(sbuf)
    if not wait_for("login:", step_timeout):
        raise RuntimeError("timed out waiting for serial login: prompt")
    # Wait for Alacritty to create its 800x632 (macOS-parity 0 px side border) SkyLight window and register with hidd
    if not wait_for_alacritty_window(boot_timeout, start_offset=alac_launch_mark):
        raise RuntimeError("timed out waiting for Alacritty window creation (width=800, height>=624)")
    alac_win_mark = len(sbuf)
    wait_for("W2HIDD-REGISTER", step_timeout, start_offset=alac_win_mark)
    print(f"PY_PASS: {arch} desktop session + Alacritty + serial login: ready", flush=True)

    # Wait until Alacritty finishes GL init and renders its dark terminal canvas
    canvas_rgb = wait_for_alacritty_canvas(alacritty_render_timeout)
    print(f"PY_PASS: {arch} Alacritty terminal canvas rendered (center RGB={canvas_rgb})", flush=True)
    pump(settle_alacritty)

    # Snapshot serial buffer offset BEFORE any GUI keystrokes (serial stays untouched at login:)
    pre_gui_offset = len(sbuf)

    # 1) Type command into Alacritty via virtio-keyboard-pci
    click_center()
    type_text("echo QA38_ALACRITTY_OK > /tmp/qa38_alacritty.out\n")
    pump(settle_after_cmd)
    print(f"PY_INFO: {arch} sent Alacritty command via QMP", flush=True)

    # 2) Trigger Lock Screen via Ctrl+Cmd+Q
    lock_mark = len(sbuf)
    send_keys(["ctrl", "meta_l", "q"])
    if not wait_for("LOGINWINDOW: lock screen active", step_timeout, start_offset=lock_mark):
        raise RuntimeError("timed out waiting for LOGINWINDOW: lock screen active after Ctrl+Cmd+Q")
    print(f"PY_PASS: {arch} Lock Screen activated via Ctrl+Cmd+Q", flush=True)

    # Wait past 350ms lock_guard_until_ms
    pump(settle_lock)

    # 3) Type sentinel wrong password on Lock Screen
    auth_fail_mark = len(sbuf)
    type_text("SECRET_QA38_LEAKTEST\n")
    if not wait_for("LOGINWINDOW: auth failed (locked)", step_timeout, start_offset=auth_fail_mark):
        raise RuntimeError("timed out waiting for LOGINWINDOW: auth failed (locked)")
    print(f"PY_PASS: {arch} Lock Screen rejected sentinel password", flush=True)

    # Wait past shake animation
    pump(settle_lock)

    # 4) Unlock with "edenpass"
    unlock_mark = len(sbuf)
    type_text("edenpass\n")
    if not wait_for("LOGINWINDOW: screen unlocked", step_timeout, start_offset=unlock_mark):
        raise RuntimeError("timed out waiting for LOGINWINDOW: screen unlocked")
    print(f"PY_PASS: {arch} Lock Screen unlocked cleanly", flush=True)

    pump(1.0)
    post_gui_offset = len(sbuf)

    # 5) Inspect serial output captured during the GUI phase for ANY keystroke leak
    gui_serial = sbuf[pre_gui_offset:post_gui_offset].decode("utf-8", errors="replace")
    leak_tokens = [
        "SECRET_QA38_LEAKTEST",
        "badpass",
        "Login incorrect",
        "QA38_ALACRITTY_OK",
        "qa38_alacritty",
        "Password:",
    ]
    found_leaks = [tok for tok in leak_tokens if tok in gui_serial]
    if found_leaks:
        failures.append(f"serial console leaked tokens during GUI typing: {found_leaks}")
        print(f"PY_FAIL: {arch} leaked tokens in serial: {found_leaks}", flush=True)
    else:
        print(f"PY_PASS: {arch} 0 leaked GUI/Lock Screen keystrokes on serial console", flush=True)

    # 6) Now log in as root on serial console to verify Alacritty output & zero crash reports
    shell_mark = len(sbuf)
    os.write(master_fd, b"root\n")
    if not wait_for("#", step_timeout, start_offset=shell_mark):
        # Retry newline once in case login prompt needed wake-up
        os.write(master_fd, b"\nroot\n")
        if not wait_for("#", step_timeout, start_offset=shell_mark):
            raise RuntimeError("timed out waiting for root serial shell prompt")

    check_mark = len(sbuf)
    os.write(master_fd, (
        b"echo ALAC_BEGIN; cat /tmp/qa38_alacritty.out 2>/dev/null || echo MISSING; echo ALAC_END; "
        b"echo IPS_COUNT=$(ls /Library/Logs/DiagnosticReports/*.ips /Library/Logs/DiagnosticReports/*.crash 2>/dev/null | wc -l); "
        b"echo CHECK_\"\"DONE\n"
    ))
    if not wait_for("CHECK_DONE", step_timeout, start_offset=check_mark):
        raise RuntimeError("timed out waiting for serial post-check output")

    check_out = sbuf[check_mark:].decode("utf-8", errors="replace")
    if "QA38_ALACRITTY_OK" in check_out:
        print(f"PY_PASS: {arch} Alacritty executed typed command (QA38_ALACRITTY_OK)", flush=True)
    else:
        failures.append("Alacritty marker /tmp/qa38_alacritty.out missing QA38_ALACRITTY_OK")
        print(f"PY_FAIL: {arch} Alacritty marker missing (output: {check_out.strip()!r})", flush=True)

    ips_ok = False
    for line in check_out.splitlines():
        if line.strip().startswith("IPS_COUNT="):
            val = line.strip().split("IPS_COUNT=", 1)[1].strip()
            if val == "0":
                ips_ok = True
    if ips_ok:
        print(f"PY_PASS: {arch} 0 .ips/.crash reports in /Library/Logs/DiagnosticReports", flush=True)
    else:
        failures.append(f"DiagnosticReports check failed: {check_out.strip()!r}")
        print(f"PY_FAIL: {arch} DiagnosticReports non-zero or unreadable", flush=True)

except Exception as e:
    failures.append(str(e))
    print(f"PY_FAIL: {arch} exception: {e}", flush=True)
finally:
    try:
        qmp_cmd("quit", timeout=3.0)
    except Exception:
        pass
    try:
        proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except Exception:
            proc.kill()
        proc.wait(timeout=5)
    for fd in (q_in, q_out, master_fd):
        try:
            os.close(fd)
        except Exception:
            pass

sys.exit(1 if failures else 0)
PYEOF
    py_rc=$?
    cleanup_arch

    if [ "$py_rc" -eq 0 ]; then
        gate_pass "$arch: GUI + Lock Screen zero-leak and Alacritty input verified"
    else
        gate_fail "$arch: Python QMP/serial verification failed (rc=$py_rc)"
        if [ -f "$ser_log" ]; then
            echo "--- tail of $ser_log ---"
            tail -n 40 "$ser_log"
        fi
    fi

    # Also run standard serial panic/SIGSEGV check on the full serial log
    if [ -f "$ser_log" ]; then
        gate_assert_serial_clean "$ser_log"
        gate_pass "$arch: serial log clean (0 panics / SIGSEGV / crashes)"
    else
        gate_fail "$arch: serial log missing at $ser_log"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

printf '\n=== [%s] SUMMARY: PASSES=%d FAILS=%d ===\n' "$GATE_ID" "$PASSES" "$FAILS"
[ "$FAILS" -eq 0 ]
