#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""QMP hardware input + framebuffer screendump driver for HB-phase4-cocoa-gate.sh.

Invoked by A64-gate-boot.sh via GATE_QMP_SCRIPT with:
    python3 -u HB-phase4-cocoa-qmp.py <qmp.sock> <serial.log> <out_dir>

Sequence:
  1. Wait for COCOA-APP-READY with live screen/window/button/textfield coords.
  2. QMP screendump -> before.png; verify non-black rendered window pixels.
  3. Inject real QMP virtio-tablet click on NSButton -> wait COCOA-BUTTON-CLICKED.
  4. Inject real QMP virtio-tablet click on "Actions" NSMenu bar title + dropdown
     item -> wait COCOA-MENU-ACTION-FIRED.
  5. Inject real QMP virtio-tablet click on NSTextField + real QMP virtio-keyboard
     typing ("eden") -> wait COCOA-TEXTFIELD-VALUE=eden.
  6. QMP screendump -> after.png; verify before != after inside window rect.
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
            s.settimeout(10.0)
            s.connect(sock_path)
            return s
        except OSError:
            s.close()
            time.sleep(0.2)
    raise SystemExit(f"HB-phase4-cocoa-qmp: timed out connecting to {sock_path}")


class QMP:
    def __init__(self, sock: socket.socket):
        self.sock = sock
        self.buf = b""
        self.readline()  # greeting
        self.cmd({"execute": "qmp_capabilities"})

    def readline(self):
        while b"\n" not in self.buf:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise SystemExit("HB-phase4-cocoa-qmp: QMP EOF")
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
                raise SystemExit(f"HB-phase4-cocoa-qmp: QMP error {msg['error']}")

    def send_events(self, events):
        self.cmd({"execute": "input-send-event", "arguments": {"events": events}})

    def screendump(self, ppm_path: str):
        self.cmd({"execute": "screendump", "arguments": {"filename": ppm_path}})

    def click_abs(self, x: float, y: float, sw: float, sh: float, hold_s: float = 0.12):
        ax = max(0, min(32767, int(round(x * 32767.0 / sw))))
        ay = max(0, min(32767, int(round(y * 32767.0 / sh))))
        self.send_events([
            {"type": "abs", "data": {"axis": "x", "value": ax}},
            {"type": "abs", "data": {"axis": "y", "value": ay}},
        ])
        time.sleep(0.15)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": True}}])
        time.sleep(hold_s)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": False}}])
        time.sleep(0.20)

    def move_abs(self, x: float, y: float, sw: float, sh: float):
        ax = max(0, min(32767, int(round(x * 32767.0 / sw))))
        ay = max(0, min(32767, int(round(y * 32767.0 / sh))))
        self.send_events([
            {"type": "abs", "data": {"axis": "x", "value": ax}},
            {"type": "abs", "data": {"axis": "y", "value": ay}},
        ])
        time.sleep(0.15)

    def type_qcode(self, qcode: str):
        self.send_events([{"type": "key", "data": {"key": {"type": "qcode", "data": qcode}, "down": True}}])
        time.sleep(0.08)
        self.send_events([{"type": "key", "data": {"key": {"type": "qcode", "data": qcode}, "down": False}}])
        time.sleep(0.10)


def read_ppm(path: str):
    with open(path, "rb") as f:
        data = f.read()
    # Parse P6 header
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
    if tokens[0] != b"P6":
        raise SystemExit(f"HB-phase4-cocoa-qmp: unexpected PPM magic {tokens[0]!r}")
    w, h, maxv = int(tokens[1]), int(tokens[2]), int(tokens[3])
    idx += 1  # single whitespace byte after maxval
    rgb = data[idx:idx + w * h * 3]
    if len(rgb) < w * h * 3:
        raise SystemExit(f"HB-phase4-cocoa-qmp: truncated PPM {len(rgb)} < {w*h*3}")
    return w, h, rgb


