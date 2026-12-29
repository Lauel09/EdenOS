#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Drives a live EdenOS desktop with a real pointer and judges what the user would see.

Speed: a Settings pane switch, a menu and a Dock hover must each repaint within MEDIAN_MS
typically and P90_MS for the slowest 10%. Other builds can starve the VM, so a round over
budget counts against the code only if the host had CPU to spare; QUIET_FAILS of those, or
no good round within PATIENCE_S, fail the check.
Clicks: the centre and all four corners of Close, Minimize and Zoom must do their job, seen
both on screen and in the guest's process list. Button geometry comes from HarmonyMetrics.h.
Sound popover: its labels must stay on screen in every frame while the slider is dragged.
Each such detector is first shown a real disappearance, which it must report.
gui_probes.py adds: compositor work per pointer move, settling time after a drag, and the
pointer input test that the guest agent runs.
Relative mouse: slow movement must neither leave the Dock tile under the pointer nor touch the
top right corner.
"""
import argparse
import ctypes
import math
import re
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from gui_probes import (  # noqa: E402
    BROKEN, H, PARK, SLIDER_X, SLIDER_Y, SOUND, W, WIFI, Probes,
    crop_differs, dock_box, dock_hover_boxes, dock_hover_tile_pos,
    dock_speed_tiles, dock_tile_pos, evaluate_steadiness, find_broken_boxes,
    parse_dock_layout,
)
from qmp_driver import CRASH_PATTERNS, PANIC_PATTERNS, QMPDriver  # noqa: E402

MEDIAN_MS, P90_MS = 150, 400
QUIET_IDLE, QUIET_FAILS, PATIENCE_S = 0.35, 3, 75
SETTINGS = "MacOS/System Settings"
SHELL = ("SkyLightServer", "Dock", "SystemUIServer", "hidd", "alacritty")
EMBLEM = (14, 13)
SOUND_LABELS = ((987, 42, 1030, 57), (965, 76, 1047, 90), (1040, 140, 1130, 159), (965, 181, 1140, 215))
MENU_BOXES = ((20, 42, 180, 62), (20, 96, 180, 116), (20, 210, 180, 230))
WIFI_LABELS = ((1000, 44, 1120, 62), (1000, 90, 1220, 114), (1000, 160, 1220, 190))
STATUS = (1066, 2, 1170, 24)  # status icons only (excludes clock minute rollover)
# Open bugs: check-name prefix -> ticket in Docs/fleet/HARD-BLOCKERS.md. They are reported but
# do not fail the gate. Only the Coordinator adds a line; whoever closes the ticket removes it.
KNOWN = {"unzoom-position": "P2-LIVE-41"}


def metrics():
    text = (Path(__file__).resolve().parents[3] / "include/eden/HarmonyMetrics.h").read_text()
    out = {k: float(v) for k, v in re.findall(r"#define HM_CSD_(\w+)_PT\s+([\d.]+)", text)}
    out.update({k: float(v) for k, v in re.findall(r"#define HM_(\w+)_PT\s+([\d.]+)", text)
                if k in ("TITLEBAR_HEIGHT", "MENUBAR_HEIGHT")})
    out.update({k: float(v) for k, v in re.findall(r"#define HM_SS_(\w+)_PT\s+([\d.]+)", text)})
    out.update({k: float(v) for k, v in re.findall(r"#define HM_SS_(\w+)\s+([\d.]+)", text)
                if k in ("GRID_BANDS_N",)})
    return out


def cpu_ticks():
    """Host CPU time so far as (idle, total), from host_statistics(HOST_CPU_LOAD_INFO)."""
    lib, out, n = ctypes.CDLL(None), (ctypes.c_uint32 * 4)(), ctypes.c_uint32(4)
    lib.host_statistics(lib.mach_host_self(), 3, out, ctypes.byref(n))
    return out[2], sum(out)


class Desktop(Probes):
    def __init__(self, sock, serial, scale, shots):
        self.q = (QMPDriver.connect_pipe(sock[5:]) if str(sock).startswith("pipe:")
                  else QMPDriver.connect_unix(sock))
        self.serial, self.scale, self.shots = Path(serial), scale, Path(shots)
        self.pos, self.fails = PARK, []
        self.m, self.wid, self.org = metrics(), None, None
        self.released = 0.0
        self.scanned = 0

    # --- observation ---------------------------------------------------------
    def log(self):
        return self.serial.read_text(errors="replace") if self.serial.exists() else ""

    def stop_on_panic(self):
        """A panicked guest answers nothing: stop now, so that the gate can capture it."""
        if not self.serial.exists():
            return
        with open(self.serial, "rb") as f:
            f.seek(max(0, self.scanned - 32))
            new = f.read()
            self.scanned = f.tell()
        if any(p.encode() in new for p in PANIC_PATTERNS):
            self.scanned = 0  # keep reporting it
            raise RuntimeError("guest panicked")

    def wait_log(self, pattern, start, timeout):
        self.stop_on_panic()
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            m = re.search(pattern, self.log()[start:])
            if m:
                return m
            time.sleep(0.05)
            self.stop_on_panic()
        return None

    def frame(self):
        self.stop_on_panic()
        path = self.shots / f"frame{self.scale}.ppm"
        self.q.execute("screendump", {"filename": str(path)})
        data, n = path.read_bytes(), W * H * self.scale**2 * 3
        return data[len(data) - n:]

    def crop(self, frame, box, step=4):
        s, row = self.scale, W * self.scale * 3
        x0, y0, x1, y1 = (int(v * s) for v in box)
        return b"".join(frame[y * row + x0 * 3:y * row + x1 * 3] for y in range(y0, y1, step))

    def procs(self):
        """A process list that the guest printed after this call began."""
        m = self.wait_log(r"GUIGATE-PS BEGIN\s([\s\S]*?)GUIGATE-PS END", len(self.log()), 10)
        if not m:
            raise RuntimeError("guest stopped reporting its process list")
        return m.group(1)

    def settings_count(self):
        return self.procs().count(SETTINGS)

    @staticmethod
    def until(cond, timeout):
        end = time.monotonic() + timeout
        while not cond():
            if time.monotonic() > end:
                return False
            time.sleep(0.05)
        return True

    # --- input ---------------------------------------------------------------
    def glide(self, x, y, steps=6):
        # A release is merged with a move that follows at once and then lands at the new
        # position (P2-LIVE-43). No hand is that fast, so rest on the button first.
        time.sleep(max(0, self.released + 0.06 - time.monotonic()))
        x0, y0 = self.pos
        for i in range(1, steps + 1):
            self.q.move_abs(x0 + (x - x0) * i / steps, y0 + (y - y0) * i / steps)
            time.sleep(0.008)
        self.pos = (x, y)
        time.sleep(0.06)

    def tap(self):
        self.q.button("left", True)
        time.sleep(0.04)
        self.release()

    def release(self):
        self.q.button("left", False)
        self.released = time.monotonic()

    def press(self, x, y):
        self.glide(x, y)
        self.tap()

    # --- results -------------------------------------------------------------
    def check(self, name, ok, detail=""):
        ticket = next((t for k, t in KNOWN.items() if name.startswith(k)), None)
        word = "PASS" if ok else f"KNOWN BUG {ticket}" if ticket else "FAIL"
        if ok and ticket:
            detail += f" (listed as {ticket}: if it is fixed, remove it from KNOWN)"
        print(f"CHECK {name}@{self.scale}x: {word} {detail}".rstrip(), flush=True)
        if not ok and not ticket:
            self.fails.append(name)
            safe = re.sub(r"\W+", "-", name)
            self.q.screendump(self.shots / f"fail-{self.scale}x-{safe}.png")
        return ok

    def latency(self, act, box, timeout=2.5):
        before = self.crop(self.frame(), box)
        t = time.monotonic()
        act()
        while time.monotonic() - t < timeout:
            if self.crop(self.frame(), box) != before:
                return (time.monotonic() - t) * 1000
        return timeout * 1000

    def budget(self, name, sample):
        end, rounds, quiet_fails = time.monotonic() + PATIENCE_S, 0, 0
        while True:
            idle0, total0 = cpu_ticks()
            ms = sorted(sample())
            idle1, total1 = cpu_ticks()
            idle = (idle1 - idle0) / max(1, total1 - total0)
            med, p90 = ms[len(ms) // 2], ms[math.ceil(len(ms) * 0.9) - 1]
            rounds += 1
            ok = med <= MEDIAN_MS and p90 <= P90_MS
            info = f"median={med:.0f}ms p90={p90:.0f}ms n={len(ms)} round={rounds} host_idle={idle:.0%}"
            quiet_fails += not ok and idle >= QUIET_IDLE
            if ok or quiet_fails == QUIET_FAILS or time.monotonic() > end:
                break
            print(f"  over budget: {name} {info}", flush=True)
        if not ok and quiet_fails < QUIET_FAILS:
            info += " -- the host was too busy to judge: run the gate again when it is quieter"
        self.check(f"speed-{name}", ok, info)

    # --- Settings window -----------------------------------------------------
    def titlebar_probes(self):
        m = self.m
        grid_h = (m["TOOLBAR_H"] + m["GRID_BANDS_N"] * m["GRID_BAND_H"] +
                  (m["GRID_BANDS_N"] - 1) * m["GRID_HAIRLINE"])
        centered = (H - grid_h - m["TITLEBAR_HEIGHT"]) / 2 + m["TITLEBAR_HEIGHT"] / 2
        return centered, 45.0

    def origin(self):
        """Presses the title bar; on release the server logs the window's exact origin."""
        centered, top = self.titlebar_probes()
        ys = (centered, top) if self.org is None or self.org[1] > 60 else (top, centered)
        for y in ys * 4:
            n = len(self.log())
            self.press(W / 2, y)
            m = self.wait_log(r"wm drag-end wid=(\d+) origin=\((-?\d+),(-?\d+)\)", n, 2.0)
            if m and int(m[1]) == self.wid:
                time.sleep(0.45)  # must not read as a double click with the next press
                return int(m[2]) / self.scale, int(m[3]) / self.scale
        return None

    def locate(self):
        """Finds the window and remembers how its title looks there."""
        self.org = self.origin()
        if self.org is None:
            raise RuntimeError("Settings title bar does not respond to the pointer")
        self.glide(*PARK)
        time.sleep(0.3)
        x, y = self.org[0] + self.width / 2, self.org[1]
        self.title_box = (x - 80, y + 4, x + 80, y + self.m["TITLEBAR_HEIGHT"] - 4)
        self.title_ref = self.title_ink()
        self.body_ref = self.grid_crop()

    def title_shown(self):
        now = self.title_ink()
        return sum(a != b for a, b in zip(now, self.title_ref)) < 0.03 * len(now)

    def title_ink(self):
        """Where the title has ink, whatever its shade: inactive titles are grey."""
        px = self.crop(self.frame(), self.title_box, 2)
        paper = max(set(px), key=px.count)
        return bytes(paper - v > 60 for v in px)

    def covers_edge(self):
        """True if the right edge is covered by a plain window surface, not the wallpaper.
        The grid paints neutral alternating band tints across the full zoomed width."""
        px = self.crop(self.frame(), (W - 18, 300, W - 6, 640))
        if any(max(px[i::3]) - min(px[i::3]) >= 48 for i in range(3)):
            return False
        return all(max(px[i:i + 3]) - min(px[i:i + 3]) < 48
                   for i in range(0, len(px), 3))

    def window_chrome_boxes(self):
        """Three plain titlebar patches inside the 640pt grid window, clear of title/buttons."""
        ox, oy = self.org
        return (
            (ox + 100, oy + 6, ox + 170, oy + 24),
            (ox + 180, oy + 6, ox + 250, oy + 24),
            (ox + 410, oy + 6, ox + 480, oy + 24),
        )

    def settle(self, quiet=0.9, timeout=5):
        """Waits until the screen stops changing."""
        end, last, since = time.monotonic() + timeout, None, time.monotonic()
        while time.monotonic() < end and time.monotonic() - since < quiet:
            now = self.crop(self.frame(), (0, 28, W, 700), 16)
            if now != last:
                last, since = now, time.monotonic()
            time.sleep(0.05)

    def dock_layout(self, start=0):
        """Latest live Dock layout from the serial log; fails clearly if absent."""
        return parse_dock_layout(self.log()[start:])

    def wait_dock_layout(self, timeout=15.0, start=0, pred=None):
        """Wait until Dock emits a valid DOCK-LAYOUT line (optionally matching pred)."""
        self.stop_on_panic()
        end = time.monotonic() + timeout
        last_err = None
        while time.monotonic() < end:
            try:
                layout = self.dock_layout(start=start)
                if pred is None or pred(layout):
                    return layout
            except RuntimeError as exc:
                last_err = exc
            time.sleep(0.05)
            self.stop_on_panic()
        if last_err is not None:
            raise last_err
        raise RuntimeError("timed out waiting for updated DOCK-LAYOUT line")

    def open_settings(self, new):
        """Clicks Settings in the Dock: starts it (new) or brings its window back."""
        if not new:
            layout = self.wait_dock_layout(
                timeout=2.5,
                pred=lambda l: any(t["min"] for t in l["tiles"]),
            )
        else:
            layout = self.dock_layout()
        sx, sy = dock_tile_pos(layout, "System Settings")
        n = len(self.log())
        self.press(sx, sy)
        self.glide(*PARK)
        if new:
            m = self.wait_log(r"30263 create wid=(\d+) bounds=\d+,\d+,([1-9]\d{2,}),[1-9]\d{2,}", n, 8)
            if not m:
                raise RuntimeError("Settings did not open from the Dock")
            self.wid, self.width = int(m[1]), int(m[2]) / self.scale
            if not self.wait_log(rf"W7SKY wm show wid={self.wid}\b", n, 8):
                raise RuntimeError("Settings window was not shown")

    def button(self, index, spot, org):
        size = self.m["CONTROL_SIZE"]
        x = org[0] + self.m["CONTROL_INSET"] + index * (size + self.m["CONTROL_GAP"])
        y = org[1] + (self.m["TITLEBAR_HEIGHT"] - size) / 2
        lo, hi = 1.5, size - 1.5
        fx, fy = {"centre": (size / 2, size / 2), "top-left": (lo, lo), "top-right": (hi, lo),
                  "bottom-left": (lo, hi), "bottom-right": (hi, hi)}[spot]
        return x + fx, y + fy

    def start(self):
        procs = self.procs()
        for name in SHELL:
            self.check(f"running-{name}", name in procs)
        layout = self.wait_dock_layout(timeout=15.0)
        tiles_desc = ", ".join(f"{t['name']}@{int(round(t['cx']))}" for t in layout["tiles"])
        print(f"  Dock layout: cy={int(round(layout['tile_cy']))} tiles=[{tiles_desc}]", flush=True)
        self.q.move_abs(*PARK)
        time.sleep(1.5)
        self.open_settings(new=True)
        self.locate()
        print(f"  Settings wid={self.wid} origin={self.org}", flush=True)

    def wait_alacritty_window(self):
        """Waits for Alacritty's own 800x628 window to be created and shown (at 2x it can
        appear after Settings)."""
        s = self.scale
        m = self.wait_log(
            rf"W6SKY \d+ create wid=(\d+) bounds=0,{172 * s},{800 * s},{628 * s}\b", 0, 20)
        if not m:
            raise RuntimeError("Alacritty window did not appear")
        if not self.wait_log(rf"W7SKY wm show wid={m.group(1)}\b", 0, 20):
            raise RuntimeError("Alacritty window did not appear")

    def raise_settings(self):
        """Clicks Settings in the Dock to bring its window back in front of Alacritty."""
        sx, sy = dock_tile_pos(self.dock_layout(), "System Settings")
        self.glide(*PARK)
        time.sleep(0.2)
        self.press(sx, sy)
        self.glide(*PARK)

    def grid_box(self):
        ox, oy = self.org
        m = self.m
        grid_h = (m["GRID_BANDS_N"] * m["GRID_BAND_H"] +
                  (m["GRID_BANDS_N"] - 1) * m["GRID_HAIRLINE"])
        top = oy + m["TITLEBAR_HEIGHT"] + m["TOOLBAR_H"]
        return ox + 4, top + 4, ox + self.width - 4, top + grid_h - 4

    def grid_crop(self):
        return self.crop(self.frame(), self.grid_box(), 4)

    def settings_front(self):
        """True when the Settings grid matches the pixels captured when it was opened."""
        return not crop_differs(self.grid_crop(), self.body_ref, 4)

    # --- speed ---------------------------------------------------------------
    def speed(self):
        self.wait_alacritty_window()
        self.settle(quiet=0.5, timeout=5)
        self.raise_settings()
        if not self.until(lambda: self.settings_front() and self.title_shown(), 2.0):
            raise RuntimeError("Settings is covered")
        ox, oy = self.org
        m = self.m
        # Settings opens as a fixed spatial grid (P8-DIFF-3): tiles live at
        # HarmonyMetrics positions; opening one resizes the window so its
        # top-left stays put, so tile coordinates stay valid throughout.
        tb, bar_h = m["TOOLBAR_H"], m["TITLEBAR_HEIGHT"]
        tile_w, tile_h = m["TILE_W"], m["TILE_H"]
        gap = m["TILE_GAP_X"]
        band_h, line, label_h = m["GRID_BAND_H"], m["GRID_HAIRLINE"], m["GROUP_LABEL_H"]
        grid_x = lambda slot: ox + m["CONTENT_X"] + slot * (tile_w + gap) + tile_w / 2
        grid_y = lambda band: oy + bar_h + tb + band * (band_h + line) + label_h + tile_h / 2
        bands = [0, 0, 0, 1, 1, 1, 2, 3]
        slots = [0, 1, 2, 0, 1, 2, 0, 0]
        tiles = [(grid_x(sl), grid_y(bd)) for bd, sl in zip(bands, slots)]
        show_all = (ox + m["CONTENT_X"] + 2 * m["NAV_BTN"] + m["NAV_GAP"] + m["SHOW_ALL_W"] / 2,
                    oy + bar_h + tb / 2)
        detail = (ox + 24, oy + bar_h + 4, ox + m["WIN_WIDTH"] - 24, oy + bar_h + 560)

        def panes():
            out = []
            for _ in range(2):
                for (tx, ty) in tiles:
                    self.glide(tx, ty, 3)
                    out.append(self.latency(self.tap, detail))
                    time.sleep(0.1)
                    self.glide(*show_all, 3)
                    out.append(self.latency(self.tap, detail))
                    time.sleep(0.1)
            return out

        def menus():
            out = []
            for _ in range(6):
                self.glide(*EMBLEM, 3)
                out.append(self.latency(self.tap, (8, 34, 200, 200)))
                self.q.press_esc()
                time.sleep(0.35)
            return out

        def dock():
            layout = self.dock_layout()
            dbox = dock_box(layout)
            tiles = dock_speed_tiles(layout)
            out = []
            for x, y in tiles * 3:
                self.glide(640, 640, 2)
                time.sleep(0.25)
                out.append(self.latency(lambda x=x, y=y: self.q.move_abs(x, y), dbox))
                self.pos = (x, y)
            self.glide(*PARK)
            return out

        self.budget("settings-pane", panes)
        self.budget("menu-open", menus)
        self.budget("dock-hover", dock)

    # --- sound popover and relative mouse ------------------------------------
    def popover(self, seconds=8):
        def labels():
            frame = self.frame()
            return [self.crop(frame, box, 2) for box in SOUND_LABELS]

        def differs(a, b):
            return any(abs(p - q) > 40 for p, q in zip(a, b))

        # The detector must see the labels really disappear, in one look and in the loop.
        self.glide(*PARK)
        self.press(*SOUND)
        time.sleep(1)
        ref = labels()
        frames = broken = 0
        while frames < 10:
            if frames == 3 and "popover" not in BROKEN:
                self.q.press_esc()
                time.sleep(0.5)
            now = labels()
            frames += 1
            broken += any(differs(a, b) for a, b in zip(ref, now))
        first_bad = set()
        blind = [i for i, (a, b) in enumerate(zip(ref, now)) if not differs(a, b)]
        self.check("sound-popover-detector", broken > 0 and not blind,
                   f"after closing: broken={broken}/10 boxes_that_missed_it={blind}")
        if "popover" in BROKEN:
            self.q.press_esc()
        time.sleep(0.5)

        self.glide(*PARK)
        closed = labels()
        self.press(*SOUND)
        self.glide(1100, SLIDER_Y)
        time.sleep(1)
        self.q.button("left", True)
        time.sleep(0.6)
        ref = labels()
        ref_shot = (self.shots / f"frame{self.scale}.ppm").read_bytes()
        opened = all(a != b for a, b in zip(closed, ref))
        frames = broken = 0
        end = time.monotonic() + seconds
        while opened and time.monotonic() < end:
            self.q.move_abs(1005 + (frames * 37) % 150, SLIDER_Y)
            now = labels()
            frames += 1
            bad = [i for i, (a, b) in enumerate(zip(ref, now)) if differs(a, b)]
            if bad:
                broken += 1
                if broken == 1:  # the failure screenshot comes too late to show it
                    first_bad = {(i, max(abs(p - q) for p, q in zip(ref[i], now[i]))) for i in bad}
                    shot = self.shots / f"frame{self.scale}.ppm"
                    shot.replace(self.shots / f"broken-popover-{self.scale}x.ppm")
                    (self.shots / f"ref-popover-{self.scale}x.ppm").write_bytes(ref_shot)
        self.release()
        self.q.press_esc()
        self.glide(*PARK)
        time.sleep(0.5)
        self.check("sound-popover-steady", opened and frames > 20 and not broken,
                   f"opened={opened} frames={frames} broken={broken}"
                   + (f" first_broken(box,max_diff)={sorted(first_bad)}" if first_bad else ""))

    def steady_check(self, name, boxes, open_fn, step_fn, close_fn, break_keys,
                     seconds=4.0, min_frames=15, threshold=40, detect_close_fn=None):
        """Per-frame steadiness probe with mandatory disappearance detector self-check."""
        def crops():
            frame = self.frame()
            return [self.crop(frame, box, 2) for box in boxes]

        inject = bool(set(break_keys) & BROKEN)
        det_close = detect_close_fn or close_fn

        # 1. Detector self-check: must see every box disappear when the target closes.
        self.glide(*PARK)
        open_fn()
        time.sleep(0.6)
        ref = crops()
        frames = broken = 0
        while frames < 10:
            if frames == 3 and not inject:
                det_close()
                time.sleep(0.5)
            now = crops()
            frames += 1
            broken += bool(find_broken_boxes(ref, now, threshold))
        blind = [i for i, (a, b) in enumerate(zip(ref, now)) if not crop_differs(a, b, threshold)]
        self.check(f"{name}-detector", broken > 0 and not blind,
                   f"after closing: broken={broken}/10 boxes_that_missed_it={blind}")
        if inject:
            det_close()
        time.sleep(0.4)

        # 2. Per-frame steadiness loop: 0 broken frames while driving the pointer.
        self.glide(*PARK)
        closed = crops()
        open_fn()
        time.sleep(0.6)
        ref = crops()
        ref_shot = (self.shots / f"frame{self.scale}.ppm").read_bytes()
        opened = all(crop_differs(c, r, 15) for c, r in zip(closed, ref))
        frames = broken = 0
        first_bad = []
        end = time.monotonic() + seconds
        while opened and time.monotonic() < end:
            if frames == 3 and inject:
                det_close()
                time.sleep(0.35)
            else:
                step_fn(frames)
            now = crops()
            frames += 1
            bad = find_broken_boxes(ref, now, threshold)
            if bad:
                broken += 1
                if broken == 1:
                    first_bad = bad
                    shot = self.shots / f"frame{self.scale}.ppm"
                    shot.replace(self.shots / f"broken-{name}-{self.scale}x.ppm")
                    (self.shots / f"ref-{name}-{self.scale}x.ppm").write_bytes(ref_shot)
        close_fn()
        self.glide(*PARK)
        time.sleep(0.4)
        self.check(f"{name}-steady", evaluate_steadiness(opened, frames, broken, min_frames),
                   f"opened={opened} frames={frames} broken={broken}"
                   + (f" first_broken(box,max_diff)={first_bad}" if first_bad else ""))

    def steadiness(self):
        """P2-LIVE-51: per-frame steadiness across menu, Dock hover+tooltip, Wi-Fi popover, window drag."""
        # 1. Menu bar dropdown (Eden menu)
        self.steady_check(
            "menu-dropdown", MENU_BOXES,
            open_fn=lambda: self.press(*EMBLEM),
            step_fn=lambda f: self.q.move_abs(260 + (f * 7) % 40, 120),
            close_fn=lambda: self.q.press_esc(),
            break_keys=("menu", "steady"),
        )

        # 2. Dock hover & tooltip
        layout = self.dock_layout()
        hx, hy = dock_hover_tile_pos(layout)
        hboxes = dock_hover_boxes(layout)
        self.steady_check(
            "dock-hover", hboxes,
            open_fn=lambda: self.glide(hx, hy),
            step_fn=lambda f: self.q.move_abs(hx, hy + (f % 3) - 1),
            close_fn=lambda: self.glide(*PARK),
            break_keys=("dock_steady", "steady"),
        )

        # 3. Other status popover (Wi-Fi)
        self.steady_check(
            "wifi-popover", WIFI_LABELS,
            open_fn=lambda: self.press(*WIFI),
            step_fn=lambda f: self.q.move_abs(1160 + (f * 7) % 60, 50),
            close_fn=lambda: self.q.press_esc(),
            break_keys=("wifi_popover", "steady"),
        )

        # 4. Window drag chrome steadiness (horizontal drag dx in [0, 30], dy = 0)
        win_boxes = self.window_chrome_boxes()

        def win_crops():
            frame = self.frame()
            return [self.crop(frame, box, 2) for box in win_boxes]

        inject = bool({"window_steady", "steady"} & BROKEN)
        # Detector self-check: minimize window at frame 3 and confirm all 3 chrome boxes see it.
        self.glide(*PARK)
        time.sleep(0.3)
        ref = win_crops()
        frames = broken = 0
        minimized = False
        while frames < 10:
            if frames == 3 and not inject:
                self.press(*self.button(1, "centre", self.org))
                self.glide(*PARK)
                self.until(lambda: not self.title_shown(), 1.5)
                time.sleep(0.3)
                minimized = True
            now = win_crops()
            frames += 1
            broken += bool(find_broken_boxes(ref, now, 40))
        blind = [i for i, (a, b) in enumerate(zip(ref, now)) if not crop_differs(a, b, 40)]
        self.check("window-drag-detector", broken > 0 and not blind,
                   f"after minimizing: broken={broken}/10 boxes_that_missed_it={blind}")
        if minimized:
            self.open_settings(new=False)
            self.until(self.title_shown, 3)
            time.sleep(0.4)
            self.locate()

        # Steadiness during live horizontal drag
        ox, oy = self.org
        win_boxes = self.window_chrome_boxes()
        drag_x, drag_y = ox + self.width / 2, oy + 14
        self.glide(drag_x, drag_y)
        self.q.button("left", True)
        time.sleep(0.2)
        ref = win_crops()
        ref_shot = (self.shots / f"frame{self.scale}.ppm").read_bytes()
        frames = broken = 0
        first_bad = []
        minimized = False
        end = time.monotonic() + 4.0
        while time.monotonic() < end:
            if frames == 3 and inject:
                self.release()
                self.press(*self.button(1, "centre", self.org))
                self.glide(*PARK)
                self.until(lambda: not self.title_shown(), 1.5)
                minimized = True
            elif not minimized:
                phase = frames % 20
                dx = (phase if phase <= 10 else 20 - phase) * 3
                self.q.move_abs(drag_x + dx, drag_y)
            now = win_crops()
            frames += 1
            bad = find_broken_boxes(ref, now, 40)
            if bad:
                broken += 1
                if broken == 1:
                    first_bad = bad
                    shot = self.shots / f"frame{self.scale}.ppm"
                    shot.replace(self.shots / f"broken-window-drag-{self.scale}x.ppm")
                    (self.shots / f"ref-window-drag-{self.scale}x.ppm").write_bytes(ref_shot)
        if not minimized:
            self.q.move_abs(drag_x, drag_y)
            self.release()
            self.pos = (drag_x, drag_y)
        else:
            self.open_settings(new=False)
            self.until(self.title_shown, 3)
            time.sleep(0.4)
        self.glide(*PARK)
        time.sleep(0.4)
        self.locate()
        self.check("window-drag-steady", evaluate_steadiness(True, frames, broken, 15),
                   f"frames={frames} broken={broken}"
                   + (f" first_broken(box,max_diff)={first_bad}" if first_bad else ""))

    def move_rel(self, dx, dy):
        self.q.execute("input-send-event", {"events": [
            {"type": "rel", "data": {"axis": "x", "value": dx}},
            {"type": "rel", "data": {"axis": "y", "value": dy}}]})
        time.sleep(0.012)

    def relative(self):
        layout = self.dock_layout()
        dock = dock_box(layout)
        hx, hy = dock_hover_tile_pos(layout)
        self.glide(*PARK)
        time.sleep(1)
        idle = self.crop(self.frame(), dock)
        status = self.crop(self.frame(), STATUS)
        # The phantom-hover detector must see a real hover.
        self.glide(*SOUND)
        time.sleep(0.5)
        seen = self.crop(self.frame(), STATUS) != status
        self.glide(*PARK)
        time.sleep(0.5)
        self.check("status-hover-detector", seen and self.crop(self.frame(), STATUS) == status,
                   f"real_hover_seen={seen}")
        dx, dy = ((hx - PARK[0]) * self.scale, (hy - PARK[1]) * self.scale)
        for i in range(40):
            self.move_rel(dx * (i + 1) // 40 - dx * i // 40, dy * (i + 1) // 40 - dy * i // 40)
        phantom = 0
        for i in range(12):
            self.move_rel(1, i % 2)
            time.sleep(0.05)
            phantom += self.crop(self.frame(), STATUS) != status
        time.sleep(0.4)
        hover = self.crop(self.frame(), dock) != idle
        self.pos = (hx, hy)
        self.glide(*PARK)
        time.sleep(0.5)
        self.check("relative-mouse", hover and not phantom, f"dock_hover={hover} phantom_hover={phantom}/12")

    # --- clicks --------------------------------------------------------------
    def clicks(self):
        spots = ("centre", "top-left", "top-right", "bottom-left", "bottom-right")

        # A press that is dragged off the button must do nothing.
        self.glide(*self.button(0, "centre", self.org))
        self.q.button("left", True)
        time.sleep(0.05)
        self.glide(W / 2, 400)
        self.release()
        self.glide(*PARK)
        self.check("close-cancelled-by-drag-off", self.settings_count() == 1 and self.until(self.title_shown, 1))

        for spot in spots:
            home = self.org
            self.press(*self.button(2, spot, home))
            self.glide(*PARK)
            if not self.check(f"zoom-{spot}", self.until(self.covers_edge, 3)):
                break
            self.settle()
            self.org = (0, 0)  # look for the title bar at the top of the screen first
            at = self.origin()
            if not self.check(f"zoom-fills-screen-{spot}", at is not None and at[0] <= 1, f"origin={at}"):
                break
            self.press(*self.button(2, spot, at))
            self.glide(*PARK)
            if not self.check(f"unzoom-size-{spot}", self.until(lambda: not self.covers_edge(), 3)):
                break
            self.settle()
            self.locate()
            if spot == spots[0]:
                self.check("unzoom-position", self.org == home, f"was={home} now={self.org}")

        for spot in spots:
            self.press(*self.button(0, spot, self.org))
            self.glide(*PARK)
            quit_ = self.until(lambda: self.settings_count() == 0, 4)
            if not self.check(f"close-{spot}", quit_ and not self.title_shown(), f"app_quit={quit_}"):
                return  # a hidden copy still running makes every later step meaningless
            self.open_settings(new=True)
            self.locate()
            self.check(f"reopen-{spot}", self.settings_count() == 1)

        for spot in spots:
            n = len(self.log())
            self.press(*self.button(1, spot, self.org))
            logged = self.wait_log(rf"wm minimize wid={self.wid}\b", n, 1.5) is not None
            self.glide(*PARK)
            gone = self.until(lambda: not self.title_shown(), 1.5)
            self.check(f"minimize-{spot}", logged and gone, f"logged={logged} hidden={gone}")
            if gone:
                time.sleep(0.4)  # let the minimize animation finish
                self.open_settings(new=False)
                self.check(f"restore-{spot}", self.until(self.title_shown, 3))
        self.check("minimize-keeps-app-running", self.settings_count() == 1)
        self.press(*self.button(2, "centre", self.org))
        self.glide(*PARK)
        self.check("click-after-restore", self.until(self.covers_edge, 3))

    # --- P2-LIVE-54: audio, lock/login by pointer, SkyLightServer recovery ---
    def _focus_terminal(self):
        """Brings Alacritty to front via its Dock tile and focuses its terminal surface."""
        ax, ay = dock_tile_pos(self.dock_layout(), "Alacritty")
        self.press(ax, ay)
        time.sleep(0.6)
        self.press(W / 2, H / 2)
        time.sleep(0.3)

    def _run_terminal_cmd(self, cmd, pattern, timeout=10.0):
        """Types a shell command into Alacritty and waits for pattern on the serial console."""
        for attempt in range(2):
            if attempt > 0:
                self._focus_terminal()
            n = len(self.log())
            # A leading space is ignored by the shell and absorbed if Alacritty drops the
            # first key while taking keyboard focus. Root cause tracked in
            # https://github.com/Lauel09/EdenOS/issues/37.
            self.q.type_text(" " + cmd + "\n")
            m = self.wait_log(pattern, n, timeout)
            if m:
                return m, self.log()[n:]
        return None, ""

    def p2_live_54(self):
        """P2-LIVE-54 driver exercises: audio-exercise, login-pointer, skylight-recover."""
        # 1. Audio exercise: EdenIntelHDA ready + SystemUIServer sound slider + HB-L6-audio-probe.
        break_audio = bool({"audio_exercise", "p2_live_54"} & BROKEN)
        hda_ready = "EdenIntelHDA: ready" in self.log()
        slider_box = (960, SLIDER_Y - 10, 1180, SLIDER_Y + 10)
        self.glide(*PARK)
        self.press(*SOUND)
        time.sleep(0.6)
        slider_before = self.crop(self.frame(), slider_box, 2)
        self.glide(SLIDER_X[0] + 20, SLIDER_Y)
        self.q.button("left", True)
        time.sleep(0.05)
        for x in (SLIDER_X[0] + 60, SLIDER_X[1] - 20, sum(SLIDER_X) // 2):
            self.q.move_abs(x, SLIDER_Y)
            time.sleep(0.08)
        self.release()
        self.pos = (sum(SLIDER_X) // 2, SLIDER_Y)
        time.sleep(0.3)
        slider_after = self.crop(self.frame(), slider_box, 2)
        slider_moved = slider_after != slider_before
        self.q.press_esc()
        self.glide(*PARK)
        time.sleep(0.4)

        self._focus_terminal()
        if break_audio:
            aud_cmd = "echo P54_AUD_RC=1 > /dev/console"
        else:
            aud_cmd = "/usr/local/bin/HB-L6-audio-probe > /dev/console 2>&1; echo P54_AUD_RC=$? > /dev/console"
        m_aud, aud_out = self._run_terminal_cmd(aud_cmd, r"P54_AUD_RC=(\d+)", timeout=20.0)
        aud_rc = int(m_aud.group(1)) if m_aud else -1
        probe_pass = (aud_rc == 0) and ("HB-L6-AUDIO-PROBE-PASS" in aud_out)
        full_log = self.log()
        hda_bad = [p for p in ("EdenIntelHDA: error", "HDA reset failed", "spinlock timeout") if p in full_log]
        self.check("audio-exercise", slider_moved and probe_pass and not hda_bad,
                   f"hda_boot_log={hda_ready} slider_moved={slider_moved} probe_rc={aud_rc} "
                   f"probe_pass={probe_pass} hda_bad={hda_bad}")

        # 2. Lock/login by pointer: Ctrl+Cmd+Q, click password field, type 'eden' + Return.
        break_login = bool({"login_pointer", "p2_live_54"} & BROKEN)
        bar_box = (8, 2, 220, 22)
        self.glide(*PARK)
        time.sleep(0.4)
        bar_before = self.crop(self.frame(), bar_box, 2)
        n_lock = len(self.log())
        self.q.ctrl_cmd_q()
        locked = self.wait_log(r"LOGINWINDOW: lock screen active", n_lock, 8) is not None
        time.sleep(0.8)  # past 350ms lock_guard_until_ms
        bar_hidden = crop_differs(bar_before, self.crop(self.frame(), bar_box, 2), 15)
        n_unlock = len(self.log())
        self.press(640, 538)  # lockscreen password pill center (1280x800 logical)
        time.sleep(0.2)
        self.q.type_text("wrongpass" if break_login else "edenpass")
        self.q.press_return()
        unlocked = self.wait_log(r"LOGINWINDOW: screen unlocked user=eden", n_unlock, 6) is not None
        time.sleep(0.8)
        bar_restored = not crop_differs(bar_before, self.crop(self.frame(), bar_box, 2), 25)
        self.check("login-pointer", locked and bar_hidden and unlocked and bar_restored,
                   f"locked={locked} bar_hidden={bar_hidden} unlocked={unlocked} bar_restored={bar_restored}")
        if not unlocked:
            # Recover desktop after fault-injected wrong password so remaining checks can run.
            time.sleep(0.5)
            n_rec = len(self.log())
            self.press(640, 538)
            time.sleep(0.2)
            self.q.type_text("edenpass")
            self.q.press_return()
            self.wait_log(r"LOGINWINDOW: screen unlocked user=eden", n_rec, 6)
            time.sleep(0.8)

        # 3. SkyLightServer kill & launchd recovery, timed to the first new frame.
        break_sky = bool({"skylight_recover", "skylight_locked_recover", "p2_live_54"} & BROKEN)
        bar_box = (8, 2, 220, 22)
        self._focus_terminal()
        m_old, _ = self._run_terminal_cmd(
            "echo P54_SKY_OLD $(ps -axo pid,command | grep SkyLightServer | grep -v grep) > /dev/console",
            r"P54_SKY_OLD\s+(\d+)", timeout=8.0,
        )
        old_pid = int(m_old.group(1)) if m_old else None
        stopped = True
        recover_times = []
        n_stop = len(self.log())
        if not break_sky:
            # Space the stops beyond loginwindow's 10 s healthy-uptime window so
            # each shows the immediate recovery path.
            loop_cmd = (
                "(trap '' HUP; sleep 1; for i in 1 2 3 4 5; do "
                "echo P54_RFSTOP $i > /dev/console; sleep 0.6; "
                "launchctl stop com.apple.WindowServer > /dev/console 2>&1; "
                "if [ $i -lt 5 ]; then sleep 11.5; fi; done) "
                "</dev/null >/dev/null 2>&1 &\n"
            )
            self.q.type_text(loop_cmd)
            cursor = len(self.log())
            for i in range(5):
                stop_start = cursor
                marker = self.wait_log(rf"P54_RFSTOP {i + 1}\b", stop_start, 20)
                if not marker:
                    stopped = False
                    break
                pre_stop_bar = self.crop(self.frame(), bar_box, 2)
                stop_m = self.wait_log(r"com\.apple\.WindowServer: Stopping job", stop_start, 8)
                if not stop_m:
                    stopped = False
                    break
                t_stop = time.monotonic()
                end_t = t_stop + 15.0
                first_frame_ms = None
                while time.monotonic() < end_t:
                    if crop_differs(self.crop(self.frame(), bar_box, 2), pre_stop_bar, 15):
                        first_frame_ms = (time.monotonic() - t_stop) * 1000.0
                        break
                    time.sleep(0.04)
                self.wait_log(r"LOGINWINDOW: desktop session restored", stop_start, 8)
                cursor = len(self.log())
                recover_times.append(None if first_frame_ms is None else int(first_frame_ms))
                if first_frame_ms is None or first_frame_ms > 5000.0:
                    stopped = False
                    break
            recover_ok = len(recover_times) == 5 and all(
                t is not None and t <= 5000 for t in recover_times)
        else:
            recover_ok = False
        shell_ok = self.until(lambda: all(s in self.procs() for s in SHELL), 12)
        if not break_sky:
            post_layout = self.wait_dock_layout(timeout=8.0, start=n_stop)
        else:
            post_layout = self.dock_layout()
        self._focus_terminal()
        m_new, _ = self._run_terminal_cmd(
            "echo P54_SKY_NEW $(ps -axo pid,command | grep SkyLightServer | grep -v grep) > /dev/console",
            r"P54_SKY_NEW\s+(\d+)", timeout=8.0,
        )
        new_pid = int(m_new.group(1)) if m_new else None
        respawned = bool(old_pid and new_pid and new_pid != old_pid)
        st1 = self.stats()
        self.glide(*PARK)
        time.sleep(0.4)
        dbox = dock_box(post_layout)
        hx, hy = dock_hover_tile_pos(post_layout)
        dock_idle = self.crop(self.frame(), dbox, 4)
        self.glide(hx, hy)
        dock_ok = self.until(lambda: self.crop(self.frame(), dbox, 4) != dock_idle, 2.0)
        self.glide(*PARK)
        time.sleep(0.3)
        menu_box = (8, 34, 200, 200)
        before_menu = self.crop(self.frame(), menu_box, 4)
        self.press(*EMBLEM)
        menu_ok = self.until(lambda: self.crop(self.frame(), menu_box, 4) != before_menu, 1.5)
        self.q.press_esc()
        self.glide(*PARK)
        time.sleep(0.4)
        st2 = self.stats()
        frames_delta = st2["frames"] - st1["frames"]
        self.check("skylight-recover",
                   stopped and recover_ok and respawned and shell_ok and frames_delta > 0,
                   f"old_pid={old_pid} new_pid={new_pid} stopped={stopped} "
                   f"recover_ms={recover_times} "
                   f"shell_ok={shell_ok} dock_ok={dock_ok} menu_ok={menu_ok} "
                   f"frames_delta={frames_delta}")

        # 4. SkyLightServer stop while locked must return locked, never exposing the desktop.
        # The first lock-window rebuild is made to fail once to prove the retry path.
        break_lock_sky = bool(
            {"skylight_locked_recover", "skylight_recover", "p2_live_54"} & BROKEN)
        self._focus_terminal()
        desktop_bar = self.crop(self.frame(), bar_box, 2)
        emblem_box = (4, 0, 40, 26)
        desktop_emblem = self.crop(self.frame(), emblem_box, 2)
        armed = False
        if not break_lock_sky:
            armed_m, _ = self._run_terminal_cmd(
                "touch /tmp/eden-test-fail-lock-window-once; "
                "(sleep 5;launchctl stop com.apple.WindowServer >/dev/console)"
                "&echo LOCKSTOP_ARMED >/dev/console",
                r"LOCKSTOP_ARMED", timeout=20.0,
            )
            armed = armed_m is not None
        n_lock = len(self.log())
        self.q.ctrl_cmd_q()
        locked2 = self.wait_log(r"LOGINWINDOW: lock screen active", n_lock, 8) is not None
        time.sleep(0.8)
        lock_hidden = locked2 and crop_differs(desktop_bar, self.crop(self.frame(), bar_box, 2), 15)
        stopped2 = lock_restored = lock_failed = lock_retrying = False
        after_hidden = no_early_unlock = False
        if armed and locked2 and not break_lock_sky:
            n_stop2 = len(self.log())
            stopped2 = self.wait_log(r"com\.apple\.WindowServer: Stopping job", n_stop2,
                                     12) is not None
            lock_failed = self.wait_log(
                r"LOGINWINDOW: simulated lock window creation failure after restart",
                n_stop2, 12) is not None
            lock_retrying = self.wait_log(
                r"LOGINWINDOW: retrying lock window rebuild after restart",
                n_stop2, 8) is not None
            lock_restored = self.wait_log(
                r"LOGINWINDOW: SkyLightServer recovered mode=1 action=\d+ st=0",
                n_stop2, 12) is not None and self.wait_log(
                r"LOGINWINDOW: lock screen restored after SkyLightServer restart",
                n_stop2, 8) is not None
            time.sleep(0.8)
            after_hidden = crop_differs(desktop_bar, self.crop(self.frame(), bar_box, 2), 15)
            no_early_unlock = "LOGINWINDOW: screen unlocked user=eden" not in self.log()[n_stop2:]
        n_unlock2 = len(self.log())
        unlocked2 = False
        if locked2:
            self.press(640, 538)
            time.sleep(0.2)
            self.q.type_text("edenpass")
            self.q.press_return()
            unlocked2 = self.wait_log(
                r"LOGINWINDOW: screen unlocked user=eden", n_unlock2, 8) is not None
            time.sleep(0.8)
        restored_bar = unlocked2 and self.until(
            lambda: not crop_differs(
                desktop_emblem, self.crop(self.frame(), emblem_box, 2), 25), 4.0)
        time.sleep(0.3)
        dock_back = unlocked2 and self.wait_log(r"DOCK-LAYOUT", n_unlock2, 8) is not None
        self.check("skylight-locked-recover",
                   armed and locked2 and lock_hidden and stopped2 and lock_failed and
                   lock_retrying and lock_restored and after_hidden and no_early_unlock and
                   unlocked2 and restored_bar and dock_back,
                   f"armed={armed} locked={locked2} lock_hidden={lock_hidden} "
                   f"stopped={stopped2} failed_once={lock_failed} retried={lock_retrying} "
                   f"restored={lock_restored} still_locked={after_hidden} "
                   f"early_unlock={not no_early_unlock} unlocked={unlocked2} "
                   f"bar_restored={restored_bar} dock_back={dock_back}")

        # 5. Two threads of an app keep using SkyLight across a restart without hanging.
        break_threads = bool({"skylight_recover", "p2_live_54"} & BROKEN)
        self._focus_terminal()
        threads_begun = threads_stopped = threads_done = threads_restored = False
        ok0 = ok1 = -1
        t0 = t1 = -1
        detail = ""
        if not break_threads:
            n_th = len(self.log())
            self.q.type_text(
                " /usr/local/bin/guigate-agent --skylight-threads 6 >/dev/console 2>&1 &\n")
            threads_begun = self.wait_log(
                r"GUIPROBE SKYLIGHT-THREADS BEGIN", n_th, 8) is not None
            if threads_begun:
                n_stop3 = len(self.log())
                self.q.type_text("launchctl stop com.apple.WindowServer >/dev/console 2>&1\n")
                threads_stopped = self.wait_log(
                    r"com\.apple\.WindowServer: Stopping job", n_stop3, 8) is not None
                done_m = self.wait_log(
                    r"GUIPROBE SKYLIGHT-THREADS DONE calls0=(\d+) ok0=(\d+) fail0=(\d+) "
                    r"max0=(\d+) calls1=(\d+) ok1=(\d+) fail1=(\d+) max1=(\d+)",
                    n_stop3, 15)
                threads_done = done_m is not None
                if done_m:
                    ok0, ok1 = int(done_m.group(2)), int(done_m.group(6))
                    t0, t1 = int(done_m.group(4)), int(done_m.group(8))
                threads_restored = self.wait_log(
                    r"LOGINWINDOW: desktop session restored", n_stop3, 10) is not None
                detail = (f"begun={threads_begun} stopped={threads_stopped} "
                          f"done={threads_done} ok0={ok0 if done_m else -1} "
                          f"ok1={ok1 if done_m else -1} max0={t0} max1={t1} "
                          f"restored={threads_restored}")
        ok = (threads_begun and threads_stopped and threads_done and threads_restored and
              ok0 > 0 and ok1 > 0 and 0 <= t0 <= 5000 and 0 <= t1 <= 5000)
        self.check("skylight-threads-recover", ok, detail)
        time.sleep(0.4)

    def finish(self):
        procs = self.procs()
        for name in SHELL:
            self.check(f"survived-{name}", name in procs)
        log = self.log()
        bad = [p for p in PANIC_PATTERNS + CRASH_PATTERNS if p in log]
        self.check("no-crash", not bad, " ".join(bad))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--qmp", required=True)
    ap.add_argument("--serial", required=True)
    ap.add_argument("--scale", type=int, choices=(1, 2), required=True)
    ap.add_argument("--shots", required=True)
    ap.add_argument("--wait-for", type=Path, help="start once this file exists, so that speed runs alone")
    ap.add_argument("--speed-done", type=Path, help="check speed, then create this file")
    ap.add_argument("--nsevent", type=Path, help="save the guest's NSEvent reference lines here")
    a = ap.parse_args()
    d = Desktop(a.qmp, a.serial, a.scale, a.shots)
    try:
        if not d.wait_log(r"GUIGATE-PS BEGIN\s(?:(?!GUIGATE-PS END)[\s\S])*alacritty", 0, 60):
            raise RuntimeError("the desktop did not come up")
        if a.wait_for:
            d.until(a.wait_for.exists, 300)
        d.start()
        if a.speed_done:
            d.speed()
            a.speed_done.touch()
        d.popover()
        d.steadiness()
        d.relative()
        d.cost()
        d.settle_slider()
        d.settle_window()
        d.pointer_realism()
        d.hid()
        d.clicks()
        d.p2_live_54()
        d.finish()
        if a.nsevent:
            d.nsevent(a.nsevent)
    except RuntimeError as exc:
        d.check("run-to-end", False, str(exc))
    if a.speed_done:
        a.speed_done.touch()
    print(f"GUI-INTERACT {a.scale}x: {'FAIL ' + ' '.join(d.fails) if d.fails else 'PASS'}")
    return 1 if d.fails else 0


if __name__ == "__main__":
    sys.exit(main())
