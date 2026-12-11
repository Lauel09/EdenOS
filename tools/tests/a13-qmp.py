#!/usr/bin/env python3
# a13-qmp: QMP stimulus for the A13 minimal-desktop gate (lane A13).
#
# Connects to the QMP socket A64-gate-boot opens for GATE_MODE=desktop
# (ramfb + virtio-keyboard-pci id=vkbd + virtio-tablet-pci id=vtab),
# watches serial.log for ravyndesk markers, and drives the desktop:
#   DESK-READY -> screendump shot1 -> click button -> DESK-CLICK ->
#   shot2 -> click Terminal menu item -> TERM-OPEN -> shot3 ->
#   send-key "echo hi" + Return -> TERM>> hi -> shot4.
# All coordinates are fractions of the guest display, so the script is
# resolution-independent (tablet ABS range is 0..32767 by spec).
# Exit: 0 ok, 1 timeout/error, 3 blocked (DESK-FAIL, or the loader never
# handed off: ExitBootServices failure is named in qmp.log).
#
# Usage: a13-qmp.py QMP_SOCK SERIAL_LOG OUT_DIR
import json
import os
import socket
import sys
import time

sock_path, serial_path, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out_dir, exist_ok=True)


def log(msg):
    print("A13QMP %s" % msg, flush=True)


def read_serial():
    try:
        with open(serial_path, "rb") as f:
            return f.read()
    except OSError:
        return b""


LOADER_DEAD = (b"ExitBootServices failed after retries",
               b"FATAL: handoff")


def loader_dead():
    data = read_serial()
    return any(sig in data for sig in LOADER_DEAD)


def wait_serial(pattern, timeout, what):
    end = time.time() + timeout
    while time.time() < end:
        data = read_serial()
        if pattern in data:
            return True
        if b"DESK-FAIL" in data:
            log("BLOCKED-VIDEO: serial shows DESK-FAIL before %s" % what)
            return False
        if loader_dead():
            log("BLOCKED-LOADER-EBS: kernel never entered "
                "(loader ExitBootServices failed) before %s" % what)
            return False
        time.sleep(0.25)
    log("TIMEOUT waiting %s (%r) in serial" % (what, pattern))
    return False


# --- QMP connection (socket appears only once QEMU starts) -----------------
sock = None
end = time.time() + 600
while time.time() < end:
    try:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        sock.settimeout(10)
        sock.connect(sock_path)
        break
    except OSError:
        if sock is not None:
            sock.close()
        sock = None
        time.sleep(0.5)
if sock is None:
    log("FAIL cannot connect to QMP socket %s" % sock_path)
    sys.exit(1)

f = sock.makefile("rb")


def qmp_read_response():
    while True:
        line = f.readline()
        if not line:
            raise EOFError("QMP socket closed")
        msg = json.loads(line.decode("utf-8", "replace"))
        if "return" in msg or "error" in msg:
            return msg
        # greeting / async event: keep reading


# Greeting: one {"QMP": {...}} line, not a command response (the response
# loop would keep waiting for a return/error that only comes after a
# command is sent).
_greet = json.loads(f.readline().decode("utf-8", "replace"))
if "QMP" not in _greet:
    log("FAIL unexpected QMP greeting: %r" % (_greet,))
    sys.exit(1)
sock.sendall(b'{"execute":"qmp_capabilities"}\n')
resp = qmp_read_response()
if "error" in resp:
    log("FAIL qmp_capabilities: %r" % (resp,))
    sys.exit(1)
log("CONNECTED QMP ready")


def qmp(cmd):
    sock.sendall((json.dumps(cmd) + "\n").encode("utf-8"))
    resp = qmp_read_response()
    if "error" in resp:
        raise RuntimeError("QMP %s error %r" % (cmd.get("execute"), resp["error"]))
    return resp.get("return")


def screendump(name):
    path = os.path.abspath(os.path.join(out_dir, name))
    qmp({"execute": "screendump", "arguments": {"filename": path}})
    end2 = time.time() + 30
    while time.time() < end2:
        try:
            if os.path.getsize(path) > 0:
                log("SHOT %s ok (%d bytes)" % (name, os.path.getsize(path)))
                return True
        except OSError:
            pass
        time.sleep(0.25)
    log("FAIL screendump %s produced no file" % name)
    return False


ABS_MAX = 32767


def click(fx, fy, what):
    ax = int(fx * ABS_MAX)
    ay = int(fy * ABS_MAX)
    events = [
        {"type": "abs", "data": {"axis": "x", "value": ax}},
        {"type": "abs", "data": {"axis": "y", "value": ay}},
        {"type": "btn", "data": {"button": "left", "down": True}},
    ]
    # No "device" argument: QEMU >= 11 aborts in
    # qemu_console_lookup_by_device_name() on its fixed text console
    # ("Property 'qemu-fixed-text-console.device' not found"). With no
    # device, QEMU routes to the unbound virtio-input handlers, which is
    # exactly the keyboard/tablet pair the gate attaches (same as the
    # x86_64 tools/qmp-input.py path).
    qmp({"execute": "input-send-event", "arguments": {"events": events}})
    time.sleep(0.25)
    qmp({"execute": "input-send-event", "arguments": {"events": [
             {"type": "btn", "data": {"button": "left", "down": False}}]}})
    log("CLICK %s at (%.3f,%.3f) abs=(%d,%d)" % (what, fx, fy, ax, ay))


def send_key(qcode):
    for down in (True, False):
        events = [{"type": "key",
                   "data": {"key": {"type": "qcode", "data": qcode},
                            "down": down}}]
        qmp({"execute": "input-send-event", "arguments": {"events": events}})
        time.sleep(0.08)


def type_text(text):
    for ch in text:
        qcode = "spc" if ch == " " else ch
        send_key(qcode)
        time.sleep(0.05)
    log("TYPED %r + Return" % text)
    send_key("ret")


def main():
    if not wait_serial(b"DESK-READY", 300, "DESK-READY"):
        if b"DESK-FAIL" in read_serial() or loader_dead():
            return 3
        return 1
    time.sleep(1.0)  # let the first frame settle in the emulated display
    if not screendump("shot1.ppm"):
        return 1
    if os.environ.get("A13_DRAW_ONLY") == "1":
        # Partial evidence: the desktop frame alone (no input producer).
        log("DONE shot1 only (A13_DRAW_ONLY=1)")
        return 0

    click(0.50, 0.55, "button")
    if not wait_serial(b"DESK-CLICK", 180, "DESK-CLICK"):
        return 1
    time.sleep(0.5)
    if not screendump("shot2.ppm"):
        return 1

    click(0.155, 0.017, "terminal-menu")
    if not wait_serial(b"TERM-OPEN", 120, "TERM-OPEN"):
        return 1
    time.sleep(1.0)
    if not screendump("shot3.ppm"):
        return 1

    type_text("echo hi")
    if not wait_serial(b"TERM>> hi", 120, "TERM>> hi"):
        return 1
    time.sleep(0.5)
    if not screendump("shot4.ppm"):
        return 1
    log("DONE all steps")
    return 0


try:
    rc = main()
except Exception as e:  # QMP transport errors are gate failures, loudly
    log("FAIL exception: %r" % (e,))
    rc = 1
log("EXIT %d" % rc)
sys.exit(rc)
