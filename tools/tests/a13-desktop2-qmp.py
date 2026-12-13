#!/usr/bin/env python3
# a13-desktop2-qmp: QMP stimulus for the A13 commit-gate desktop
# (WindowServer + AppKit). The guest driver (A64-interactive.py mode
# desktop2) starts WindowServer and RavynDesktop.app; this script syncs on
# the app's serial markers and drives the mouse/keyboard:
#   DESKTOP-APP-READY -> shot1
#   click button rect (app prints DESKTOP-BUTTON-RECT) -> DESKTOP-BUTTON-CLICK
#   -> shot2
#   click Shell menu-bar title (DESKTOP-MENUBAR-RECT) -> Terminal item action
#   (if WS has no menu tracking yet, Cmd-T key equivalent is the documented
#   fallback and is recorded as such) -> DESKTOP-TERMINAL-START -> A13-SHELL-OK
#   -> shot3 -> type "echo hi" Return -> shot4
# Exit: 0 ok, 1 timeout/error, 3 blocked (loader dead or WindowServer crash).
#
# Usage: a13-desktop2-qmp.py QMP_SOCK SERIAL_LOG OUT_DIR
import json
import os
import re
import socket
import sys
import time

sock_path, serial_path, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out_dir, exist_ok=True)


def log(msg):
    print("A13D2QMP %s" % msg, flush=True)


def read_serial():
    try:
        with open(serial_path, "rb") as f:
            return f.read()
    except OSError:
        return b""


def serial_text():
    return read_serial().decode("utf-8", "replace")


BLOCKED = (b"ExitBootServices failed after retries", b"FATAL: handoff",
           b"killed by signal 11 (SIGSEGV)", b"BLOCKED-VIDEO")


def blocked_reason():
    data = read_serial()
    for sig in BLOCKED:
        if sig in data:
            return sig.decode("utf-8", "replace")
    return None


def wait_serial(pattern, timeout, what):
    end = time.time() + timeout
    regex = hasattr(pattern, "search")
    while time.time() < end:
        data = read_serial()
        if (pattern.search(data) if regex else pattern in data):
            return True
        why = blocked_reason()
        if why:
            log("BLOCKED-CRASH: %s before %s" % (why, what))
            return False
        time.sleep(0.25)
    log("TIMEOUT waiting %s (%r) in serial" % (what, pattern))
    return False


# --- QMP connection --------------------------------------------------------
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
if "error" in qmp_read_response():
    log("FAIL qmp_capabilities")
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


def ppm_size(path):
    with open(path, "rb") as fp:
        data = fp.read(128)
    parts = data.split()
    return int(parts[1]), int(parts[2])


ABS_MAX = 32767


def click_abs(fx, fy, what):
    ax = max(0, min(ABS_MAX, int(fx * ABS_MAX)))
    ay = max(0, min(ABS_MAX, int(fy * ABS_MAX)))
    # No "device" argument (see a13-qmp.py): QEMU >= 11 aborts in
    # qemu_console_lookup_by_device_name() on the fixed text console.
    qmp({"execute": "input-send-event", "arguments": {"events": [
        {"type": "abs", "data": {"axis": "x", "value": ax}},
        {"type": "abs", "data": {"axis": "y", "value": ay}},
        {"type": "btn", "data": {"button": "left", "down": True}},
    ]}})
    time.sleep(0.2)
    qmp({"execute": "input-send-event", "arguments": {"events": [
        {"type": "btn", "data": {"button": "left", "down": False}}]}})
    log("CLICK %s at (%.3f,%.3f) abs=(%d,%d)" % (what, fx, fy, ax, ay))


def move_abs(fx, fy, what):
    ax = max(0, min(ABS_MAX, int(fx * ABS_MAX)))
    ay = max(0, min(ABS_MAX, int(fy * ABS_MAX)))
    qmp({"execute": "input-send-event", "arguments": {"events": [
        {"type": "abs", "data": {"axis": "x", "value": ax}},
        {"type": "abs", "data": {"axis": "y", "value": ay}}]}})
    log("MOVE %s at (%.3f,%.3f) abs=(%d,%d)" % (what, fx, fy, ax, ay))


def send_key(qcode, down=True):
    qmp({"execute": "input-send-event", "arguments": {"events": [
        {"type": "key", "data": {"key": {"type": "qcode", "data": qcode},
                                 "down": down}}]}})


def type_text(text):
    for ch in text:
        send_key("spc" if ch == " " else ch, True)
        time.sleep(0.04)
        send_key("spc" if ch == " " else ch, False)
        time.sleep(0.04)
    send_key("ret", True)
    time.sleep(0.04)
    send_key("ret", False)
    log("TYPED %r + Return" % text)


def parse_rect(name):
    m = re.search(r"%s (-?\d+) (-?\d+) (-?\d+) (\d+)" % name, serial_text())
    if not m:
        return None
    return tuple(int(x) for x in m.groups())


