#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""QMP screendump & HID verification driver for HB-L5-skylight-gate.sh.

Invoked by A64-gate-boot.sh via GATE_QMP_SCRIPT:
    python3 -u HB-L5-skylight-qmp.py <qmp.sock> <serial.log> <out_dir>
"""

import json
import os
import socket
import struct
import sys
import time
import zlib


def connect_qmp(sock_path: str, timeout: float = 90.0) -> socket.socket:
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
    raise SystemExit(f"HB-L5-qmp: timed out connecting to {sock_path}")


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
                raise SystemExit("HB-L5-qmp: QMP EOF")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))

    def cmd(self, obj):
        self.sock.sendall((json.dumps(obj) + "\n").encode("utf-8"))
        while True:
            msg = self.readline()
            if "return" in msg or "error" in msg:
                return msg

    def screendump(self, ppm_path: str):
        r = self.cmd({"execute": "screendump", "arguments": {"filename": ppm_path}})
        if "error" in r:
            raise SystemExit(f"HB-L5-qmp: screendump error: {r}")

    def click_abs(self, x: int, y: int, w: int, h: int):
        ax = max(0, min(32767, int(round((x + 0.5) * 32767.0 / w))))
        ay = max(0, min(32767, int(round((y + 0.5) * 32767.0 / h))))
        self.cmd({
            "execute": "input-send-event",
            "arguments": {
                "events": [
                    {"type": "abs", "data": {"axis": "x", "value": ax}},
                    {"type": "abs", "data": {"axis": "y", "value": ay}},
                ]
            },
        })
        time.sleep(0.15)
        self.cmd({
            "execute": "input-send-event",
            "arguments": {"events": [{"type": "btn", "data": {"down": True, "button": "left"}}]},
        })
        time.sleep(0.12)
        self.cmd({
            "execute": "input-send-event",
            "arguments": {"events": [{"type": "btn", "data": {"down": False, "button": "left"}}]},
        })


def read_ppm(path: str):
    with open(path, "rb") as f:
        data = f.read()
    idx = 0
    tokens = []
    while len(tokens) < 4:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if data[idx:idx + 1] == b"#":
            idx = data.index(b"\n", idx) + 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    assert tokens[0] == b"P6", f"unexpected PPM magic {tokens[0]}"
    w, h, maxv = int(tokens[1]), int(tokens[2]), int(tokens[3])
    assert maxv == 255
    raw = data[idx + 1:idx + 1 + w * h * 3]
    return w, h, raw


def write_png(path: str, w: int, h: int, rgb: bytes):
    def chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag + payload) & 0xffffffff
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    rows = b"".join(b"\x00" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def pixel_rgb(raw: bytes, w: int, x: int, y: int):
    off = (y * w + x) * 3
    return raw[off], raw[off + 1], raw[off + 2]


def wait_marker(serial_path: str, marker: str, timeout: float = 180.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(serial_path):
            with open(serial_path, "rb") as f:
                txt = f.read().decode("utf-8", "replace")
            if marker in txt:
                return txt
        time.sleep(0.15)
    raise SystemExit(f"HB-L5-qmp: timed out waiting for {marker}")


def main():
    if len(sys.argv) != 4:
        raise SystemExit("usage: HB-L5-skylight-qmp.py <qmp.sock> <serial.log> <out_dir>")
    sock_path, serial_path, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
    qmp = QMP(connect_qmp(sock_path))

    # Stage 1: Two overlapping windows (AlphaApp red behind, BetaApp green 0.80 alpha on top)
    wait_marker(serial_path, "HB-L5-STAGE-1-READY", timeout=240.0)
    time.sleep(0.3)
    ppm1 = os.path.join(out_dir, "stage1.ppm")
    qmp.screendump(ppm1)
    w, h, raw1 = read_ppm(ppm1)
    write_png(os.path.join(out_dir, "stage1.png"), w, h, raw1)
    c1_px1 = pixel_rgb(raw1, w, 140, 160)
    ov_px1 = pixel_rgb(raw1, w, 260, 220)
    print(f"HB-L5-qmp stage1 fb={w}x{h} c1_only(140,160)={c1_px1} overlap(260,220)={ov_px1}")
    assert c1_px1[0] > 180 and c1_px1[0] > c1_px1[1] + 80, f"stage1 c1 not red: {c1_px1}"
    assert ov_px1[1] > ov_px1[0] + 40, f"stage1 overlap not green (BetaApp on top): {ov_px1}"

    # Click exposed Client 1 region (140, 160) to raise AlphaApp & switch menu bar
    qmp.click_abs(140, 160, w, h)
    wait_marker(serial_path, "HB-L5-STAGE-2-RAISED", timeout=30.0)
    time.sleep(0.3)
    ppm2 = os.path.join(out_dir, "stage2.ppm")
    qmp.screendump(ppm2)
    w2, h2, raw2 = read_ppm(ppm2)
    write_png(os.path.join(out_dir, "stage2.png"), w2, h2, raw2)
    ov_px2 = pixel_rgb(raw2, w2, 260, 220)
    # Check menu bar active-title strip (x=82..180, y=4..20) changed
    mb_diff = 0
    for y in range(4, 21):
        for x in range(82, 180):
            if pixel_rgb(raw1, w, x, y) != pixel_rgb(raw2, w2, x, y):
                mb_diff += 1
    print(f"HB-L5-qmp stage2 overlap(260,220)={ov_px2} menubar_title_diff_px={mb_diff}")
    assert ov_px2[0] > 180 and ov_px2[0] > ov_px2[1] + 80, f"stage2 overlap not red (AlphaApp raised): {ov_px2}"
    assert mb_diff > 10, f"stage2 menu bar active title did not change (diff={mb_diff})"

    # Stage 3: Client 1 SIGKILLed -> Client 1 removed, Client 2 pixels restored
    wait_marker(serial_path, "HB-L5-STAGE-3-KILLED", timeout=30.0)
    time.sleep(0.3)
    ppm3 = os.path.join(out_dir, "stage3.ppm")
    qmp.screendump(ppm3)
    w3, h3, raw3 = read_ppm(ppm3)
    write_png(os.path.join(out_dir, "stage3.png"), w3, h3, raw3)
    c1_px3 = pixel_rgb(raw3, w3, 140, 160)
    ov_px3 = pixel_rgb(raw3, w3, 260, 220)
    print(f"HB-L5-qmp stage3 c1_gone(140,160)={c1_px3} overlap_restored(260,220)={ov_px3}")
    assert c1_px3[2] > c1_px3[0] + 40, f"stage3 c1 area not restored to wallpaper: {c1_px3}"
    assert ov_px3[1] > ov_px3[0] + 40, f"stage3 overlap not restored to green BetaApp: {ov_px3}"

    wait_marker(serial_path, "HB-L5-SKYLIGHT-PASS", timeout=30.0)
    print("HB-L5-qmp: PASS")


if __name__ == "__main__":
    main()
