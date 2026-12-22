#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Unified QEMU serial + QMP HID + PPM framebuffer E2E driver for
HB-P7-dock-polish-gate.sh (arm64 HVF + amd64 TCG).

Verifies all 7 P7-T8 Dock polish checks end-to-end:
  1. DOCK_BIN_ISOLATION (tile[0]=Alacritty + host lipo/otool checked by caller)
  2. GLASS_AND_HIRES_ICONS (non-flat multi-color icons + Light/Dark shelf delta)
  3. HOVER_MAGNIFY_AND_TOOLTIP (QMP hover -> magnification + tooltip pill + PPM delta)
  4. RUNNING_DOT_AND_TRANSIENT_TILE (launch unpinned app -> transient tile + dot -> SIGKILL -> 0 ghosts)
  5. RIGHT_CLICK_CONTEXT_MENU_PERSIST (right-click -> Keep in Dock -> plist -> Remove -> Quit SIGTERM)
  6. APPLICATIONS_STACK_POPUP (click /Applications stack -> grid popup + PPM delta -> Esc & outside-click dismiss)
  7. ZERO_PANICS_ZERO_CRASHES (0 kernel panics, 0 ReportCrash corpses)
"""
import json
import os
import re
import select
import socket
import subprocess
import sys
import time


def parse_ppm(path):
    data = open(path, "rb").read()
    if not data.startswith(b"P6"):
        raise RuntimeError(f"Not a P6 PPM: {path}")
    i = 2
    tokens = []
    n = len(data)
    while len(tokens) < 3 and i < n:
        while i < n and data[i] in b" \t\r\n":
            i += 1
        if i < n and data[i] == ord("#"):
            while i < n and data[i] != ord("\n"):
                i += 1
            continue
        j = i
        while j < n and data[j] not in b" \t\r\n":
            j += 1
        tokens.append(data[i:j].decode("ascii"))
        i = j
    i += 1  # single whitespace byte after maxval
    w, h, maxv = int(tokens[0]), int(tokens[1]), int(tokens[2])
    rgb = data[i : i + w * h * 3]
    if len(rgb) < w * h * 3:
        raise RuntimeError(f"Truncated PPM {path}: got {len(rgb)} want {w*h*3}")
    return w, h, rgb


def rect_stats(w, h, rgb, x0, y0, x1, y1):
    x0 = max(0, min(w, int(x0)))
    x1 = max(0, min(w, int(x1)))
    y0 = max(0, min(h, int(y0)))
    y1 = max(0, min(h, int(y1)))
    colors = set()
    luma_sum = 0.0
    cnt = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            p = row + x * 3
            r, g, b = rgb[p], rgb[p + 1], rgb[p + 2]
            colors.add((r >> 2, g >> 2, b >> 2))
            luma_sum += 0.299 * r + 0.587 * g + 0.114 * b
            cnt += 1
    return len(colors), (luma_sum / cnt if cnt else 0.0)


def rect_diff_count(w, h, rgb1, rgb2, x0, y0, x1, y1, thresh=12):
    x0 = max(0, min(w, int(x0)))
    x1 = max(0, min(w, int(x1)))
    y0 = max(0, min(h, int(y0)))
    y1 = max(0, min(h, int(y1)))
    changed = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            p = row + x * 3
            if (
                abs(rgb1[p] - rgb2[p]) > thresh
                or abs(rgb1[p + 1] - rgb2[p + 1]) > thresh
                or abs(rgb1[p + 2] - rgb2[p + 2]) > thresh
            ):
                changed += 1
    return changed


class QMPClient:
    def __init__(self, pipe_base):
        self.pipe_base = pipe_base
        self.wf = None
        self.rf = None

    def connect(self, proc=None, err_path=None, timeout=60.0):
        pin = self.pipe_base + ".in"
        pout = self.pipe_base + ".out"
        dl = time.time() + timeout
        while time.time() < dl:
            if proc is not None and proc.poll() is not None:
                err_txt = ""
                if err_path and os.path.exists(err_path):
                    err_txt = open(err_path, "r", errors="replace").read().strip()
                raise RuntimeError(f"QEMU exited ({proc.returncode}) before QMP ready: {err_txt}")
            if os.path.exists(pin) and os.path.exists(pout):
                wfd = os.open(pin, os.O_RDWR)
                rfd = os.open(pout, os.O_RDWR)
                self.wf = os.fdopen(wfd, "wb", buffering=0)
                self.rf = os.fdopen(rfd, "rb", buffering=0)
                while time.time() < dl:
                    if proc is not None and proc.poll() is not None:
                        err_txt = open(err_path, "r", errors="replace").read().strip() if (err_path and os.path.exists(err_path)) else ""
                        raise RuntimeError(f"QEMU exited ({proc.returncode}) before QMP greeting: {err_txt}")
                    r, _, _ = select.select([self.rf], [], [], 0.5)
                    if r:
                        self.rf.readline()
                        self.wf.write(b'{"execute":"qmp_capabilities"}\n')
                        self.rf.readline()
                        return
            time.sleep(0.25)
        err_txt = ""
        if err_path and os.path.exists(err_path):
            err_txt = open(err_path, "r", errors="replace").read().strip()
        raise RuntimeError(f"QMP connect timeout: {self.pipe_base} stderr={err_txt}")

    def cmd(self, execute, arguments=None):
        msg = {"execute": execute}
        if arguments is not None:
            msg["arguments"] = arguments
        self.wf.write((json.dumps(msg) + "\n").encode("utf-8"))
        while True:
            line = self.rf.readline()
            if not line:
                raise RuntimeError("QMP EOF")
            obj = json.loads(line.decode("utf-8", "replace"))
            if "return" in obj or "error" in obj:
                if "error" in obj:
                    raise RuntimeError(f"QMP error on {execute}: {obj['error']}")
                return obj["return"]

    def move_abs(self, x, y, disp_w, disp_h):
        ax = max(0, min(32767, int(round(x * 32767.0 / disp_w))))
        ay = max(0, min(32767, int(round(y * 32767.0 / disp_h))))
        self.cmd(
            "input-send-event",
            {
                "events": [
                    {"type": "abs", "data": {"axis": "x", "value": ax}},
                    {"type": "abs", "data": {"axis": "y", "value": ay}},
                ]
            },
        )
        time.sleep(0.18)

    def click_abs(self, x, y, disp_w, disp_h, button="left"):
        self.move_abs(x, y, disp_w, disp_h)
        self.cmd(
            "input-send-event",
            {"events": [{"type": "btn", "data": {"down": True, "button": button}}]},
        )
        time.sleep(0.12)
        self.cmd(
            "input-send-event",
            {"events": [{"type": "btn", "data": {"down": False, "button": button}}]},
        )
        time.sleep(0.25)

    def send_key(self, qcode):
        self.cmd(
            "input-send-event",
            {"events": [{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}]},
        )
        time.sleep(0.12)
        self.cmd(
            "input-send-event",
            {"events": [{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}]},
        )
        time.sleep(0.20)

    def screendump(self, path):
        if os.path.exists(path):
            os.remove(path)
        self.cmd("screendump", {"filename": path})
        return parse_ppm(path)

    def close(self):
        for x in (self.wf, self.rf):
            try:
                if x:
                    x.close()
            except Exception:
                pass


class SerialGuest:
    def __init__(self, proc, log_path):
        self.proc = proc
        self.fd = proc.stdout.fileno()
        self.logf = open(log_path, "wb", buffering=0)
        self.buf = bytearray()
        self.seq = 0

    def _clean(self, raw_bytes):
        s = raw_bytes.decode("utf-8", "replace").replace("\r", "")
        return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

    def pump_until(self, pattern, timeout=60.0):
        rx = re.compile(pattern, re.M)
        dl = time.time() + timeout
        while time.time() < dl:
            if self.proc.poll() is not None:
                raise RuntimeError(f"QEMU exited early with code {self.proc.returncode}")
            r, _, _ = select.select([self.fd], [], [], 0.25)
            if r:
                chunk = os.read(self.fd, 8192)
                if chunk:
                    self.logf.write(chunk)
                    self.buf.extend(chunk)
            txt = self._clean(self.buf)
            if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
                raise RuntimeError("Kernel panic detected on serial console")
            m = rx.search(txt)
            if m:
                return m, txt
        raise RuntimeError(f"Timeout waiting for serial pattern: {pattern}")

    def login_root(self, timeout=180.0):
        self.pump_until(r"login:", timeout=timeout)
        self.proc.stdin.write(b"root\n")
        self.proc.stdin.flush()
        time.sleep(2.0)
        # Verify shell is responsive
        self.run("echo SHELL_READY", timeout=30.0)

    def run(self, cmd, timeout=30.0):
        self.seq += 1
        bmark = f"__BEGIN_{self.seq}__"
        emark = f"__END_{self.seq}__"
        line = f"printf '\\n%s\\n' {bmark}; {cmd}; printf '\\n%s\\n' {emark}\n"
        self.proc.stdin.write(line.encode("utf-8"))
        self.proc.stdin.flush()
        _, txt = self.pump_until(rf"^{re.escape(emark)}$", timeout=timeout)
        lines = txt.splitlines()
        bi = -1
        ei = -1
        for i in range(len(lines) - 1, -1, -1):
            s = lines[i].strip()
            if ei < 0 and s == emark:
                ei = i
            elif ei >= 0 and s == bmark:
                bi = i
                break
        if bi < 0 or ei <= bi:
            return ""
        return "\n".join(ln for ln in lines[bi + 1 : ei] if ln.strip() != "")

    def close(self):
        try:
            self.logf.close()
        except Exception:
            pass


def parse_dock_ready(txt):
    info = {"tiles": [], "stack": None, "tooltip": None, "ctx_menu": None, "ctx_items": []}
    for ln in txt.splitlines():
        ln = ln.strip()
        if ln.startswith("ready="):
            for kv in ln.split():
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    if k == "tiles":
                        k = "tile_count"
                    try:
                        info[k] = int(v)
                    except ValueError:
                        info[k] = v
        elif ln.startswith("tile["):
            m = re.match(
                r"tile\[(\d+)\]=(\S+)\s+cx=(\d+)\s+cy=(\d+)\s+running=(\d+)\s+min=(\d+)\s+badge=(\S*)\s+pinned=(\d+)\s+scale=([0-9.]+)\s+icon_src=(\d+)\s+pid=(\d+)",
                ln,
            )
            if m:
                info["tiles"].append(
                    {
                        "idx": int(m.group(1)),
                        "name": m.group(2),
                        "cx": int(m.group(3)),
                        "cy": int(m.group(4)),
                        "running": int(m.group(5)),
                        "min": int(m.group(6)),
                        "badge": m.group(7),
                        "pinned": int(m.group(8)),
                        "scale": float(m.group(9)),
                        "icon_src": int(m.group(10)),
                        "pid": int(m.group(11)),
                    }
                )
        elif ln.startswith("stack=Applications"):
            m = re.match(
                r"stack=Applications\s+cx=(\d+)\s+cy=(\d+)\s+open=(\d+)\s+items=(\d+)\s+popup_x=(\d+)\s+popup_y=(\d+)\s+popup_w=(\d+)\s+popup_h=(\d+)",
                ln,
            )
            if m:
                info["stack"] = {
                    "cx": int(m.group(1)),
                    "cy": int(m.group(2)),
                    "open": int(m.group(3)),
                    "items": int(m.group(4)),
                    "popup_x": int(m.group(5)),
                    "popup_y": int(m.group(6)),
                    "popup_w": int(m.group(7)),
                    "popup_h": int(m.group(8)),
                }
        elif ln.startswith("tooltip "):
            m = re.match(r"tooltip\s+visible=(\d+)\s+text=(\S+)\s+scale=([0-9.]+)", ln)
            if m:
                info["tooltip"] = {
                    "visible": int(m.group(1)),
                    "text": m.group(2),
                    "scale": float(m.group(3)),
                }
        elif ln.startswith("ctx_menu "):
            m = re.match(r"ctx_menu\s+open=(\d+)\s+tile=(\S+)\s+x=(\d+)\s+y=(\d+)\s+w=(\d+)\s+h=(\d+)\s+items=(\d+)", ln)
            if m:
                info["ctx_menu"] = {
                    "open": int(m.group(1)),
                    "tile": m.group(2),
                    "x": int(m.group(3)),
                    "y": int(m.group(4)),
                    "w": int(m.group(5)),
                    "h": int(m.group(6)),
                    "items": int(m.group(7)),
                }
        elif ln.startswith("ctx_item["):
            m = re.match(r"ctx_item\[(\d+)\]=(.+)\s+action=(\d+)\s+cx=(\d+)\s+cy=(\d+)", ln)
            if m:
                info["ctx_items"].append(
                    {
                        "idx": int(m.group(1)),
                        "label": m.group(2).strip(),
                        "action": int(m.group(3)),
                        "cx": int(m.group(4)),
                        "cy": int(m.group(5)),
                    }
                )
    return info


_POLL_SCALE = 1.0


def poll_dock(guest, pred, timeout=12.0, interval=0.35, scale=True):
    eff_timeout = timeout * _POLL_SCALE if scale else timeout
    dl = time.time() + eff_timeout
    last = None
    while time.time() < dl:
        raw = guest.run("cat /tmp/dock.ready 2>/dev/null || true", timeout=20.0)
        last = parse_dock_ready(raw)
        if pred(last):
            return last
        time.sleep(interval)
    return last


def main():
    global _POLL_SCALE
    arch = sys.argv[1]
    _POLL_SCALE = 3.0 if arch == "amd64" else 1.0
    out_dir = sys.argv[2]
    timeout_s = float(sys.argv[3])
    qemu_argv = sys.argv[4:]

    qmp_pipe = os.path.join(out_dir, "qmp")
    for ext in (".in", ".out"):
        p = qmp_pipe + ext
        if os.path.exists(p):
            os.remove(p)
        os.mkfifo(p)

    errf = open(os.path.join(out_dir, "qemu.stderr"), "wb", buffering=0)
    proc = subprocess.Popen(
        qemu_argv,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=errf,
        bufsize=0,
    )
    guest = SerialGuest(proc, os.path.join(out_dir, "serial.log"))
    qmp = QMPClient(qmp_pipe)
    fails = 0

    def report(name, ok, detail=""):
        nonlocal fails
        tag = "PASS" if ok else "FAIL"
        if not ok:
            fails += 1
        print(f"  {tag}  [{arch}] {name}" + (f" ({detail})" if detail else ""), flush=True)

    try:
        qmp.connect(proc=proc, err_path=os.path.join(out_dir, "qemu.stderr"), timeout=60.0)
        guest.login_root(timeout=min(220.0, timeout_s * 0.6))

        # Bring up clean desktop session: autologin + wait for single launchd/loginwindow Dock.app
        wait_iters = 30 if arch == "amd64" else 8
        guest.run(
            "touch /etc/eden-autologin; "
            "rm -f /tmp/dock.ready /var/root/Library/Preferences/com.apple.dock.plist /var/root/Library/Preferences/.GlobalPreferences.plist; "
            "killall loginwindow Dock 2>/dev/null || true; "
            "sleep 5; "
            "ps -axo comm | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 & sleep 1); "
            "ps -axo comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
            f"i=0; while [ $i -lt {wait_iters} ]; do [ -f /tmp/dock.ready ] && break; ps -axo comm | grep -q '[D]ock' && break; sleep 1; i=$((i+1)); done; "
            "ps -axo comm | grep -q '[D]ock' || ps -axo comm | grep -q '[l]oginwindow' || (/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 &)",
            timeout=60.0 if arch == "amd64" else 35.0,
        )

        st = poll_dock(
            guest,
            lambda d: d.get("ready") == 1 and len(d["tiles"]) >= 1,
            timeout=60.0 if arch == "amd64" else 25.0,
            scale=False,
        )
        if not st or st.get("ready") != 1:
            dock_log = guest.run("cat /tmp/dock.log 2>/dev/null || true")
            raise RuntimeError(f"Dock did not become ready. dock.log:\n{dock_log}")

        # 1. DOCK_BIN_ISOLATION (guest tile[0]=Alacritty contract; host lipo/otool already checked)
        t0 = st["tiles"][0] if st["tiles"] else None
        ok_iso = bool(t0 and t0["name"] == "Alacritty" and t0["pinned"] == 1)
        report(
            "DOCK_BIN_ISOLATION",
            ok_iso,
            f"tile[0]={t0['name'] if t0 else 'none'} pinned={t0['pinned'] if t0 else -1} tiles={len(st['tiles'])}",
        )

        # Capture framebuffer dimensions
        disp_w, disp_h, _ = qmp.screendump(os.path.join(out_dir, "probe_dim.ppm"))
        qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
        time.sleep(0.4)

        # 2. GLASS_AND_HIRES_ICONS
        w, h, rgb_light = qmp.screendump(os.path.join(out_dir, "light.ppm"))
        dock_x, dock_y, dock_w, dock_h = st["x"], st["y"], st["w"], st["h"]
        # Check icon color richness across pinned tiles
        max_tile_colors = 0
        hires_src_tiles = 0
        for t in st["tiles"]:
            if t["icon_src"] > 0:
                hires_src_tiles += 1
            c_cnt, _ = rect_stats(w, h, rgb_light, t["cx"] - 20, t["cy"] - 20, t["cx"] + 20, t["cy"] + 20)
            if c_cnt > max_tile_colors:
                max_tile_colors = c_cnt

        # Sample shelf margin (left of first tile inside pill)
        shelf_x0 = max(dock_x + 10, st["tiles"][0]["cx"] - 36)
        shelf_x1 = min(w - 1, shelf_x0 + 10)
        shelf_y0 = dock_y + 64
        shelf_y1 = dock_y + dock_h - 10
        _, luma_light = rect_stats(w, h, rgb_light, shelf_x0, shelf_y0, shelf_x1, shelf_y1)

        # Toggle Dark Mode via AppleInterfaceStyle
        guest.run(
            "mkdir -p /var/root/Library/Preferences; "
            "printf '<?xml version=\"1.0\" encoding=\"UTF-8\"?><!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\"><plist version=\"1.0\"><dict><key>AppleInterfaceStyle</key><string>Dark</string></dict></plist>\n' > /var/root/Library/Preferences/.GlobalPreferences.plist; "
            "defaults write -g AppleInterfaceStyle Dark 2>/dev/null || true",
            timeout=15.0,
        )
        st_dark = poll_dock(guest, lambda d: d.get("dark") == 1, timeout=10.0)
        time.sleep(0.4)
        _, _, rgb_dark = qmp.screendump(os.path.join(out_dir, "dark.ppm"))
        _, luma_dark = rect_stats(w, h, rgb_dark, shelf_x0, shelf_y0, shelf_x1, shelf_y1)
        shelf_diff = rect_diff_count(w, h, rgb_light, rgb_dark, dock_x, dock_y + 60, dock_x + dock_w, dock_y + dock_h)

        ok_glass = (
            max_tile_colors >= 18
            and hires_src_tiles >= 1
            and st_dark.get("dark") == 1
            and shelf_diff >= 400
            and (luma_light - luma_dark) >= 20.0
        )
        report(
            "GLASS_AND_HIRES_ICONS",
            ok_glass,
            f"max_colors={max_tile_colors} hires_src={hires_src_tiles} luma_light={luma_light:.1f} luma_dark={luma_dark:.1f} shelf_diff={shelf_diff}",
        )

        # Restore Light Mode
        guest.run("defaults delete -g AppleInterfaceStyle 2>/dev/null || true; rm -f /var/root/Library/Preferences/.GlobalPreferences.plist", timeout=15.0)
        poll_dock(guest, lambda d: d.get("dark") == 0, timeout=8.0)

        # 3. HOVER_MAGNIFY_AND_TOOLTIP
        qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
        time.sleep(0.4)
        _, _, rgb_pre_hov = qmp.screendump(os.path.join(out_dir, "pre_hover.ppm"))
        st = poll_dock(guest, lambda d: d.get("ready") == 1, timeout=5.0)
        t0 = st["tiles"][0]
        qmp.move_abs(t0["cx"], t0["cy"], disp_w, disp_h)
        st_hov = poll_dock(
            guest,
            lambda d: d.get("tooltip") is not None and d["tiles"] and d["tiles"][0]["scale"] >= 1.20,
            timeout=8.0,
        )
        time.sleep(0.35)
        _, _, rgb_hov = qmp.screendump(os.path.join(out_dir, "hover.ppm"))
        hov_diff = rect_diff_count(w, h, rgb_pre_hov, rgb_hov, dock_x, dock_y, dock_x + dock_w, dock_y + 70)
        hov_scale = st_hov["tiles"][0]["scale"] if st_hov["tiles"] else 1.0
        hov_tip = st_hov["tooltip"]["text"] if st_hov.get("tooltip") else ""
        ok_hov = hov_scale >= 1.20 and hov_tip == t0["name"] and hov_diff >= 150
        report(
            "HOVER_MAGNIFY_AND_TOOLTIP",
            ok_hov,
            f"scale={hov_scale:.2f} tooltip={hov_tip} diff_px={hov_diff}",
        )
        qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
        time.sleep(0.3)

        # 4. RUNNING_DOT_AND_TRANSIENT_TILE
        guest.run("/usr/local/share/DockProbeApp.app/Contents/MacOS/DockProbeApp >/tmp/probeapp.log 2>&1 &", timeout=15.0)
        st_run = poll_dock(
            guest,
            lambda d: any(t["name"] == "DockProbeApp" and t["running"] == 1 and t["pinned"] == 0 for t in d["tiles"]),
            timeout=12.0,
        )
        pt = next((t for t in st_run["tiles"] if t["name"] == "DockProbeApp"), None)
        appeared = bool(pt and pt["running"] == 1 and pt["pinned"] == 0)

        guest.run("killall -9 DockProbeApp 2>/dev/null || true", timeout=15.0)
        st_gone = poll_dock(
            guest,
            lambda d: not any(t["name"] == "DockProbeApp" for t in d["tiles"]),
            timeout=10.0,
        )
        vanished = not any(t["name"] == "DockProbeApp" for t in st_gone["tiles"])
        report(
            "RUNNING_DOT_AND_TRANSIENT_TILE",
            appeared and vanished,
            f"appeared={appeared} pid={pt['pid'] if pt else 0} vanished={vanished}",
        )

        # 5. RIGHT_CLICK_CONTEXT_MENU_PERSIST
        guest.run("/usr/local/share/DockProbeApp.app/Contents/MacOS/DockProbeApp >/tmp/probeapp2.log 2>&1 &", timeout=15.0)
        st_ctx0 = poll_dock(
            guest,
            lambda d: any(t["name"] == "DockProbeApp" and t["running"] == 1 and t["pinned"] == 0 for t in d["tiles"]),
            timeout=12.0,
        )
        pt = next((t for t in st_ctx0["tiles"] if t["name"] == "DockProbeApp"), None)
        ctx_ok_keep = False
        ctx_ok_plist_add = False
        ctx_ok_remove = False
        ctx_ok_plist_rem = False
        ctx_ok_quit = False
        if pt:
            # Right-click -> Keep in Dock
            qmp.click_abs(pt["cx"], pt["cy"], disp_w, disp_h, button="right")
            st_m1 = poll_dock(guest, lambda d: d.get("ctx_menu") is not None and d["ctx_menu"]["open"] == 1, timeout=8.0)
            keep_it = next((it for it in st_m1["ctx_items"] if it["action"] == 2), None)
            if keep_it:
                qmp.click_abs(keep_it["cx"], keep_it["cy"], disp_w, disp_h, button="left")
                st_pinned = poll_dock(
                    guest,
                    lambda d: any(t["name"] == "DockProbeApp" and t["pinned"] == 1 for t in d["tiles"]),
                    timeout=8.0,
                )
                ctx_ok_keep = any(t["name"] == "DockProbeApp" and t["pinned"] == 1 for t in st_pinned["tiles"])
                plist_txt = guest.run("cat /var/root/Library/Preferences/com.apple.dock.plist 2>/dev/null || true")
                ctx_ok_plist_add = "DockProbeApp.app" in plist_txt

            # Right-click -> Remove from Dock
            qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
            time.sleep(0.25)
            st_cur = poll_dock(guest, lambda d: any(t["name"] == "DockProbeApp" for t in d["tiles"]), timeout=6.0)
            pt2 = next((t for t in st_cur["tiles"] if t["name"] == "DockProbeApp"), None)
            if pt2 and ctx_ok_keep:
                qmp.click_abs(pt2["cx"], pt2["cy"], disp_w, disp_h, button="right")
                st_m2 = poll_dock(guest, lambda d: d.get("ctx_menu") is not None and d["ctx_menu"]["open"] == 1, timeout=8.0)
                rem_it = next((it for it in st_m2["ctx_items"] if it["action"] == 3), None)
                if rem_it:
                    qmp.click_abs(rem_it["cx"], rem_it["cy"], disp_w, disp_h, button="left")
                    st_unpinned = poll_dock(
                        guest,
                        lambda d: any(t["name"] == "DockProbeApp" and t["pinned"] == 0 for t in d["tiles"]),
                        timeout=8.0,
                    )
                    ctx_ok_remove = any(t["name"] == "DockProbeApp" and t["pinned"] == 0 for t in st_unpinned["tiles"])
                    plist_txt2 = guest.run("cat /var/root/Library/Preferences/com.apple.dock.plist 2>/dev/null || true")
                    ctx_ok_plist_rem = "DockProbeApp.app" not in plist_txt2

            # Right-click -> Quit (SIGTERM)
            qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
            time.sleep(0.25)
            st_cur2 = poll_dock(guest, lambda d: any(t["name"] == "DockProbeApp" for t in d["tiles"]), timeout=6.0)
            pt3 = next((t for t in st_cur2["tiles"] if t["name"] == "DockProbeApp"), None)
            if pt3:
                qmp.click_abs(pt3["cx"], pt3["cy"], disp_w, disp_h, button="right")
                st_m3 = poll_dock(guest, lambda d: d.get("ctx_menu") is not None and d["ctx_menu"]["open"] == 1, timeout=8.0)
                quit_it = next((it for it in st_m3["ctx_items"] if it["action"] == 4), None)
                if quit_it:
                    qmp.click_abs(quit_it["cx"], quit_it["cy"], disp_w, disp_h, button="left")
                    st_after_q = poll_dock(
                        guest,
                        lambda d: not any(t["name"] == "DockProbeApp" for t in d["tiles"]),
                        timeout=15.0,
                    )
                    ps_out = guest.run("echo PS_COUNT=$(ps -axo comm | grep -c '[D]ockProbeApp' || true)")
                    pm = re.search(r"PS_COUNT=(\d+)", ps_out)
                    ps_check = pm.group(1) if pm else "?"
                    ctx_ok_quit = (not any(t["name"] == "DockProbeApp" for t in st_after_q["tiles"])) and (ps_check == "0")

        ok_ctx = ctx_ok_keep and ctx_ok_plist_add and ctx_ok_remove and ctx_ok_plist_rem and ctx_ok_quit
        report(
            "RIGHT_CLICK_CONTEXT_MENU_PERSIST",
            ok_ctx,
            f"keep={ctx_ok_keep} plist_add={ctx_ok_plist_add} rem={ctx_ok_remove} plist_rem={ctx_ok_plist_rem} quit={ctx_ok_quit}",
        )

        # 6. APPLICATIONS_STACK_POPUP
        qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
        time.sleep(0.35)
        _, _, rgb_pre_stack = qmp.screendump(os.path.join(out_dir, "pre_stack.ppm"))
        st_s0 = poll_dock(guest, lambda d: d.get("stack") is not None, timeout=6.0)
        stk = st_s0.get("stack")
        ok_stack_open = False
        ok_stack_px = False
        ok_stack_esc = False
        ok_stack_out = False
        stack_diff = 0
        stack_items = 0
        if stk:
            qmp.click_abs(stk["cx"], stk["cy"], disp_w, disp_h, button="left")
            st_s1 = poll_dock(
                guest,
                lambda d: d.get("stack") is not None and d["stack"]["open"] == 1,
                timeout=8.0,
            )
            stk1 = st_s1.get("stack") or {}
            stack_items = stk1.get("items", 0)
            ok_stack_open = stk1.get("open") == 1 and stack_items >= 2
            time.sleep(0.35)
            _, _, rgb_stack = qmp.screendump(os.path.join(out_dir, "stack_open.ppm"))
            if ok_stack_open:
                stack_diff = rect_diff_count(
                    w, h, rgb_pre_stack, rgb_stack,
                    stk1["popup_x"], stk1["popup_y"],
                    stk1["popup_x"] + stk1["popup_w"], stk1["popup_y"] + stk1["popup_h"],
                )
                ok_stack_px = stack_diff >= 1000

            # Dismiss with Esc
            qmp.send_key("esc")
            st_s2 = poll_dock(
                guest,
                lambda d: d.get("stack") is not None and d["stack"]["open"] == 0,
                timeout=8.0,
            )
            ok_stack_esc = bool(st_s2.get("stack") and st_s2["stack"]["open"] == 0)

            # Re-open and dismiss with outside-click
            qmp.click_abs(stk["cx"], stk["cy"], disp_w, disp_h, button="left")
            poll_dock(guest, lambda d: d.get("stack") is not None and d["stack"]["open"] == 1, timeout=8.0)
            qmp.click_abs(100, 100, disp_w, disp_h, button="left")
            st_s3 = poll_dock(
                guest,
                lambda d: d.get("stack") is not None and d["stack"]["open"] == 0,
                timeout=8.0,
            )
            ok_stack_out = bool(st_s3.get("stack") and st_s3["stack"]["open"] == 0)

        ok_stack = ok_stack_open and ok_stack_px and ok_stack_esc and ok_stack_out
        report(
            "APPLICATIONS_STACK_POPUP",
            ok_stack,
            f"open={ok_stack_open} items={stack_items} diff_px={stack_diff} esc={ok_stack_esc} outside={ok_stack_out}",
        )

        # 7. ZERO_PANICS_ZERO_CRASHES
        crash_out = guest.run(
            "echo CRASH_COUNT=$(find /Library/Logs/DiagnosticReports -maxdepth 1 \\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null | wc -l | tr -d ' ')",
            timeout=15.0,
        )
        cm = re.search(r"CRASH_COUNT=(\d+)", crash_out)
        crash_cnt = cm.group(1) if cm else "?"
        ser_txt = guest._clean(guest.buf)
        has_panic = bool(re.search(r"panic\(|Kernel panic|Debugger called:", ser_txt))
        ok_clean = (crash_cnt == "0") and (not has_panic)
        report("ZERO_PANICS_ZERO_CRASHES", ok_clean, f"panics={int(has_panic)} crashes={crash_cnt}")

    except Exception as e:
        fails += 1
        print(f"  FAIL  [{arch}] EXCEPTION: {e}", flush=True)
    finally:
        qmp.close()
        try:
            proc.terminate()
            proc.wait(timeout=4)
        except Exception:
            try:
                proc.kill()
                proc.wait(timeout=3)
            except Exception:
                pass
        guest.close()
        errf.close()
        for ext in (".in", ".out"):
            p = qmp_pipe + ext
            if os.path.exists(p):
                try:
                    os.remove(p)
                except Exception:
                    pass

    print(f"[{arch}] HB-P7-DOCK-POLISH-GATE: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'}", flush=True)
    sys.exit(0 if fails == 0 else 1)


if __name__ == "__main__":
    main()