def write_png(path: str, w: int, h: int, rgb: bytes):
    def chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)  # filter type 0
        raw.extend(rgb[y * stride:(y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(raw), level=6)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def rect_stats(w: int, h: int, rgb: bytes, rx: int, ry: int, rw: int, rh: int):
    x0 = max(0, min(w, rx))
    y0 = max(0, min(h, ry))
    x1 = max(x0, min(w, rx + rw))
    y1 = max(y0, min(h, ry + rh))
    total = (x1 - x0) * (y1 - y0)
    nonblack = 0
    colors = set()
    for y in range(y0, y1):
        row_off = y * w * 3
        for x in range(x0, x1):
            p = row_off + x * 3
            r, g, b = rgb[p], rgb[p + 1], rgb[p + 2]
            if r > 8 or g > 8 or b > 8:
                nonblack += 1
            if len(colors) < 64:
                colors.add((r >> 4, g >> 4, b >> 4))
    return total, nonblack, len(colors)


def rect_diff(w: int, h: int, rgb1: bytes, rgb2: bytes, rx: int, ry: int, rw: int, rh: int):
    x0 = max(0, min(w, rx))
    y0 = max(0, min(h, ry))
    x1 = max(x0, min(w, rx + rw))
    y1 = max(y0, min(h, ry + rh))
    changed = 0
    for y in range(y0, y1):
        row_off = y * w * 3
        for x in range(x0, x1):
            p = row_off + x * 3
            if rgb1[p:p + 3] != rgb2[p:p + 3]:
                changed += 1
    return changed


def wait_regex(serial_path: str, pattern: bytes, timeout: float = 240.0):
    rx = re.compile(pattern)
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(serial_path, "rb") as f:
                data = f.read()
            m = rx.search(data)
            if m:
                return m
        except OSError:
            pass
        time.sleep(0.25)
    raise SystemExit(f"HB-phase4-cocoa-qmp: pattern {pattern!r} not seen in {serial_path}")


def main() -> None:
    if len(sys.argv) < 4:
        raise SystemExit("usage: HB-phase4-cocoa-qmp.py QMP_SOCK SERIAL_LOG OUT_DIR")
    qmp_sock, serial_log, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(out_dir, exist_ok=True)

    print(f"HB-phase4-cocoa-qmp: waiting for COCOA-APP-READY in {serial_log}", flush=True)
    m = wait_regex(
        serial_log,
        rb"COCOA-APP-READY sw=(\d+) sh=(\d+) win=(\d+),(\d+),(\d+),(\d+) btn=(\d+),(\d+) tf=(\d+),(\d+)",
        timeout=300.0,
    )
    sw, sh = float(m.group(1)), float(m.group(2))
    wx, wy, ww, wh = int(m.group(3)), int(m.group(4)), int(m.group(5)), int(m.group(6))
    bx, by = float(m.group(7)), float(m.group(8))
    tx, ty = float(m.group(9)), float(m.group(10))
    print(f"HB-phase4-cocoa-qmp: ready sw={sw} sh={sh} win=({wx},{wy},{ww},{wh}) btn=({bx},{by}) tf=({tx},{ty})", flush=True)

    qmp = QMP(connect_qmp(qmp_sock))
    time.sleep(0.6)

    # 1. BEFORE screendump + non-black verification
    before_ppm = os.path.join(out_dir, "before.ppm")
    before_png = os.path.join(out_dir, "before.png")
    qmp.screendump(before_ppm)
    time.sleep(0.2)
    bw, bh, brgb = read_ppm(before_ppm)
    write_png(before_png, bw, bh, brgb)
    total_px, nonblack_px, color_buckets = rect_stats(bw, bh, brgb, wx, wy, ww, wh)
    print(f"HB-phase4-cocoa-qmp: before.png {bw}x{bh} win_px={total_px} nonblack={nonblack_px} colors={color_buckets}", flush=True)
    if nonblack_px < max(1000, total_px // 4):
        raise SystemExit(f"HB-phase4-cocoa-qmp: FAIL window appears black ({nonblack_px}/{total_px})")

    # 2. Click NSButton via real QMP virtio-tablet
    print(f"HB-phase4-cocoa-qmp: clicking NSButton at ({bx},{by})", flush=True)
    qmp.click_abs(bx, by, sw, sh)
    wait_regex(serial_log, rb"COCOA-BUTTON-CLICKED count=1", timeout=20.0)
    print("HB-phase4-cocoa-qmp: button action verified", flush=True)

    mid_ppm = os.path.join(out_dir, "after-click.ppm")
    mid_png = os.path.join(out_dir, "after-click.png")
    qmp.screendump(mid_ppm)
    time.sleep(0.2)
    mw, mh, mrgb = read_ppm(mid_ppm)
    write_png(mid_png, mw, mh, mrgb)

    # 3. Click "Actions" menu bar item (top bar y=12, after "CocoaGate" title)
    #    then click "Trigger Action" in the dropdown (y=36)
    menu_x, menu_y = 118.0, 12.0
    print(f"HB-phase4-cocoa-qmp: opening Actions menu at ({menu_x},{menu_y})", flush=True)
    qmp.click_abs(menu_x, menu_y, sw, sh)
    time.sleep(0.4)
    item_x, item_y = 130.0, 36.0
    print(f"HB-phase4-cocoa-qmp: clicking Trigger Action at ({item_x},{item_y})", flush=True)
    qmp.click_abs(item_x, item_y, sw, sh)
    wait_regex(serial_log, rb"COCOA-MENU-ACTION-FIRED count=1", timeout=20.0)
    print("HB-phase4-cocoa-qmp: menu action verified", flush=True)

    # 4. Click NSTextField + type "eden" via real QMP virtio-keyboard
    print(f"HB-phase4-cocoa-qmp: clicking NSTextField at ({tx},{ty})", flush=True)
    qmp.click_abs(tx, ty, sw, sh)
    time.sleep(0.3)
    print("HB-phase4-cocoa-qmp: typing 'eden' via virtio-keyboard", flush=True)
    for ch in ("e", "d", "e", "n"):
        qmp.type_qcode(ch)
    wait_regex(serial_log, rb"COCOA-TEXTFIELD-VALUE=eden\b", timeout=20.0)
    print("HB-phase4-cocoa-qmp: keyboard typing into NSTextField verified", flush=True)

    time.sleep(0.4)
    # 5. AFTER screendump + pixel diff verification
    after_ppm = os.path.join(out_dir, "after.ppm")
    after_png = os.path.join(out_dir, "after.png")
    qmp.screendump(after_ppm)
    time.sleep(0.2)
    aw, ah, argb = read_ppm(after_ppm)
    write_png(after_png, aw, ah, argb)
    changed_px = rect_diff(aw, ah, brgb, argb, wx, wy, ww, wh)
    print(f"HB-phase4-cocoa-qmp: after.png {aw}x{ah} win_changed_px={changed_px}", flush=True)
    if changed_px < 500:
        raise SystemExit(f"HB-phase4-cocoa-qmp: FAIL before/after window pixels unchanged ({changed_px})")

    with open(os.path.join(out_dir, "qmp-verdict.txt"), "w", encoding="utf-8") as vf:
        vf.write(f"PASS before_nonblack={nonblack_px}/{total_px} changed_px={changed_px}\n")

    qmp.sock.close()
    print("HB-phase4-cocoa-qmp: PASS", flush=True)


if __name__ == "__main__":
    main()
