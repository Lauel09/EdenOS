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
from gui_probes import BROKEN, H, PARK, SLIDER_Y, SOUND, W, Probes  # noqa: E402
from qmp_driver import CRASH_PATTERNS, PANIC_PATTERNS, QMPDriver  # noqa: E402

MEDIAN_MS, P90_MS = 150, 400
QUIET_IDLE, QUIET_FAILS, PATIENCE_S = 0.35, 3, 75
SETTINGS = "MacOS/System Settings"
SHELL = ("SkyLightServer", "Dock", "SystemUIServer", "hidd", "alacritty")
DOCK_Y = 756
DOCK_TILES = (604, 546, 662, 488)  # Settings first
DOCK_SHIFT = 29  # a minimized window adds a tile, which moves the others left by half a tile
EMBLEM = (14, 13)
SOUND_LABELS = ((987, 42, 1030, 57), (965, 76, 1047, 90), (1040, 140, 1130, 159), (965, 181, 1140, 215))
STATUS = (1066, 2, 1278, 24)
# Open bugs: check-name prefix -> ticket in Docs/fleet/HARD-BLOCKERS.md. They are reported but
# do not fail the gate. Only the Coordinator adds a line; whoever closes the ticket removes it.
KNOWN = {"unzoom-position": "P2-LIVE-41"}


def metrics():
    text = (Path(__file__).resolve().parents[3] / "include/eden/HarmonyMetrics.h").read_text()
    return {k: float(v) for k, v in re.findall(r"#define HM_CSD_(\w+)_PT\s+([\d.]+)", text)}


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
    def origin(self):
        """Presses the title bar; on release the server logs the window's exact origin."""
        for y in (100, 45) * 4 if self.org is None or self.org[1] > 60 else (45, 100) * 4:
            n = len(self.log())
            self.press(W / 2, y)
            m = self.wait_log(r"wm drag-end wid=(\d+) origin=\((-?\d+),(-?\d+)\)", n, 0.5)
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

    def title_shown(self):
        now = self.title_ink()
        return sum(a != b for a, b in zip(now, self.title_ref)) < 0.03 * len(now)

    def title_ink(self):
        """Where the title has ink, whatever its shade: inactive titles are grey."""
        px = self.crop(self.frame(), self.title_box, 2)
        paper = max(set(px), key=px.count)
        return bytes(paper - v > 60 for v in px)

    def covers_edge(self):
        """True if a plain window surface, not the wallpaper, is beside the normal window."""
        px = self.crop(self.frame(), (W - 18, 300, W - 6, 640))
        return all(max(px[i::3]) - min(px[i::3]) < 6 for i in range(3))

    def settle(self, quiet=0.9, timeout=5):
        """Waits until the screen stops changing."""
        end, last, since = time.monotonic() + timeout, None, time.monotonic()
        while time.monotonic() < end and time.monotonic() - since < quiet:
            now = self.crop(self.frame(), (0, 28, W, 700), 16)
            if now != last:
                last, since = now, time.monotonic()
            time.sleep(0.05)

    def open_settings(self, new):
        """Clicks Settings in the Dock: starts it (new) or brings its window back."""
        n = len(self.log())
        self.press(DOCK_TILES[0] - (0 if new else DOCK_SHIFT), DOCK_Y)
        self.glide(*PARK)
        if new:
            m = self.wait_log(r"30263 create wid=(\d+) bounds=\d+,\d+,([1-9]\d{2,}),[1-9]\d{2,}", n, 8)
            if not m:
                raise RuntimeError("Settings did not open from the Dock")
            self.wid, self.width = int(m[1]), int(m[2]) / self.scale
            time.sleep(1.0)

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
        self.q.move_abs(*PARK)
        time.sleep(1.5)
        self.open_settings(new=True)
        self.locate()
        print(f"  Settings wid={self.wid} origin={self.org}", flush=True)

    # --- speed ---------------------------------------------------------------
    def speed(self):
        ox, oy = self.org
        detail = (ox + 251, oy + 41, ox + 851, oy + 616)
        rows = [oy + 196, oy + 266, oy + 301, oy + 336, oy + 371, oy + 406, oy + 161, oy + 231]

        def panes():
            out = []
            for y in rows * 2:
                self.glide(ox + 121, y, 3)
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
            out = []
            for x in DOCK_TILES * 3:
                self.glide(640, 640, 2)
                time.sleep(0.25)
                out.append(self.latency(lambda: self.q.move_abs(x, DOCK_Y), (440, 660, 840, 790)))
                self.pos = (x, DOCK_Y)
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

    def move_rel(self, dx, dy):
        self.q.execute("input-send-event", {"events": [
            {"type": "rel", "data": {"axis": "x", "value": dx}},
            {"type": "rel", "data": {"axis": "y", "value": dy}}]})
        time.sleep(0.012)

    def relative(self):
        dock = (440, 660, 840, 790)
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
        dx, dy = ((DOCK_TILES[1] - PARK[0]) * self.scale, (DOCK_Y - PARK[1]) * self.scale)
        for i in range(40):
            self.move_rel(dx * (i + 1) // 40 - dx * i // 40, dy * (i + 1) // 40 - dy * i // 40)
        phantom = 0
        for i in range(12):
            self.move_rel(1, i % 2)
            time.sleep(0.05)
            phantom += self.crop(self.frame(), STATUS) != status
        time.sleep(0.4)
        hover = self.crop(self.frame(), dock) != idle
        self.pos = (DOCK_TILES[1], DOCK_Y)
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
        d.relative()
        d.cost()
        d.settle_slider()
        d.settle_window()
        d.hid()
        d.clicks()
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
