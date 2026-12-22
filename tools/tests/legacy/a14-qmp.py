#!/usr/bin/env python3
# a14-qmp: QMP screendump proof for the A14 WindowServer draw gate.
#
# Connects to the QMP socket A64-gate-boot opens for GATE_MODE=wsdraw
# (-device ramfb for the linear GOP, QMP at $OUT/qmp.sock), watches
# serial.log for the compositor marker WindowServer logs when it has
# painted the desktop background + RV_DRAW_PROOF rect
# (D16WS-DRAW-OK), then takes a screendump of the emulated display.
# The host-side PPM assertions live in a14-checkshots.py.
#
# Exit: 0 ok, 1 timeout/transport error, 3 blocked (loader never handed
# off, or WindowServer died before the marker).
#
# Usage: a14-qmp.py QMP_SOCK SERIAL_LOG OUT_DIR [MODE]
#   MODE=wswin waits for the a14wsclient window marker (A14-WSAPP-WINDOW-OK)
#   after the compositor shots and dumps shot3.ppm of the client window.
import json
import os
import socket
import sys
import time

sock_path, serial_path, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
qmode = sys.argv[4] if len(sys.argv) > 4 else "wsdraw"
os.makedirs(out_dir, exist_ok=True)


def log(msg):
    print("A14QMP %s" % msg, flush=True)


def read_serial():
    try:
        with open(serial_path, "rb") as f:
            return f.read()
    except OSError:
        return b""


LOADER_DEAD = (b"ExitBootServices failed after retries",
               b"FATAL: handoff")
CRASH = (b"WindowServer[", b"SIGBUS", b"crashed:")


def loader_dead():
    data = read_serial()
    return any(sig in data for sig in LOADER_DEAD)


def compositor_dead():
    data = read_serial()
    # The binary's own NSLog lines are prefixed "WindowServer[<ts>]"; a
    # fatal signal is reported by the kernel as "crashed:" or SIGBUS.
    return b"sending SIGBUS" in data or b"crashed:" in data


def wait_serial(pattern, timeout, what):
    end = time.time() + timeout
    while time.time() < end:
        data = read_serial()
        if pattern in data:
            return True
        if loader_dead():
            log("BLOCKED-LOADER-EBS: kernel never entered before %s" % what)
            return False
        if compositor_dead():
            log("BLOCKED-CRASH: WindowServer died before %s" % what)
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


def main():
    if not wait_serial(b"D16WS-DRAW-OK", 300, "D16WS-DRAW-OK"):
        if loader_dead() or compositor_dead():
            return 3
        return 1
    # The compositor recomposites every pass; give the emulated scanout a
    # moment to pick up the last full frame before dumping it.
    time.sleep(1.5)
    if not screendump("shot1.ppm"):
        return 1
    time.sleep(1.0)
    if not screendump("shot2.ppm"):
        return 1
    if qmode == "wswin":
        # Milestone 2: the client's window must reach the scanout too.
        if not wait_serial(b"A14-WSAPP-WINDOW-OK", 180,
                           "A14-WSAPP-WINDOW-OK"):
            return 3 if compositor_dead() else 1
        time.sleep(1.0)
        if not screendump("shot3.ppm"):
            return 1
    if qmode == "compat":
        # A18: the host-SDK Cocoa client's window must reach the scanout.
        # The driver echoes A15-COCOA-END after waiting for the client's
        # WINDOW-OK marker; the window is ordered front by then.
        if not wait_serial(b"A15-COCOA-END-72", 240, "A15-COCOA-END-72"):
            return 3 if compositor_dead() else 1
        time.sleep(2.0)
        if not screendump("shot3.ppm"):
            return 1
    log("DONE")
    return 0


try:
    rc = main()
except Exception as e:
    log("FAIL exception: %r" % (e,))
    rc = 1
log("EXIT %d" % rc)
sys.exit(rc)
