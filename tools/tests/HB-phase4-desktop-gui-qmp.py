#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""QMP hardware input + framebuffer screendump driver for HB-phase4-desktop-gui-gate.sh.

Invoked by A64-gate-boot.sh via GATE_QMP_SCRIPT with:
    python3 -u HB-phase4-desktop-gui-qmp.py <qmp.sock> <serial.log> <out_dir>
"""

import json
import os
import re
import socket
import struct
import sys
import time
import zlib


def connect_qmp(sock_path: str, timeout: float = 60.0) -> socket.socket:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.settimeout(5.0)
            s.connect(sock_path)
            return s
        except OSError:
            s.close()
            time.sleep(0.2)
    raise SystemExit(f"HB-phase4-desktop-gui-qmp: timed out connecting to {sock_path}")


class QMP:
    def __init__(self, sock: socket.socket):
        self.sock = sock
        self.buf = b""
        self.readline()
        self.cmd({"execute": "qmp_capabilities"})

    def readline(self):
        while b"\n" not in self.buf:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise SystemExit("HB-phase4-desktop-gui-qmp: QMP EOF")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))

    def cmd(self, obj):
        self.sock.sendall((json.dumps(obj) + "\n").encode("utf-8"))
        while True:
            msg = self.readline()
            if "return" in msg:
                return msg["return"]
            if "error" in msg:
                raise SystemExit(f"HB-phase4-desktop-gui-qmp: QMP error {msg['error']}")

    def send_events(self, events):
        self.cmd({"execute": "input-send-event", "arguments": {"events": events}})

    def screendump(self, ppm_path: str):
        self.cmd({"execute": "screendump", "arguments": {"filename": ppm_path}})

    def move_abs(self, x: float, y: float, sw: float, sh: float):
        ax = max(0, min(32767, int(round(x * 32767.0 / sw))))
        ay = max(0, min(32767, int(round(y * 32767.0 / sh))))
        self.send_events([
            {"type": "abs", "data": {"axis": "x", "value": ax}},
            {"type": "abs", "data": {"axis": "y", "value": ay}},
        ])

    def move_rel(self, dx: int, dy: int):
        self.send_events([
            {"type": "rel", "data": {"axis": "x", "value": dx}},
            {"type": "rel", "data": {"axis": "y", "value": dy}},
        ])

    def click_abs(self, x: float, y: float, sw: float, sh: float, hold_s: float = 0.12):
        self.move_abs(x, y, sw, sh)
        time.sleep(0.15)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": True}}])
        time.sleep(hold_s)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": False}}])
        time.sleep(0.20)

    def drag_abs(self, x0: float, y0: float, x1: float, y1: float, sw: float, sh: float, steps: int = 6):
        self.move_abs(x0, y0, sw, sh)
        time.sleep(0.15)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": True}}])
        time.sleep(0.12)
        for i in range(1, steps + 1):
            t = i / float(steps)
            self.move_abs(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, sw, sh)
            time.sleep(0.08)
        time.sleep(0.10)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": False}}])
        time.sleep(0.20)


def read_ppm(path: str):
    with open(path, "rb") as f:
        data = f.read()
    idx = 0
    tokens = []
    while len(tokens) < 4:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if data[idx:idx + 1] == b"#":
            while idx < len(data) and data[idx] != ord("\n"):
                idx += 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    magic, w, h, maxv = tokens[0], int(tokens[1]), int(tokens[2]), int(tokens[3])
    if magic != b"P6" or maxv != 255:
        raise SystemExit(f"unexpected PPM header: {tokens}")
    idx += 1  # single whitespace byte after maxval
    rgb = data[idx:idx + w * h * 3]
    return w, h, rgb


def write_png(path: str, w: int, h: int, rgb: bytes) -> None:
    def chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    raw = bytearray()
    row_bytes = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y * row_bytes:(y + 1) * row_bytes])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
        + chunk(b"IEND", b"")
    )
    with open(path, "wb") as f:
        f.write(png)


def dump_png(qmp: QMP, out_dir: str, name: str):
    ppm_path = os.path.join(out_dir, f"{name}.ppm")
    png_path = os.path.join(out_dir, f"{name}.png")
    qmp.screendump(ppm_path)
    w, h, rgb = read_ppm(ppm_path)
    write_png(png_path, w, h, rgb)
    try:
        os.remove(ppm_path)
    except OSError:
        pass
    print(f"HB-phase4-desktop-gui-qmp: saved {png_path} ({w}x{h})", flush=True)
    return w, h, rgb


def wait_serial_regex(serial_path: str, pattern: str, timeout: float = 240.0):
    rx = re.compile(pattern)
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(serial_path, "rb") as f:
                text = f.read().decode("utf-8", "replace")
            m = rx.search(text)
            if m:
                return m
        except OSError:
            pass
        time.sleep(0.20)
    raise SystemExit(f"HB-phase4-desktop-gui-qmp: pattern {pattern!r} not seen in {serial_path}")


def main() -> None:
    if len(sys.argv) < 4:
        raise SystemExit("usage: HB-phase4-desktop-gui-qmp.py QMP_SOCK SERIAL_LOG OUT_DIR")
    qmp_sock, serial_log, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(out_dir, exist_ok=True)

    print(f"HB-phase4-desktop-gui-qmp: waiting for HB-DESKTOP-GUI-READY in {serial_log}", flush=True)
    m = wait_serial_regex(
        serial_log,
        r"HB-DESKTOP-GUI-READY disp=(\d+)x(\d+) ax=(\d+) ay=(\d+) bx=(\d+) by=(\d+) w=(\d+) h=(\d+)",
        timeout=240.0,
    )
    sw, sh = float(m.group(1)), float(m.group(2))
    ax, ay = float(m.group(3)), float(m.group(4))
    bx, by = float(m.group(5)), float(m.group(6))
    win_w, win_h = float(m.group(7)), float(m.group(8))
    print(f"HB-phase4-desktop-gui-qmp: READY disp={int(sw)}x{int(sh)} A=({int(ax)},{int(ay)}) B=({int(bx)},{int(by)})", flush=True)

    qmp = QMP(connect_qmp(qmp_sock))
    time.sleep(0.35)

    # Screenshot 1: before interaction (desktop + menu bar + cursor + 2 overlapping titled windows)
    _, _, rgb_before = dump_png(qmp, out_dir, "before")

    # Step 1: Move cursor via virtio-tablet abs (608, 448) + virtio-mouse rel (+12, -8) -> (620, 440)
    print("HB-phase4-desktop-gui-qmp: Step 1 cursor move to (620, 440)", flush=True)
    qmp.move_abs(608.0, 448.0, sw, sh)
    time.sleep(0.20)
    qmp.move_rel(12, -8)
    wait_serial_regex(serial_log, r"HB-DESKTOP-STEP1-CURSOR-OK", timeout=30.0)

    # Step 2: Click exposed Window A content to focus & raise Window A above Window B
    print(f"HB-phase4-desktop-gui-qmp: Step 2 click-to-raise Window A at ({int(ax+30)},{int(ay+30)})", flush=True)
    qmp.click_abs(ax + 30.0, ay + 30.0, sw, sh)
    wait_serial_regex(serial_log, r"HB-DESKTOP-STEP2-RAISE-OK", timeout=30.0)

    # Step 3: Drag Window A by its titlebar (+180, +90)
    tb_x = ax + win_w / 2.0
    tb_y = ay - 13.0
    print(f"HB-phase4-desktop-gui-qmp: Step 3 titlebar drag ({int(tb_x)},{int(tb_y)}) -> ({int(tb_x+180)},{int(tb_y+90)})", flush=True)
    qmp.drag_abs(tb_x, tb_y, tb_x + 180.0, tb_y + 90.0, sw, sh, steps=6)
    m3 = wait_serial_regex(serial_log, r"HB-DESKTOP-STEP3-DRAG-OK nx=(\d+) ny=(\d+)", timeout=30.0)
    nx, ny = float(m3.group(1)), float(m3.group(2))
    print(f"HB-phase4-desktop-gui-qmp: Window A dragged to ({int(nx)},{int(ny)})", flush=True)

    # Screenshot 2: mid-drag (Window A raised & moved to new position)
    dump_png(qmp, out_dir, "mid-drag")

    # Step 4: Click Window A's red close button at (nx + 14, ny - 13) + send key 'a' to focused Window B
    print(f"HB-phase4-desktop-gui-qmp: Step 4 close-button click at ({int(nx+14)},{int(ny-13)}) + key 'a'", flush=True)
    qmp.click_abs(nx + 14.0, ny - 13.0, sw, sh)
    time.sleep(0.20)
    qmp.send_events([{"type": "key", "data": {"key": {"type": "qcode", "data": "a"}, "down": True}}])
    time.sleep(0.10)
    qmp.send_events([{"type": "key", "data": {"key": {"type": "qcode", "data": "a"}, "down": False}}])
    wait_serial_regex(serial_log, r"HB-DESKTOP-STEP4-CLOSE-OK", timeout=30.0)

    # Screenshot 3: after close (Window A gone, Window B focused, menu bar shows Beta)
    _, _, rgb_after = dump_png(qmp, out_dir, "after")
    if rgb_before == rgb_after:
        raise SystemExit("HB-phase4-desktop-gui-qmp: FAIL before.png and after.png are identical")

    qmp.sock.close()
    print("HB-phase4-desktop-gui-qmp: PASS", flush=True)


if __name__ == "__main__":
    main()
