#!/usr/bin/env python3
"""Drive real QEMU PS/2 input through the HMP monitor socket.

xnu-boot.sh opens $OUT/monitor.sock when --screendump is passed.  We wait for
the guest tool to announce W2QMP-READY in serial.log, then inject keyboard and
mouse events with QEMU's HMP send-key / mouse_move / mouse_button commands so
the kernel's polled i8042 driver sees real scancodes and packets.

This lives in W2's lane (tools/tests/w2-*): it does not modify W3's
xnu-boot.sh.  The upstream --input-script path is filed as a cross-lane
request for the merger.
"""

import os
import socket
import sys
import time


def wait_for_ready(serial_log, timeout=180.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(serial_log, "rb") as fh:
                if b"W2QMP-READY" in fh.read():
                    return True
        except OSError:
            pass
        time.sleep(0.2)
    return False


def connect(path, timeout=30.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.connect(path)
            sock.settimeout(2.0)
            return sock
        except OSError:
            sock.close()
            time.sleep(0.2)
    raise SystemExit("w2-hmp-input: no monitor at %s" % path)


def read_prompt(sock, deadline):
    buf = b""
    while time.time() < deadline:
        if b"(qemu)" in buf and buf.rstrip().endswith(b"(qemu)"):
            return buf
        try:
            chunk = sock.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            break
        buf += chunk
    return buf


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: w2-hmp-input.py SERIAL_LOG MONITOR_SOCK")
    serial_log, monitor_sock = sys.argv[1:3]

    if not wait_for_ready(serial_log):
        raise SystemExit("w2-hmp-input: guest never announced W2QMP-READY")
    sock = connect(monitor_sock)
    deadline = time.time() + 60

    def send(cmd, pause=0.4):
        read_prompt(sock, deadline)
        sock.sendall((cmd + "\n").encode())
        read_prompt(sock, deadline)
        time.sleep(pause)

    # Keyboard: 'a', shift+'a', Return.  send-key presses and releases with a
    # 100 ms hold, producing a down and an up scancode for each.
    send("send-key A")
    send("send-key LEFTSHIFT")
    send("send-key RET")
    # Mouse: move (+10, -5) then a left click.  Give the poller time to drain
    # after each packet so frames stay distinct in the guest capture.
    send("mouse_move 10 -5")
    send("mouse_button 1")
    time.sleep(1.0)
    sock.close()
    print("w2-hmp-input: injected keys + mouse", file=sys.stderr)


if __name__ == "__main__":
    main()
