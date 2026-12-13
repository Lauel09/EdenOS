#!/usr/bin/env python3
# a19-qmp: QMP stimulus for the A19 commit gate (host-SDK compat-cocoa:
# menu bar Shell>Terminal, feedback NSButton, pty terminal window).
#
# Phase A (real input, non-fatal): wait A19-MAIN-OK -> shot1, click the
# button rect the app prints (A19-BUTTON-RECT-TOP) -> shot2, click the
# Shell menu title/item (A19-MENUBAR-RECT) with Cmd-T fallback -> shot3,
# type "echo hi" into the terminal -> shot4. Input-path blocks (A13 HID /
# WS menu tracking) are logged verbatim as BLOCKED-* and do not fail rc.
# Phase B (programmatic, gating): driver echoes A19-PHASE-B and relaunches
# with --a19-selftest; the same actions run in-process (prog=1 markers)
# -> shot5 (button clicked), shot6 (terminal open), shot7 (echo hi drawn).
# compat21 (A21 live-only, optional 4th arg "compat21"): no phase B, no
# Cmd-T fallback. Menu stimulus is a real press-drag-release on the
# Shell>Terminal row; rc0 iff prog=0 button click + prog=0 menu open +
# src=keyDown echo all land live. Shots 1-4 only; a19-checkshots.py in
# compat21 mode gates exactly those live shots.
# Exit: 0 ok, 1 transport/prog-phase failure, 3 blocked (loader/main dead).
#
# Usage: a19-qmp.py QMP_SOCK SERIAL_LOG OUT_DIR
import json
import os
import re
import socket
import sys
import time

sock_path, serial_path, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
MODE = sys.argv[4] if len(sys.argv) > 4 else "compat19"
if MODE not in ("compat19", "compat21", "compat22"):
    print("A19QMP FAIL bad mode %r (want compat19|compat21)" % MODE,
          flush=True)
    sys.exit(1)
os.makedirs(out_dir, exist_ok=True)


def log(msg):
    _p = {"compat21": "A21QMP", "compat22": "A22QMP"}.get(MODE, "A19QMP")
    print("%s %s" % (_p, msg), flush=True)


def read_serial():
    try:
        with open(serial_path, "rb") as f:
            return f.read()
    except OSError:
        return b""


def serial_text():
    return read_serial().decode("utf-8", "replace")


BLOCKED = (b"ExitBootServices failed after retries", b"FATAL: handoff",
           b"BLOCKED-VIDEO")
BLOCKED21 = BLOCKED + (b"killed by signal 11 (SIGSEGV)",
                       b"killed by signal 6 (SIGABRT)")


def blocked_reason():
    data = read_serial()
    for sig in (BLOCKED21 if MODE in ("compat21", "compat22") else BLOCKED):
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


def btn_abs(down, what):
    qmp({"execute": "input-send-event", "arguments": {"events": [
        {"type": "btn", "data": {"button": "left", "down": down}}]}})
    log("%s" % what)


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



def menubar_clusters(path):
    with open(path, "rb") as f:
        data = f.read()
    toks = []
    i = 0
    while len(toks) < 4:
        while i < len(data) and data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while data[i:i + 1] != b"\n":
                i += 1
            continue
        j = i
        while j < len(data) and not data[j:j + 1].isspace():
            j += 1
        toks.append(data[i:j])
        i = j
    i += 1
    w, h = int(toks[1]), int(toks[2])
    px = data[i:i + w * h * 3]
    if len(px) < w * h * 3:
        return []

    def dark(x, y):
        o = (y * w + x) * 3
        return px[o] < 110 and px[o + 1] < 110 and px[o + 2] < 110

    spans = []
    s = None
    last = None
    gap = 0
    for x in range(w):
        if any(dark(x, y) for y in range(min(23, h))):
            if s is None:
                s = x
            last = x
            gap = 0
        elif s is not None:
            gap += 1
            if gap >= 10:
                spans.append((s, last))
                s = None
                gap = 0
    if s is not None:
        spans.append((s, last))
    return spans


