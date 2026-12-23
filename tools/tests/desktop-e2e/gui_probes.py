# SPDX-License-Identifier: MPL-2.0
"""Checks of HB-GUI-interact-gate.sh that need the guest agent or time the compositor.

Mixed into gui_interact_driver.Desktop. The guest side is tools/tests/unittests/gui/guest_agent.c.

EDEN_GUI_BREAK=popover,cost,settle,hid,panic (comma list) breaks one input on purpose, to show
that the matching check can fail. A run with it set never records a pass.
"""
import os
import re
import time

W, H = 1280, 800  # logical points
PARK = (900, 655)
SOUND = (1084, 13)
SLIDER_Y = 104

BROKEN = set(filter(None, os.environ.get("EDEN_GUI_BREAK", "").split(",")))

# Budgets come from the measurements beside them (M-series host, arm64 HVF, 2x, 2026-12-23).
# Pixel budgets are per logical point, so they are multiplied by the scale squared.
# Over bare wallpaper the hardware cursor moves and nothing is composited. A window may repaint
# on its own meanwhile (seen: 4 frames of 2.2M pixels in 3 s after switching Settings panes), so
# an equally long rest is subtracted and the best of three tries counts.
WALL_FRAMES = 4         # 120 moves: 0-1 frames more than at rest; over the Dock: 31-66 per 30-60
WALL_PIXELS = 100_000   # beyond rest: 0-520 per scale^2
FRAMES_PER_MOVE = 1.2   # slider drag 106-120 frames for 121-134 moves; window 29-41 for 60
SLIDER_PIXELS = 100_000  # per frame: 175k-240k at 2x, i.e. 44k-60k per scale^2
WINDOW_PIXELS = 750_000  # per frame: 2.0M-2.2M at 2x, i.e. 500k-550k per scale^2
SETTLE_S = 0.4          # slider 0.07-0.12 s, window 0.00-0.12 s; before P2-LIVE-47: 0.95-2.1 s

WALLPAPER = (40, 250, 180, 450)  # left of the centred Settings window
DOCK_SPAN = (480, 680, 756)      # x from, x to, y
SLIDER_X = (1005, 1155)