def main():
    if not wait_serial(b"DESKTOP-APP-READY", 420, "DESKTOP-APP-READY"):
        why = blocked_reason()
        return 3 if why else 1
    time.sleep(1.0)
    if not screendump("shot1.ppm"):
        return 1
    w, h = ppm_size(os.path.join(out_dir, "shot1.ppm"))

    br = parse_rect("DESKTOP-BUTTON-RECT-TOP")
    if br:
        bx, by, bw, bh = br
        fx = (bx + bw / 2.0) / w
        fy = (by + bh / 2.0) / h
    else:
        br = parse_rect("DESKTOP-BUTTON-RECT")
        if not br:
            log("FAIL no DESKTOP-BUTTON-RECT marker")
            return 1
        bx, by, bw, bh = br
        # AppKit screen coords are bottom-left; QMP/WS input is top-left.
        fx = (bx + bw / 2.0) / w
        fy = (h - (by + bh / 2.0)) / h
    # The click that activates an inactive app is swallowed by AppKit
    # (acceptsFirstMouse defaults to NO; WindowServer logs the
    # deactivate/activate pair for it), so click once to focus, then
    # once to press.
    click_abs(fx, fy, "button-focus")
    time.sleep(0.6)
    click_abs(fx, fy, "button")
    if not wait_serial(re.compile(rb"DESKTOP-BUTTON-CLICK \d+"), 90,
                       b"DESKTOP-BUTTON-CLICK"):
        return 1
    time.sleep(0.6)
    if not screendump("shot2.ppm"):
        return 1

    mb = parse_rect("DESKTOP-MENUBAR-RECT Shell")
    clicked_menu = False
    if mb:
        mx, my, mw, mh = mb
        # Apple-faithful press-drag-release (A20): press title, drag to
        # Terminal row, release. R1 hang = WS popup titlebar-drag swallow
        # (fixed; R2 tracking entered/exited). R2 plain-click run crashed
        # on tracking exit (_closeTrackingWindow) - A20 R3 carries
        # A20-CLOSE/A20-DEALLOC diagnostics to pinpoint + fix that crash;
        # Cmd-T fallback below only if the drag selects nothing.
        if os.environ.get("A13_MENU_FALLBACK_ONLY") == "1":
            log("NOTE A13_MENU_FALLBACK_ONLY=1: skipping menu mouse "
                "tracking (drain crash), straight to Cmd-T fallback")
        else:
            move_abs((mx + mw / 2.0) / w, 12.0 / h, "Shell-title")
            time.sleep(0.3)
            qmp({"execute": "input-send-event", "arguments": {"events": [
                {"type": "btn", "data": {"button": "left", "down": True}}]}})
            log("PRESS Shell-menu")
            time.sleep(0.8)
            move_abs((mx + mw / 2.0) / w, 40.0 / h, "Terminal-item")
            time.sleep(0.8)
            qmp({"execute": "input-send-event", "arguments": {"events": [
                {"type": "btn", "data": {"button": "left", "down": False}}]}})
            log("RELEASE Terminal-item")
            deadline = time.time() + 6
            while time.time() < deadline:
                if b"DESKTOP-TERMINAL-START" in read_serial():
                    clicked_menu = True
                    break
                time.sleep(0.25)
        if not clicked_menu:
            log("NOTE Shell menu drag-release did not select; falling "
                "back to Cmd-T key equivalent")
            send_key("meta_l", True)
            time.sleep(0.15)
            send_key("t", True)
            time.sleep(0.15)
            send_key("t", False)
            send_key("meta_l", False)
    else:
        log("FAIL no DESKTOP-MENUBAR-RECT Shell marker")
        return 1

    if not wait_serial(re.compile(rb"DESKTOP-TERMINAL-START \d+"), 120,
                       b"DESKTOP-TERMINAL-START"):
        return 1
    log("MENU-TERMINAL %s" % ("CLICK" if clicked_menu else "FALLBACK-CMD-T"))
    if not wait_serial(b"A13-SHELL-OK", 120, "A13-SHELL-OK"):
        return 1
    # Focus the terminal window the way a user does. AppKit's
    # -activateIgnoringOtherApps: is unimplemented and WS activates an app
    # only on a mouse-down inside one of its windows. The Terminal window
    # is created at content origin (100,100); (140,200) is inside it and
    # left of the desktop window (x 190..610), so the hit-test selects
    # Terminal even though WS scans overlapping windows bottom-first.
    click_abs(140.0 / w, (h - 200.0) / h, "terminal-focus")
    # A24: if the first focus click missed (window not yet registered in
    # WS), WS logs no term EVT; a user would click again - do that once,
    # bounded, instead of typing into the still-active Desktop app.
    _term_evt = re.compile(rb"A13-EVT code=1 .*app=org\.ravyn\.term")
    _deadline = time.time() + 3
    while time.time() < _deadline and not _term_evt.search(read_serial()):
        time.sleep(0.25)
    if not _term_evt.search(read_serial()):
        log("A24-FOCUS-RECLICK no term A13-EVT after first click")
        click_abs(140.0 / w, (h - 200.0) / h, "terminal-focus-retry")
        time.sleep(0.8)
    time.sleep(0.8)
    if not screendump("shot3.ppm"):
        return 1

    type_text("echo hi")
    if not wait_serial(b"A13-SHELL-CMD echo hi", 120,
                       "A13-SHELL-CMD echo hi"):
        return 1
    log("TYPED echo hi reached the shell")
    time.sleep(0.8)
    if not screendump("shot4.ppm"):
        return 1
    log("DONE all steps")
    return 0


try:
    rc = main()
except Exception as e:
    log("FAIL exception: %r" % (e,))
    rc = 1
log("EXIT %d" % rc)
sys.exit(rc)
