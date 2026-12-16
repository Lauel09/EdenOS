#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""QMP hardware input injector for HB-phase4-iohid-probe (--hw).

Invoked by A64-gate-boot.sh via GATE_QMP_SCRIPT with:
    python3 -u HB-phase4-iohid-qmp.py <qmp.sock> <serial.log> <out_dir>

Waits for the guest probe to emit HB-IOHID-HW-READY on serial, then injects
real virtio-keyboard, virtio-tablet, and virtio-mouse hardware events via
QEMU QMP input-send-event.
"""

import json
import socket
import sys
import time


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
    raise SystemExit(f"HB-phase4-iohid-qmp: timed out connecting to {sock_path}")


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
                raise SystemExit("HB-phase4-iohid-qmp: QMP EOF")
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
                raise SystemExit(f"HB-phase4-iohid-qmp: QMP error {msg['error']}")

    def send_events(self, events):
        self.cmd({"execute": "input-send-event", "arguments": {"events": events}})


def wait_serial(serial_path: str, marker: bytes, timeout: float = 240.0) -> None:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(serial_path, "rb") as f:
                if marker in f.read():
                    return
        except OSError:
            pass
        time.sleep(0.25)
    raise SystemExit(f"HB-phase4-iohid-qmp: marker {marker!r} not seen in {serial_path}")


def main() -> None:
    if len(sys.argv) < 3:
        raise SystemExit("usage: HB-phase4-iohid-qmp.py QMP_SOCK SERIAL_LOG [OUT_DIR]")
    qmp_sock, serial_log = sys.argv[1], sys.argv[2]

    print(f"HB-phase4-iohid-qmp: waiting for HB-IOHID-HW-READY in {serial_log}", flush=True)
    wait_serial(serial_log, b"HB-IOHID-HW-READY", timeout=240.0)
    print("HB-phase4-iohid-qmp: marker seen, connecting QMP", flush=True)

    qmp = QMP(connect_qmp(qmp_sock))
    time.sleep(0.3)

    # 1. Real virtio-keyboard key down + up ('a' -> evdev 0x1e -> HID 0x07/0x04)
    print("HB-phase4-iohid-qmp: injecting key 'a' down/up", flush=True)
    qmp.send_events([{"type": "key", "data": {"key": {"type": "qcode", "data": "a"}, "down": True}}])
    time.sleep(0.15)
    qmp.send_events([{"type": "key", "data": {"key": {"type": "qcode", "data": "a"}, "down": False}}])
    time.sleep(0.15)

    # 2. Real virtio-tablet absolute move (16384, 8192) -> (~0.5, ~0.25) + left button down/up
    print("HB-phase4-iohid-qmp: injecting tablet abs (16384, 8192) + left click", flush=True)
    qmp.send_events([
        {"type": "abs", "data": {"axis": "x", "value": 16384}},
        {"type": "abs", "data": {"axis": "y", "value": 8192}},
    ])
    time.sleep(0.15)
    qmp.send_events([{"type": "btn", "data": {"button": "left", "down": True}}])
    time.sleep(0.15)
    qmp.send_events([{"type": "btn", "data": {"button": "left", "down": False}}])
    time.sleep(0.15)

    # 3. Real virtio-mouse relative move (dx=12, dy=-8)
    print("HB-phase4-iohid-qmp: injecting mouse rel (12, -8)", flush=True)
    qmp.send_events([
        {"type": "rel", "data": {"axis": "x", "value": 12}},
        {"type": "rel", "data": {"axis": "y", "value": -8}},
    ])
    time.sleep(0.2)

    qmp.sock.close()
    print("HB-phase4-iohid-qmp: done", flush=True)


if __name__ == "__main__":
    main()