class Probes:
    # --- guest agent ---------------------------------------------------------
    def stats(self):
        """The compositor's counters, printed by the guest agent."""
        for _ in range(3):
            n = len(self.log())
            self.q.tap_key("pause")
            m = self.wait_log(r"GUIPROBE STATS (seq=[^\r\n]*p99_us=\d+)", n, 3)
            if m:
                return {k: int(v) for k, v in (p.split("=") for p in m[1].split())}
        raise RuntimeError("the guest agent does not report compositor counters")

    def spent(self, act):
        """Counter increase while act() runs. The screen rests before and after."""
        time.sleep(0.8)
        before = self.stats()
        act()
        time.sleep(0.5)
        after = self.stats()
        return {k: after[k] - before[k] for k in ("frames", "pixels", "full")}

    def hid(self):
        """The guest names each event to inject, then judges what its HID client received."""
        n = pos = len(self.log())
        self.q.tap_key("scroll_lock")
        done = None
        while not done:
            m = self.wait_log(r"GUIPROBE (?:INJECT \d+ (\w+) (\S+) (\S+)|HID DONE (.*?))\r?\n", pos, 8)
            if not m:
                break
            pos += m.end()
            if m[4] is not None:
                done = m[4]
                continue
            kind, x, y = m[1], float(m[2]), float(m[3])
            if "hid" in BROKEN:
                if (kind, x, y) == ("rel", 1, 0):
                    x = 2  # a wrong value
                elif kind == "abs" and x == 0.75:
                    kind, x, y = "rel", 5, 5  # a wrong kind
            if kind == "abs":
                self.q.move_abs(x, y, sw=1, sh=1)
            elif kind == "rel":
                self.move_rel(int(x), int(y))
            else:
                self.q.button("left", bool(x))
        seen = 0
        for m in re.finditer(r"GUIPROBE CHECK (hid-[\w-]+): (PASS|FAIL) ([^\r\n]*)", self.log()[n:]):
            seen += 1
            self.check(m[1], m[2] == "PASS", m[3])
        self.check("hid-test-complete", bool(done) and seen > 0, f"guest={done} checks={seen}")
        self.pos = (W * 0.06, H * 0.5)
        self.glide(*PARK)

    def nsevent(self, out):
        """Runs the macOS reference source in the guest and saves its CHECK lines."""
        n = len(self.log())
        self.q.tap_key("sysrq")
        end = r"NSEVENT-DONE|\(guigate-nsevent\) killed by signal \d+|GUIPROBE NSEVENT ERROR[^\r\n]*"
        m = self.wait_log(end, n, 45)
        time.sleep(0.5)
        lines = re.findall(r"CHECK ns-[^\r\n]*", self.log()[n:])
        out.write_text("\n".join(lines) + "\n")
        print(f"  nsevent: {len(lines)} CHECK lines, ended with {m[0] if m else 'nothing'}", flush=True)

    # --- cost of a pointer move ----------------------------------------------
    def cost(self):
        x0, y0, x1, y1 = WALLPAPER

        def over_wallpaper():
            for i in range(60):
                if "cost" in BROKEN:  # the Dock repaints as the pointer crosses it
                    self.q.move_abs(DOCK_SPAN[0] + (i * 11) % 200, DOCK_SPAN[2])
                else:
                    self.q.move_abs(x0 + (i * 7) % (x1 - x0), y0 + (i * 5) % (y1 - y0))
                time.sleep(0.016)
            for i in range(60):
                self.move_rel(2 if (i // 10) % 2 == 0 else -2, 0)

        def over_dock():
            for i in range(30):
                self.q.move_abs(DOCK_SPAN[0] + (i * 11) % 200, DOCK_SPAN[2])
                time.sleep(0.016)

        def within(d):
            return d["frames"] <= WALL_FRAMES and d["pixels"] <= WALL_PIXELS * self.scale**2

        def park():
            self.q.move_abs(x0, y0)
            self.pos = (x0, y0)
            time.sleep(0.5)

        def beyond_rest(act):
            """(frames, pixels) that act() composited beyond an equally long rest."""
            took = 0.0

            def timed():
                nonlocal took
                start = time.monotonic()
                act()
                took = time.monotonic() - start

            park()
            moving = self.spent(timed)
            rest = self.spent(lambda: time.sleep(took))
            return (max(0, moving["frames"] - rest["frames"]), max(0, moving["pixels"] - rest["pixels"]),
                    rest["frames"])

        def within(frames, pixels):
            return frames <= WALL_FRAMES and pixels <= WALL_PIXELS * self.scale**2

        for tries in (1, 2, 3):
            frames, pixels, rest = beyond_rest(over_wallpaper)
            if within(frames, pixels):
                break
        self.check("cost-wallpaper-move", within(frames, pixels),
                   f"moves=120 frames_beyond_rest={frames} pixels={pixels} rest_frames={rest} "
                   f"budget_frames={WALL_FRAMES} tries={tries}")
        frames, pixels, rest = beyond_rest(over_dock)
        self.check("cost-detector", not within(frames, pixels),
                   "a move that repaints must exceed the budget: "
                   f"frames_beyond_rest={frames} pixels={pixels}")
        self.glide(*PARK)

    # --- delay after a drag --------------------------------------------------
    def watch(self, box, seconds, later=()):
        """When the box last changed, counted from now. later: (seconds, function) to run."""
        start = time.monotonic()
        last, when, samples = self.crop(self.frame(), box, 2), 0.0, 0
        while time.monotonic() - start < seconds:
            if later and time.monotonic() - start > later[0][0]:
                later[0][1]()
                later = later[1:]
            now = self.crop(self.frame(), box, 2)
            samples += 1
            if now != last:
                last, when = now, time.monotonic() - start
        return when, samples, last

    def settle_slider(self):
        row = (960, SLIDER_Y - 10, 1180, SLIDER_Y + 10)
        target = sum(SLIDER_X) // 2 + 20
        self.glide(*PARK)
        self.press(*SOUND)
        self.glide(target, SLIDER_Y)
        time.sleep(1)
        self.tap()
        time.sleep(1)
        ref = self.crop(self.frame(), row, 2)
        seen, moves = set(), 0

        def drag():
            nonlocal moves
            self.q.button("left", True)
            end = time.monotonic() + 3
            while time.monotonic() < end:
                moves += 1
                self.q.move_abs(SLIDER_X[0] + abs((moves * 4) % 300 - 150), SLIDER_Y)
                time.sleep(1 / 60)
                if moves % 10 == 0:
                    seen.add(self.crop(self.frame(), row, 2))
            self.q.move_abs(target, SLIDER_Y)
            self.release()

        def jump(x):
            self.q.move_abs(x, SLIDER_Y)
            self.tap()

        # Stands for a backlog of old positions that drains late and ends where it should.
        replay = ((0.8, lambda: jump(SLIDER_X[0])), (1.2, lambda: jump(target)))

        time.sleep(0.8)
        before = self.stats()
        drag()
        when, samples, last = self.watch(row, 3.0, replay if "settle" in BROKEN else ())
        after = self.stats()
        self.pos = (target, SLIDER_Y)
        frames, pixels = after["frames"] - before["frames"], after["pixels"] - before["pixels"]
        self.q.press_esc()
        self.glide(*PARK)
        time.sleep(0.5)
        # The knob must have been seen moving, or "no change after release" proves nothing.
        self.check("settle-slider", len(seen) >= 3 and last == ref and when <= SETTLE_S,
                   f"last_change={when:.3f}s budget={SETTLE_S}s positions_seen={len(seen)} "
                   f"reached_target={last == ref} samples={samples}")
        per = pixels // max(1, frames)
        self.check("cost-slider-drag",
                   0 < frames <= FRAMES_PER_MOVE * moves and per <= SLIDER_PIXELS * self.scale**2,
                   f"moves={moves} frames={frames} pixels_per_frame={per}")

    def settle_window(self):
        area, home = (0, 30, W, 700), self.org
        at, worst, motion, frames, pixels, full = home, 0.0, True, 0, 0, 0
        for dx, dy in ((60, 30), (-60, -30)):
            x, y = at[0] + self.width / 2, at[1] + 14
            self.glide(x, y)
            time.sleep(0.8)
            before = self.stats()
            n = len(self.log())
            start = self.crop(self.frame(), area, 2)
            self.q.button("left", True)
            time.sleep(0.05)
            for i in range(1, 61):
                self.q.move_abs(x + dx * i / 60, y + dy * i / 60)
                time.sleep(1 / 60)
            self.release()
            self.pos = (x + dx, y + dy)
            when, _, last = self.watch(area, 2.0)
            after = self.stats()
            worst, motion = max(worst, when), motion and last != start
            frames += after["frames"] - before["frames"]
            pixels += after["pixels"] - before["pixels"]
            full += after["full"] - before["full"]
            m = self.wait_log(r"wm drag-end wid=(\d+) origin=\((-?\d+),(-?\d+)\)", n, 1)
            if not m or int(m[1]) != self.wid:
                raise RuntimeError("the window did not report the end of its drag")
            at = (int(m[2]) / self.scale, int(m[3]) / self.scale)
        self.glide(*PARK)
        self.check("settle-window", motion and worst <= SETTLE_S,
                   f"last_change={worst:.3f}s budget={SETTLE_S}s window_moved={motion}")
        per = pixels // max(1, frames)
        self.check("cost-window-drag",
                   0 < frames <= FRAMES_PER_MOVE * 120 and per <= WINDOW_PIXELS * self.scale**2 and not full,
                   f"moves=120 frames={frames} pixels_per_frame={per} full_repaints={full}")
        time.sleep(0.5)
        self.locate()