def drag_steps(x0, y0, x1, y1, w, h, what, steps=9):
    move_abs(x0 / w, y0 / h, what + "-press-pt")
    time.sleep(0.3)
    btn_abs(True, "PRESS " + what)
    time.sleep(0.3)
    for i in range(1, steps + 1):
        xi = x0 + (x1 - x0) * i / steps
        yi = y0 + (y1 - y0) * i / steps
        move_abs(xi / w, yi / h, "%s-step%d" % (what, i))
        time.sleep(0.12)
    time.sleep(0.3)
    btn_abs(False, "RELEASE " + what)


def _term_rect(path):
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        return None
    toks = []
    i = 0
    while len(toks) < 4:
        while i < len(data) and data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while data[i:i + 1] != b"\n":
                i += 1
            continue
        j = i
        while j < len(data) and not data[j:j + 1].isspace():
            j += 1
        toks.append(data[i:j])
        i = j
    i += 1
    tw, th = int(toks[1]), int(toks[2])
    px = data[i:i + tw * th * 3]
    if len(px) < tw * th * 3:
        return None

    def isw(x, y):
        o = (y * tw + x) * 3
        return (abs(px[o] - 250) <= 5 and abs(px[o + 1] - 250) <= 5
                and abs(px[o + 2] - 250) <= 5)

    rowmin = max(40, min(200, tw // 4))
    rows = [y for y in range(24, th)
            if sum(1 for x in range(tw) if isw(x, y)) >= rowmin]
    if not rows:
        return None
    y0, y1 = min(rows), max(rows)
    colmin = max(20, (y1 - y0 + 1) // 2)
    cols = [x for x in range(tw)
            if sum(1 for y in range(y0, y1 + 1) if isw(x, y)) >= colmin]
    if not cols:
        return None
    return (min(cols), y0, max(cols), y1)


def live_extra(w, h, clusters):
    pwd_ok = ls_ok = drag_ok = resize_ok = quit_ok = False
    tr = parse_rect("A19-TERM-RECT-TOP")
    if tr:
        tx, ty, tw, th = tr
        click_abs((tx + 40.0) / w, (ty + th / 2.0) / h, "terminal-focus2")
    time.sleep(0.8)
    type_text("pwd")
    pwd_ok = wait_serial(
        re.compile(rb"(?s)A19-TERM-KEY p.*A19-TERM-KEY w.*A19-TERM-KEY d"),
        60, b"TERM-KEY pwd sequence")
    log("TYPE-OK pwd reached the pty shell" if pwd_ok else
        "BLOCKED-TYPE-PWD no TERM-KEY p/w/d sequence in 60s")
    time.sleep(1.5)
    if not screendump("shot5.ppm"):
        return (pwd_ok, ls_ok, drag_ok, resize_ok, quit_ok)
    type_text("ls")
    ls_ok = wait_serial(
        re.compile(rb"(?s)A19-TERM-KEY l.*A19-TERM-KEY s"),
        60, b"TERM-KEY ls sequence")
    log("TYPE-OK ls reached the pty shell" if ls_ok else
        "BLOCKED-TYPE-LS no TERM-KEY l/s sequence in 60s")
    time.sleep(1.5)
    if not screendump("shot6.ppm"):
        return (pwd_ok, ls_ok, drag_ok, resize_ok, quit_ok)
    tf = parse_rect("A19-TERM-FRAME")
    if tf:
        wx, wy, ww, wh = tf
        title_y = (h - wy - wh) + 16.0
        drag_steps(wx + 170.0, title_y, wx + 260.0, title_y + 45.0,
                   w, h, "term-titlebar-drag")
        drag_ok = wait_serial(rb"A22-WIN-MOVED Terminal", 30,
                              b"A22-WIN-MOVED Terminal")
        if not drag_ok:
            log("NOTE no A22-WIN-MOVED marker; pixel gate (shot7) decides")
    else:
        log("BLOCKED-DRAG no A19-TERM-FRAME marker")
    time.sleep(1.5)
    if not screendump("shot7.ppm"):
        return (pwd_ok, ls_ok, drag_ok, resize_ok, quit_ok)
    r6 = _term_rect(os.path.join(out_dir, "shot6.ppm"))
    r7 = _term_rect(os.path.join(out_dir, "shot7.ppm"))
    pix_drag = bool(r6 and r7 and r7[0] - r6[0] >= 50 and r7[1] - r6[1] >= 25)
    log("DRAG-PIXEL shot6rect=%s shot7rect=%s moved=%s"
        % (r6, r7, pix_drag))
    drag_ok = bool(drag_ok or pix_drag)
    mf = re.findall(r"A22-WIN-MOVED Terminal (-?\d+) (-?\d+) (\d+) (\d+)",
                    serial_text())
    if mf:
        fx, fy, fw, fh = (int(v) for v in mf[-1])
    elif tf:
        fx, fy, fw, fh = tf[0] + 90, tf[1] - 45, tf[2], tf[3]
        log("NOTE no moved-frame marker; computed grip from drag delta")
    else:
        fx = fy = fw = fh = None
    if fx is not None:
        gx = fx + fw - 8.0
        gy = h - fy - 8.0
        drag_steps(gx, gy, gx + 110.0, gy + 70.0, w, h,
                   "term-grip-resize", steps=11)
        z_ok = wait_serial(rb"Z0-RESIZE-START", 20, b"Z0-RESIZE-START")
        r_ok = b"A22-WIN-RESIZED Terminal" in read_serial()
        resize_ok = bool(z_ok or r_ok)
        log("RESIZE-OK via %s" % ("WS Z0-RESIZE-START" if z_ok else
            "A22-WIN-RESIZED marker") if resize_ok else
            "BLOCKED-RESIZE no Z0-RESIZE-START/RESIZED marker in 20s")
    else:
        log("BLOCKED-RESIZE no terminal frame (marker or computed)")
    time.sleep(1.5)
    if not screendump("shot8.ppm"):
        return (pwd_ok, ls_ok, drag_ok, resize_ok, quit_ok)
    r8 = _term_rect(os.path.join(out_dir, "shot8.ppm"))
    pix_resize = bool(r7 and r8
                      and (r8[2] - r8[0]) >= (r7[2] - r7[0]) + 50
                      and (r8[3] - r8[1]) >= (r7[3] - r7[1]) + 40)
    log("RESIZE-PIXEL shot7rect=%s shot8rect=%s grew=%s" % (r7, r8, pix_resize))
    resize_ok = bool(resize_ok or pix_resize)
    cx0 = None
    if clusters:
        cx0 = (clusters[0][0] + clusters[0][1]) / 2.0
    if cx0 is not None:
        before = serial_text().count("A20-TRACK enter")
        move_abs(cx0 / w, 12.0 / h, "appmenu-title")
        time.sleep(0.3)
        btn_abs(True, "PRESS appmenu-Quit")
        time.sleep(0.8)
        win_x = None
        end4 = time.time() + 3
        while time.time() < end4:
            m4 = re.findall(r"A20-TRACK enter win=\{\{(-?\d+) -?\d+\} "
                            r"\{\d+ \d+\}\} items=\d+", serial_text())
            if len(m4) > before:
                win_x = int(m4[-1])
                break
            time.sleep(0.25)
        if win_x is not None and win_x > 60:
            move_abs(cx0 / w, 12.0 / h, "appmenu-title-cancel")
            time.sleep(0.3)
            btn_abs(False, "RELEASE-appmenu-Cancel")
            log("WRONG-TITLE popup win.x=%d is not the app menu; "
                "cancelled at title row" % win_x)
        else:
            move_abs(cx0 / w, 40.0 / h, "Quit-item")
            time.sleep(0.8)
            btn_abs(False, "RELEASE Quit-item")
            quit_ok = wait_serial(
                re.compile(rb"A20-TRACK item=Quit .*action=terminate:"),
                30, b"item=Quit action=terminate:")
            log("MENU-QUIT %s" % ("CLICK" if quit_ok else
                "BLOCKED-QUIT no terminate: marker in 30s"))
    else:
        log("BLOCKED-QUIT no app-menu title0 center from shot1 clusters")
    time.sleep(2.5)
    screendump("shot9.ppm")
    return (pwd_ok, ls_ok, drag_ok, resize_ok, quit_ok)


def live_main():
    if not wait_serial(b"A19-MAIN-OK", 420, "A19-MAIN-OK"):
        why = blocked_reason()
        return 3 if why else 1
    time.sleep(1.0)
    if not screendump("shot1.ppm"):
        return 1
    w, h = ppm_size(os.path.join(out_dir, "shot1.ppm"))
    click_ok = False
    br = parse_rect("A19-BUTTON-RECT-TOP")
    if br:
        bx, by, bw, bh = br
        fx = (bx + bw / 2.0) / w
        fy = (by + bh / 2.0) / h
        # R1: compat-cocoa is already active, so a focus+press pair
        # BOTH fired the button (clicks 1,2) and parity returned the
        # content to green (shot2 orange=0). Click once; only if the
        # inactive-app swallow eats it, click again.
        click_abs(fx, fy, "button")
        click_ok = wait_serial(
            re.compile(rb"A19-BUTTON-CLICK \d+ prog=0"), 8,
            b"A19-BUTTON-CLICK prog=0 (first click)")
        if not click_ok:
            click_abs(fx, fy, "button-after-focus")
            click_ok = wait_serial(
                re.compile(rb"A19-BUTTON-CLICK \d+ prog=0"), 60,
                b"A19-BUTTON-CLICK prog=0")
        log("CLICK-OK button action via QMP input" if click_ok else
            "BLOCKED-CLICK no A19-BUTTON-CLICK prog=0 in 60s "
            "(A13 HID/WSInput delivery)")
    else:
        log("BLOCKED-CLICK no A19-BUTTON-RECT-TOP marker")
    time.sleep(1.5)
    if not screendump("shot2.ppm"):
        return 1
    menu_ok = False
    mb = parse_rect("A19-MENUBAR-RECT Shell")
    # R1 lesson: printed rect width for title 0 ("compat-cocoa") was
    # 1px while the hit-test used real font widths, so the printed
    # Shell center (x=45) hit the app-menu title and release selected
    # Quit. The titles drawn in shot1 are ground truth: cluster the
    # menubar ink (rows 0..22), Shell is the 2nd cluster.
    clusters = menubar_clusters(os.path.join(out_dir, "shot1.ppm"))
    shell_cx = None
    if len(clusters) >= 2:
        shell_cx = (clusters[1][0] + clusters[1][1]) / 2.0
        log("MENUBAR ink clusters=%s ShellCX=%.0f" % (clusters, shell_cx))
    elif mb:
        shell_cx = mb[0] + mb[2] / 2.0
        log("MENUBAR ink scan clusters=%s; rect fallback CX=%.0f"
            % (clusters, shell_cx))
    if shell_cx is not None:
        for attempt in (1, 2):
            before = serial_text().count("A20-TRACK enter")
            move_abs(shell_cx / w, 12.0 / h, "Shell-title")
            time.sleep(0.3)
            btn_abs(True, "PRESS Shell-menu")
            time.sleep(0.8)
            win_x = None
            end3 = time.time() + 3
            while time.time() < end3:
                m3 = re.findall(r"A20-TRACK enter win=\{\{(-?\d+) -?\d+\} "
                                r"\{(\d+) \d+\}\} items=(\d+)",
                                serial_text())
                if len(m3) > before:
                    win_x = int(m3[-1][0])
                    break
                time.sleep(0.25)
            if win_x is not None and win_x < 60:
                move_abs(shell_cx / w, 12.0 / h, "Shell-title-cancel")
                time.sleep(0.3)
                btn_abs(False, "RELEASE-Title-Cancel")
                log("WRONG-TITLE popup win.x=%d is the app menu, not "
                    "Shell; cancelled at title row" % win_x)
                break
            move_abs(shell_cx / w, 40.0 / h, "Terminal-item")
            time.sleep(0.8)
            btn_abs(False, "RELEASE Terminal-item")
            if wait_serial(re.compile(rb"A19-TERM-OPEN .*prog=0"), 10,
                           b"A19-TERM-OPEN prog=0"):
                menu_ok = True
                break
            log("NOTE menu attempt %d did not open Terminal; retrying"
                % attempt)
            time.sleep(1.0)
    else:
        log("BLOCKED-MENU no Shell title center (ink scan + rect both "
            "unavailable)")
    log("MENU-TERMINAL %s" % ("CLICK" if menu_ok else
                              "BLOCKED-MENU no A19-TERM-OPEN prog=0 via "
                              "press-drag-release (WS menu tracking)"))
    # R2: at +1.0s shot3 white was still popup-only (18296) although
    # TERM-OPEN had printed - compositor lag. Settle longer.
    time.sleep(2.5)
    if not screendump("shot3.ppm"):
        return 1
    echo_ok = False
    if menu_ok:
        tr = parse_rect("A19-TERM-RECT-TOP")
        if tr:
            tx, ty, tw, th = tr
            click_abs((tx + 40.0) / w, (ty + th / 2.0) / h,
                      "terminal-focus")
        else:
            click_abs(140.0 / w, 120.0 / h, "terminal-focus")
        time.sleep(0.8)
        type_text("echo hi")
        echo_ok = wait_serial(
            re.compile(rb"A19-TERM-ECHO-HI src=keyDown"), 60,
            b"A19-TERM-ECHO-HI src=keyDown")
        log("TYPE-OK echo hi reached the pty shell via keyDown"
            if echo_ok else
            "BLOCKED-TYPE no A19-TERM-ECHO-HI src=keyDown in 60s "
            "(keyboard->AppKit->pty path)")
    else:
        log("BLOCKED-TYPE terminal never opened via live menu click")
    time.sleep(1.5)
    if not screendump("shot4.ppm"):
        return 1
    ok = click_ok and menu_ok and echo_ok
    if MODE == "compat22":
        log("DONE live-only click=%s menu=%s echo=%s"
            % (click_ok, menu_ok, echo_ok))
        if not (click_ok and menu_ok and echo_ok):
            return 1
        extra = live_extra(w, h, clusters)
        log("DONE compat22-extra pwd=%s ls=%s drag=%s resize=%s quit=%s"
            % tuple(extra))
        return 0 if all(extra) else 1
    log("DONE live-only click=%s menu=%s echo=%s"
        % (click_ok, menu_ok, echo_ok))
    return 0 if ok else 1


def main():
    if MODE in ("compat21", "compat22"):
        return live_main()
    if not wait_serial(b"A19-MAIN-OK", 420, "A19-MAIN-OK"):
        why = blocked_reason()
        return 3 if why else 1
    time.sleep(1.0)
    if not screendump("shot1.ppm"):
        return 1
    w, h = ppm_size(os.path.join(out_dir, "shot1.ppm"))

    br = parse_rect("A19-BUTTON-RECT-TOP")
    if br:
        bx, by, bw, bh = br
        fx = (bx + bw / 2.0) / w
        fy = (by + bh / 2.0) / h
        click_abs(fx, fy, "button-focus")
        time.sleep(0.6)
        click_abs(fx, fy, "button")
    else:
        log("BLOCKED-CLICK no A19-BUTTON-RECT-TOP marker")
    if wait_serial(re.compile(rb"A19-BUTTON-CLICK \d+ prog=0"), 60,
                   b"A19-BUTTON-CLICK prog=0"):
        log("CLICK-OK button action via QMP input")
    else:
        log("BLOCKED-CLICK no A19-BUTTON-CLICK prog=0 in 60s "
            "(A13 HID/WSInput delivery)")
    time.sleep(0.6)
    if not screendump("shot2.ppm"):
        return 1

    term_open = b"A19-TERM-OPEN" in read_serial()
    menu_how = "NONE"
    if not term_open:
        mb = parse_rect("A19-MENUBAR-RECT Shell")
        if mb:
            mx, my, mw, mh = mb
            click_abs((mx + mw / 2.0) / w, 12.0 / h, "Shell-menu")
            time.sleep(0.8)
            deadline = time.time() + 8
            while time.time() < deadline and not term_open:
                term_open = b"A19-TERM-OPEN" in read_serial()
                time.sleep(0.25)
            if not term_open:
                click_abs((mx + mw / 2.0) / w, 40.0 / h, "Terminal-item")
                deadline = time.time() + 8
                while time.time() < deadline and not term_open:
                    term_open = b"A19-TERM-OPEN" in read_serial()
                    time.sleep(0.25)
            menu_how = "CLICK" if term_open else "NONE"
        if not term_open:
            log("NOTE Shell menu clicks did not route; trying Cmd-T")
            send_key("meta_l", True)
            time.sleep(0.15)
            send_key("t", True)
            time.sleep(0.15)
            send_key("t", False)
            send_key("meta_l", False)
            term_open = wait_serial(
                re.compile(rb"A19-TERM-OPEN .*prog=0"), 60,
                b"A19-TERM-OPEN prog=0")
            menu_how = "CMD-T" if term_open else "NONE"
    log("MENU-TERMINAL %s" % ("OK-" + menu_how if term_open else
                              "BLOCKED-MENU no A19-TERM-OPEN prog=0 "
                              "(WS menu tracking / key-equivalent path)"))
    time.sleep(0.8)
    if not screendump("shot3.ppm"):
        return 1

    if term_open:
        tr = parse_rect("A19-TERM-RECT-TOP")
        if tr:
            tx, ty, tw, th = tr
            click_abs((tx + 40.0) / w, (ty + th / 2.0) / h, "terminal-focus")
        else:
            click_abs(140.0 / w, 120.0 / h, "terminal-focus")
        time.sleep(0.8)
        type_text("echo hi")
        if wait_serial(re.compile(rb"A19-TERM-ECHO-HI src=keyDown"), 60,
                       b"A19-TERM-ECHO-HI src=keyDown"):
            log("TYPE-OK echo hi reached the pty shell via keyDown")
        else:
            log("BLOCKED-TYPE no A19-TERM-ECHO-HI src=keyDown in 60s "
                "(keyboard->AppKit->pty path)")
    else:
        log("BLOCKED-TYPE terminal never opened in phase A")
    time.sleep(0.8)
    if not screendump("shot4.ppm"):
        return 1

    if not wait_serial(b"A19-PHASE-17", 600, "A19-PHASE-17"):
        log("FAIL phase B never signalled by driver")
        return 1
    prog_ok = True
    if not wait_serial(re.compile(rb"A19-BUTTON-CLICK \d+ prog=1"), 180,
                       b"A19-BUTTON-CLICK prog=1"):
        prog_ok = False
    time.sleep(2.0)
    if not screendump("shot5.ppm"):
        return 1
    if not wait_serial(re.compile(rb"A19-TERM-OPEN .*prog=1"), 180,
                       b"A19-TERM-OPEN prog=1"):
        prog_ok = False
    time.sleep(1.5)
    if not screendump("shot6.ppm"):
        return 1
    if not wait_serial(b"A19-TERM-ECHO-HI src=selftest", 180,
                       b"A19-TERM-ECHO-HI src=selftest"):
        prog_ok = False
    time.sleep(0.5)
    if not screendump("shot7.ppm"):
        return 1
    log("DONE phaseA-input-recorded phaseB-prog=%s" % prog_ok)
    return 0 if prog_ok else 1


try:
    rc = main()
except Exception as e:
    log("FAIL exception: %r" % (e,))
    rc = 1
log("EXIT %d" % rc)
sys.exit(rc)
