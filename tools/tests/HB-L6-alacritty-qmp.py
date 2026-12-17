#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""QMP hardware input + framebuffer screendump driver for HB-L6-alacritty-gate.sh."""

import json, os, socket, struct, sys, time, zlib


def connect_qmp(sock_path: str, timeout: float = 90.0) -> socket.socket:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.settimeout(10.0)
            s.connect(sock_path)
            return s
        except OSError:
            s.close()
            time.sleep(0.25)
    raise SystemExit(f"HB-L6-alacritty-qmp: timed out connecting to {sock_path}")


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
                raise SystemExit("HB-L6-alacritty-qmp: QMP EOF")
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
                raise SystemExit(f"HB-L6-alacritty-qmp: QMP error {msg['error']}")

    def send_events(self, events):
        self.cmd({"execute": "input-send-event", "arguments": {"events": events}})

    def screendump(self, ppm_path: str):
        self.cmd({"execute": "screendump", "arguments": {"filename": ppm_path}})

    def click_abs(self, x: float, y: float, sw: float = 1024.0, sh: float = 768.0):
        ax = max(0, min(32767, int(round(x * 32767.0 / sw))))
        ay = max(0, min(32767, int(round(y * 32767.0 / sh))))
        self.send_events([
            {"type": "abs", "data": {"axis": "x", "value": ax}},
            {"type": "abs", "data": {"axis": "y", "value": ay}},
        ])
        time.sleep(0.15)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": True}}])
        time.sleep(0.10)
        self.send_events([{"type": "btn", "data": {"button": "left", "down": False}}])
        time.sleep(0.20)

    def send_key(self, qcode: str, shift: bool = False):
        if shift:
            self.send_events([{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": "shift"}}}])
            time.sleep(0.02)
        self.send_events([{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}])
        time.sleep(0.03)
        self.send_events([{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}])
        if shift:
            time.sleep(0.02)
            self.send_events([{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": "shift"}}}])
        time.sleep(0.03)

    def type_text(self, text: str):
        shift_map = {
            '>': 'dot', '<': 'comma', '|': 'backslash', '&': '7', '(': '9', ')': '0',
            '_': 'minus', '+': 'equal', ':': 'semicolon', '"': 'apostrophe', '!': '1',
            '$': '4', '%': '5', '*': '8', '?': 'slash',
        }
        plain_map = {
            ' ': 'spc', '-': 'minus', '=': 'equal', '.': 'dot', '/': 'slash',
            ';': 'semicolon', ',': 'comma', '\n': 'ret', '\'': 'apostrophe',
            '[': 'bracket_left', ']': 'bracket_right', '\\': 'backslash',
        }
        for ch in text:
            if 'a' <= ch <= 'z' or '0' <= ch <= '9':
                self.send_key(ch, False)
            elif 'A' <= ch <= 'Z':
                self.send_key(ch.lower(), True)
            elif ch in shift_map:
                self.send_key(shift_map[ch], True)
            elif ch in plain_map:
                self.send_key(plain_map[ch], False)


def ppm_stats_and_png(ppm_path: str, png_path: str):
    with open(ppm_path, "rb") as f:
        data = f.read()
    # Parse P6 header
    idx = 0
    tokens = []
    while len(tokens) < 4:
        while idx < len(data) and data[idx:idx+1] in b" \t\r\n":
            idx += 1
        if data[idx:idx+1] == b"#":
            idx = data.index(b"\n", idx) + 1
            continue
        start = idx
        while idx < len(data) and data[idx:idx+1] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    w, h = int(tokens[1]), int(tokens[2])
    rgb = data[idx+1:idx+1 + w * h * 3]
    non_black = sum(1 for i in range(0, len(rgb), 3) if rgb[i] or rgb[i+1] or rgb[i+2])
    crc = zlib.crc32(rgb) & 0xFFFFFFFF

    # Write minimal PNG
    def chunk(tag, payload):
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)
    raw = b"".join(b"\x00" + rgb[y*w*3:(y+1)*w*3] for y in range(h))
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    with open(png_path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
    return w, h, non_black, crc


def wait_serial(serial_path: str, marker: str, timeout: float = 120.0) -> bool:
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(serial_path):
            try:
                txt = open(serial_path, "r", errors="replace").read()
                if marker in txt:
                    return True
                if "ALACRITTY-GATE-FAIL" in txt:
                    return False
            except OSError:
                pass
        time.sleep(0.5)
    return False


def main():
    if len(sys.argv) < 4:
        raise SystemExit("usage: HB-L6-alacritty-qmp.py <qmp.sock> <serial.log> <out_dir>")
    qmp_sock, serial_log, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
    qmp = QMP(connect_qmp(qmp_sock))
    print("HB-L6-alacritty-qmp: connected, waiting for ALACRITTY-LAUNCHED", flush=True)
    if not wait_serial(serial_log, "ALACRITTY-LAUNCHED", timeout=180.0):
        raise SystemExit("HB-L6-alacritty-qmp: ALACRITTY-LAUNCHED not seen")
    time.sleep(4.0)

    before_ppm = os.path.join(out_dir, "before.ppm")
    before_png = os.path.join(out_dir, "before.png")
    qmp.screendump(before_ppm)
    w, h, nb1, crc1 = ppm_stats_and_png(before_ppm, before_png)
    print(f"HB-L6-alacritty-qmp: before {w}x{h} non_black={nb1} crc=0x{crc1:08x}", flush=True)
    if nb1 < 1000:
        raise SystemExit(f"HB-L6-alacritty-qmp: framebuffer blank (non_black={nb1})")

    # Click center of screen to focus Alacritty window, then type shell commands
    qmp.click_abs(w * 0.5, h * 0.5, float(w), float(h))
    time.sleep(0.5)
    cmd_str = "sh /tmp/alacritty-run.sh\n"
    print(f"HB-L6-alacritty-qmp: typing {cmd_str!r}", flush=True)
    qmp.type_text(cmd_str)

    if not wait_serial(serial_log, "ALACRITTY-CMD-VERIFIED", timeout=45.0):
        print("HB-L6-alacritty-qmp: retrying click + keystrokes", flush=True)
        qmp.click_abs(w * 0.45, h * 0.45, float(w), float(h))
        time.sleep(0.4)
        qmp.type_text(cmd_str)
        wait_serial(serial_log, "ALACRITTY-CMD-VERIFIED", timeout=30.0)

    time.sleep(1.5)
    after_ppm = os.path.join(out_dir, "after.ppm")
    after_png = os.path.join(out_dir, "after.png")
    qmp.screendump(after_ppm)
    w2, h2, nb2, crc2 = ppm_stats_and_png(after_ppm, after_png)
    print(f"HB-L6-alacritty-qmp: after {w2}x{h2} non_black={nb2} crc=0x{crc2:08x}", flush=True)
    if nb2 < 1000:
        raise SystemExit(f"HB-L6-alacritty-qmp: after framebuffer blank (non_black={nb2})")
    print("HB-L6-alacritty-qmp: PASS", flush=True)


if __name__ == "__main__":
    main()
