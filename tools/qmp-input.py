#!/usr/bin/env python3
"""Feed QEMU's PS/2 input devices from a script over QMP.

Used by ``xnu-boot.sh --input-script``.  Each non-comment line is one action:

    key QCODE          press a key (e.g. key A, key KEY_A, key a)
    key-up QCODE       release it
    rel X|Y DELTA      relative pointer motion
    btn LEFT|RIGHT|MIDDLE DOWN|UP   mouse button
    sleep SECONDS      wait
    wait-serial MARKER [SECONDS]
                       wait until MARKER appears in SERIAL_LOG (3rd argv)

QEMU's ``input-send-event`` routes these into the q35 i8042, so the kernel's
polled PS/2 driver sees real scancodes and mouse packets, not synthetic evdev
records.
"""

import json
import os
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


def wait_serial(log_path, marker, timeout):
    """Block until MARKER appears in the guest serial log.

    Host-side handshake for gates whose guest capture tool must be running
    before input is injected.  A fixed 'sleep N' races the boot on a loaded
    machine; waiting for a marker the guest prints when it is ready does not.
    """
    deadline = time.time() + timeout
    needle = marker.encode("utf-8")
    while time.time() < deadline:
        try:
            with open(log_path, "rb") as f:
                if needle in f.read():
                    return
        except OSError:
            pass
        time.sleep(0.25)
    raise SystemExit("qmp-input: marker %r not in %s within %gs" %
                     (marker, log_path, timeout))


def main():
    if len(sys.argv) not in (3, 4):
        raise SystemExit("usage: qmp-input.py SOCKET SCRIPT [SERIAL_LOG]")
    serial_log = sys.argv[3] if len(sys.argv) == 4 else None
    # Optional host-side timeline for latency measurements (A2 backlog 4).
    # Off by default: gates treat a non-empty qmp-input.log as a failure.
    timeline = os.environ.get("QMP_INPUT_TIMELINE")
    qmp = QMP(connect(sys.argv[1]))

    for raw in open(sys.argv[2], encoding="utf-8"):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        if timeline:
            with open(timeline, "a", encoding="utf-8") as tf:
                tf.write("%.6f %s\n" % (time.time(), line))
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
        elif op == "wait-serial":
            if serial_log is None:
                raise SystemExit("qmp-input: wait-serial needs SERIAL_LOG argv")
            wait_serial(serial_log, parts[1],
                        float(parts[2]) if len(parts) >= 3 else 180.0)
        else:
            raise SystemExit("qmp-input: unknown action %r" % line)
    qmp.sock.close()


if __name__ == "__main__":
    main()
