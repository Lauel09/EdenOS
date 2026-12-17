#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""QMP driver for HB-L6-desktop-shell-gate.sh:
  1. Waits for graphical loginwindow prompt, takes login.png, sends wrong password
     + Return (verifying rejection), then types valid password + Return.
  2. Waits for desktop session + Dock.app + SystemUIServer ready, takes desktop.png.
  3. Clicks HBStatusApp tile on Dock.app -> verifies LaunchServices launch & focus.
  4. Clicks NSStatusItem ("Eden") in SystemUIServer top-right strip -> verifies callback.
  5. Takes final.png and exits 0.
"""
import json, os, re, socket, sys, time

out_dir = sys.argv[1]
qmp_pipe = os.path.join(out_dir, "qmp")
qmp_sock = os.path.join(out_dir, "qmp.sock")
ser_path = os.path.join(out_dir, "serial.log")
disp_w, disp_h = 1280, 800

class PipeQMP:
    def __init__(self, wfd, rfd):
        self._wf = os.fdopen(wfd, "wb", buffering=0)
        self._rf = os.fdopen(rfd, "rb", buffering=0)
    def write(self, b):
        self._wf.write(b)
    def readline(self):
        return self._rf.readline()
    def close(self):
        for x in (self._wf, self._rf):
            try: x.close()
            except Exception: pass

def qmp_connect(deadline):
    pin, pout = qmp_pipe + ".in", qmp_pipe + ".out"
    while time.time() < deadline:
        if os.path.exists(pin) and os.path.exists(pout):
            try:
                wfd = os.open(pin, os.O_RDWR)
                rfd = os.open(pout, os.O_RDWR)
                f = PipeQMP(wfd, rfd)
                f.readline()  # greeting
                f.write(b'{"execute":"qmp_capabilities"}\n')
                f.readline()
                return f, f
            except Exception:
                pass
        elif os.path.exists(qmp_sock):
            try:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.settimeout(5.0)
                s.connect(qmp_sock)
                f = s.makefile("rwb", buffering=0)
                f.readline()
                f.write(b'{"execute":"qmp_capabilities"}\n')
                f.readline()
                return s, f
            except Exception:
                pass
        time.sleep(0.25)
    raise RuntimeError("QMP connect timeout")

def qmp_cmd(f, cmd, args=None):
    msg = {"execute": cmd}
    if args is not None:
        msg["arguments"] = args
    f.write((json.dumps(msg) + "\n").encode())
    while True:
        line = f.readline()
        if not line:
            raise RuntimeError("QMP EOF")
        obj = json.loads(line.decode("utf-8", "replace"))
        if "return" in obj or "error" in obj:
            return obj

def send_key(f, qcode):
    qmp_cmd(f, "input-send-event", {
        "events": [
            {"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}},
        ]
    })
    time.sleep(0.12)
    qmp_cmd(f, "input-send-event", {
        "events": [
            {"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}},
        ]
    })
    time.sleep(0.12)

def type_str(f, text):
    for ch in text:
        send_key(f, ch)

def click_abs(f, x, y):
    ax = max(0, min(32767, int(round(x * 32767.0 / disp_w))))
    ay = max(0, min(32767, int(round(y * 32767.0 / disp_h))))
    qmp_cmd(f, "input-send-event", {
        "events": [
            {"type": "abs", "data": {"axis": "x", "value": ax}},
            {"type": "abs", "data": {"axis": "y", "value": ay}},
        ]
    })
    time.sleep(0.12)
    qmp_cmd(f, "input-send-event", {
        "events": [{"type": "btn", "data": {"down": True, "button": "left"}}]
    })
    time.sleep(0.10)
    qmp_cmd(f, "input-send-event", {
        "events": [{"type": "btn", "data": {"down": False, "button": "left"}}]
    })
    time.sleep(0.20)

def wait_serial(pattern, timeout_s):
    rx = re.compile(pattern)
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if os.path.exists(ser_path):
            txt = open(ser_path, "r", errors="replace").read()
            m = rx.search(txt)
            if m:
                return m
        time.sleep(0.3)
    raise RuntimeError(f"Timeout waiting for serial pattern: {pattern}")

def check_ppm_nonblank(path):
    data = open(path, "rb").read()
    if len(data) < 10000:
        raise RuntimeError(f"Screendump too small: {path} ({len(data)} bytes)")
    if len(set(data[64:min(len(data), 200000)])) < 4:
        raise RuntimeError(f"Screendump appears blank: {path}")
    return data

def main():
    global disp_w, disp_h
    s, f = qmp_connect(time.time() + 300)
    try:
        # 1. Wait for graphical login screen
        wait_serial(r"LOGINWINDOW: login screen ready", 180)
        time.sleep(1.0)
        p_login = os.path.join(out_dir, "login.ppm")
        qmp_cmd(f, "screendump", {"filename": p_login})
        b_login = check_ppm_nonblank(p_login)

        # Send wrong password first to prove auth rejection
        type_str(f, "bad")
        send_key(f, "ret")
        wait_serial(r"LOGINWINDOW: auth failed", 30)
        time.sleep(0.4)

        # Send correct password ("edenpass") + Return
        type_str(f, "edenpass")
        send_key(f, "ret")
        m_disp = wait_serial(r"LOGINWINDOW: desktop session ready[^\n]*disp=(\d+)x(\d+)", 40)
        disp_w, disp_h = int(m_disp.group(1)), int(m_disp.group(2))

        # 2. Wait for Dock.app & SystemUIServer coordinates from guest probe
        m_dock = wait_serial(r"GATE-DOCK-TILE name=HBStatusApp cx=(\d+) cy=(\d+)", 60)
        dock_cx, dock_cy = int(m_dock.group(1)), int(m_dock.group(2))
        if not (0 <= dock_cx < disp_w and 0 <= dock_cy < disp_h):
            raise RuntimeError(f"Dock tile out of bounds ({dock_cx},{dock_cy}) for {disp_w}x{disp_h}")
        p_desk = os.path.join(out_dir, "desktop.ppm")
        qmp_cmd(f, "screendump", {"filename": p_desk})
        b_desk = check_ppm_nonblank(p_desk)
        if b_desk == b_login:
            raise RuntimeError("desktop.ppm identical to login.ppm")

        # 3. Click HBStatusApp tile on Dock -> launches via LaunchServices
        click_abs(f, dock_cx, dock_cy)
        m_sui = wait_serial(r"GATE-SUI-ITEM title=Eden cx=(\d+) cy=(\d+)", 60)
        sui_cx, sui_cy = int(m_sui.group(1)), int(m_sui.group(2))
        if not (0 <= sui_cx < disp_w and 0 <= sui_cy < disp_h):
            raise RuntimeError(f"SUI item out of bounds ({sui_cx},{sui_cy}) for {disp_w}x{disp_h}")

        # 4. Click NSStatusItem ("Eden") in SystemUIServer top-right menu bar
        click_abs(f, sui_cx, sui_cy)
        wait_serial(r"GATE-SUI-CLICK-OK", 40)
        p_final = os.path.join(out_dir, "final.ppm")
        qmp_cmd(f, "screendump", {"filename": p_final})
        b_final = check_ppm_nonblank(p_final)
        if b_final == b_desk:
            raise RuntimeError("final.ppm identical to desktop.ppm")
        print(f"QMP-DESKTOP-SHELL-OK disp={disp_w}x{disp_h} dock=({dock_cx},{dock_cy}) sui=({sui_cx},{sui_cy})")
    finally:
        s.close()

if __name__ == "__main__":
    main()
