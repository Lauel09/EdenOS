#!/usr/bin/env python3
"""Feed QEMU's PS/2 input devices from a script over QMP.

Used by ``xnu-boot.sh --input-script``.  Each non-comment line is one action:

    key QCODE          press a key (e.g. key A, key KEY_A, key a)
    key-up QCODE       release it
    rel X|Y DELTA      relative pointer motion
    btn LEFT|RIGHT|MIDDLE DOWN|UP   mouse button
    sleep SECONDS      wait

QEMU's ``input-send-event`` routes these into the q35 i8042, so the kernel's
polled PS/2 driver sees real scancodes and mouse packets, not synthetic evdev
records.
"""

import json
import socket
import sys
import time


def connect(path: str, timeout: float = 30.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.settimeout(2)
            sock.connect(path)
            return sock
        except OSError:
            sock.close()
            time.sleep(0.1)
    raise SystemExit("qmp-input: no QMP listener at %s" % path)


class QMP:
    def __init__(self, sock):
        self.sock = sock
        self.buf = b""
        self.readline()                       # greeting
        self.command({"execute": "qmp_capabilities"})

    def readline(self):
        while b"\n" not in self.buf:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise SystemExit("qmp-input: QMP closed")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line.decode("utf-8", "replace"))

    def command(self, obj):
        self.sock.sendall((json.dumps(obj) + "\n").encode())
        while True:
            msg = self.readline()
            if "return" in msg or "error" in msg:
                if "error" in msg:
                    raise SystemExit("qmp-input: %s" % msg["error"])
                return msg["return"]

    def event(self, events):
        self.command({"execute": "input-send-event",
                      "arguments": {"events": events}})


def qcode(raw: str) -> str:
    # QEMU's QCode names are lowercase (e.g. "a", "shift", "ret").
    name = raw.strip().lower()
    if name.startswith("key_"):
        name = name[4:]
    return name


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: qmp-input.py SOCKET SCRIPT")
    qmp = QMP(connect(sys.argv[1]))

    for raw in open(sys.argv[2], encoding="utf-8"):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        parts = line.split()
        op = parts[0].lower()
        if op in ("key", "key-down", "keyup", "key-up"):
            down = op in ("key", "key-down")
            qmp.event([{"type": "key", "data": {
                "key": {"type": "qcode", "data": qcode(parts[1])},
                "down": down}}])
        elif op == "rel" and len(parts) >= 3:
            axis = parts[1].lower()
            axis = {"x": "x", "y": "y"}.get(axis, axis)
            # QEMU 11 QAPI InputEvent discriminator is "rel" (not "relative").
            qmp.event([{"type": "rel", "data": {
                "axis": axis, "value": int(parts[2])}}])
        elif op == "btn" and len(parts) >= 3:
            button = parts[1].lower()
            down = parts[2].lower() in ("down", "1", "true")
            qmp.event([{"type": "btn", "data": {
                "button": button, "down": down}}])
        elif op == "sleep":
            time.sleep(float(parts[1]))
        else:
            raise SystemExit("qmp-input: unknown action %r" % line)
    qmp.sock.close()


if __name__ == "__main__":
    main()
