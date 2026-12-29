# SPDX-License-Identifier: MPL-2.0
"""Checks of HB-GUI-interact-gate.sh that need the guest agent or time the compositor.

Mixed into gui_interact_driver.Desktop. The guest side is tools/tests/unittests/gui/guest_agent.c.

EDEN_GUI_BREAK=popover,cost,cost_window,settle,settle_window,steady,menu,dock_steady,wifi_popover,window_steady,pointer,micro_rel,long_drag,flick,p2_live_54,login_pointer,skylight_recover,skylight_locked_recover,audio_exercise,frame_budget,hid,panic
GitHub #149 desktop perf scenarios (theme/blur switch, live resize, zoom, Dock hover) reuse the same frame budgets via desktop_perf_budget().
(comma list) breaks one input on purpose, to show that the matching check can fail. A run with
it set never records a pass.
"""
import json
import os
import re
import time

W, H = 1280, 800  # logical points
PARK = (900, 655)
SOUND = (1084, 13)
WIFI = (1114, 13)
SLIDER_Y = 104

BROKEN = set(filter(None, os.environ.get("EDEN_GUI_BREAK", "").split(",")))

# Budgets come from the measurements beside them (M-series host, arm64 HVF, 2x, 2026-12-23).
# Pixel budgets are per logical point, so they are multiplied by the scale squared.
# Over bare wallpaper the hardware cursor moves and nothing is composited. A window may repaint
# on its own meanwhile (seen: 4 frames of 2.2M pixels in 3 s after switching Settings panes), so
# an equally long rest is subtracted and the best of three tries counts.
WALL_FRAMES = 4         # 120 moves: 0-1 frames more than at rest; over the Dock: 31-66 per 30-60
WALL_PIXELS = 100_000   # beyond rest: 0-520 per scale^2
FRAMES_PER_MOVE = 1.2   # slider drag 106-120 frames for 121-134 moves; window ~120 for 120 moves
WINDOW_MIN_FRAMES = 60  # two 60-step drag legs must composite at least half the drag steps
SLIDER_PIXELS = 150_000  # per frame with blur-by-default popover ROI (~120k @ 1x, ~488k @ 2x)
WINDOW_PIXELS = 750_000  # per frame: 2.0M-2.2M at 2x, i.e. 500k-550k per scale^2
SETTLE_S = 0.4          # slider 0.07-0.12 s, window 0.00-0.12 s; before P2-LIVE-47: 0.95-2.1 s

WALLPAPER = (40, 250, 180, 450)  # left of the centred Settings window
SLIDER_X = (1005, 1155)

def evaluate_window_drag_cost(frames, pixels, full, scale, moves=120):
    """Return True if window drag composited smoothly within frame and pixel budgets."""
    per = pixels // max(1, frames)
    return (
        WINDOW_MIN_FRAMES <= frames <= FRAMES_PER_MOVE * moves
        and per <= WINDOW_PIXELS * scale**2
        and not full
    )


DOCK_LAYOUT_RE = re.compile(r"DOCK-LAYOUT\s+(\{[^\r\n]*\})")


def parse_dock_layout(log_text):
    """Return the latest valid DOCK-LAYOUT JSON payload from the serial log.

    Raises RuntimeError if no valid DOCK-LAYOUT line is present; never falls back to
    hardcoded tile positions.
    """
    matches = list(DOCK_LAYOUT_RE.finditer(log_text or ""))
    if not matches:
        raise RuntimeError("Dock did not emit a DOCK-LAYOUT line in the serial log")
    for m in reversed(matches):
        try:
            data = json.loads(m.group(1))
        except json.JSONDecodeError:
            continue
        if not isinstance(data, dict):
            continue
        pill = data.get("pill")
        tiles = data.get("tiles")
        tile_cy = data.get("tile_cy")
        tile_w = data.get("tile_w")
        if (
            not isinstance(pill, list) or len(pill) != 4
            or not all(isinstance(v, (int, float)) for v in pill)
            or not isinstance(tiles, list) or not tiles
            or not isinstance(tile_cy, (int, float)) or tile_cy <= 0
            or not isinstance(tile_w, (int, float)) or tile_w <= 0
        ):
            continue
        valid_tiles = []
        ok = True
        for t in tiles:
            if (
                not isinstance(t, dict)
                or not isinstance(t.get("name"), str)
                or not isinstance(t.get("kind"), str)
                or not isinstance(t.get("cx"), (int, float))
            ):
                ok = False
                break
            valid_tiles.append({
                "name": t["name"],
                "kind": t["kind"],
                "cx": float(t["cx"]),
                "min": int(t.get("min", 0)),
            })
        if ok:
            return {
                "scale": float(data.get("scale", 1.0)),
                "tile_w": float(tile_w),
                "tile_cy": float(tile_cy),
                "pill": [float(v) for v in pill],
                "tiles": valid_tiles,
            }
    raise RuntimeError("Dock emitted malformed DOCK-LAYOUT JSON in the serial log")


def dock_tile_pos(layout, name, kind=None):
    """Logical (x, y) centre of the named tile in layout. Raises RuntimeError if absent."""
    target = name.lower()
    candidates = [t for t in layout["tiles"] if t["name"].lower() == target]
    if kind is not None:
        candidates = [t for t in candidates if t["kind"] == kind]
    else:
        non_min = [t for t in candidates if not t["min"] and t["kind"] in ("pinned", "transient")]
        if non_min:
            candidates = non_min
    if not candidates:
        avail = [(t["name"], t["kind"]) for t in layout["tiles"]]
        raise RuntimeError(f"Dock layout missing tile {name!r} (kind={kind}): {avail}")
    return int(round(candidates[0]["cx"])), int(round(layout["tile_cy"]))


def dock_hover_tile_pos(layout):
    """Logical (x, y) centre of a pinned non-Settings tile suitable for hover checks."""
    pinned = [t for t in layout["tiles"] if t["kind"] == "pinned"]
    for pref in ("atlas",):
        for t in pinned:
            if t["name"].lower() == pref:
                return int(round(t["cx"])), int(round(layout["tile_cy"]))
    for t in pinned:
        if t["name"].lower() not in ("system settings", "alacritty"):
            return int(round(t["cx"])), int(round(layout["tile_cy"]))
    for t in layout["tiles"]:
        if t["name"].lower() != "system settings" and not t["kind"].startswith("stack_"):
            return int(round(t["cx"])), int(round(layout["tile_cy"]))
    raise RuntimeError(f"Dock layout has no hoverable non-Settings tile: {layout['tiles']}")


def dock_hover_boxes(layout):
    """(tooltip_box, tile_box) around the live hover tile in logical points."""
    cx, cy = dock_hover_tile_pos(layout)
    hw = max(20, int(round(layout["tile_w"] / 2.0)))
    tooltip = (max(0, cx - hw), max(0, cy - 76), min(W, cx + hw), max(0, cy - 44))
    tile = (max(0, cx - hw - 2), max(0, cy - 28), min(W, cx + hw + 2), min(H, cy + 16))
    return (tooltip, tile)


def dock_box(layout):
    """Logical bounding box covering the Dock pill and tooltip headroom above it."""
    px, py, pw, ph = layout["pill"]
    return (
        max(0, int(round(px)) - 20),
        max(0, int(round(py)) - 68),
        min(W, int(round(px + pw)) + 20),
        min(H, int(round(py + ph)) + 4),
    )


def dock_span(layout):
    """Logical (x0, x1, y) horizontal sweep across live Dock app tiles."""
    app_tiles = [t for t in layout["tiles"] if not t["kind"].startswith("stack_")]
    tiles = app_tiles or layout["tiles"]
    x0 = int(round(min(t["cx"] for t in tiles)))
    x1 = int(round(max(t["cx"] for t in tiles)))
    if x1 <= x0:
        px, _, pw, _ = layout["pill"]
        x0, x1 = int(round(px)), int(round(px + max(1.0, pw)))
    return (x0, x1, int(round(layout["tile_cy"])))


def dock_speed_tiles(layout):
    """Up to 4 distinct logical (x, y) Dock tile centres for hover-latency sampling."""
    cy = int(round(layout["tile_cy"]))
    ordered = []
    seen = set()

    def add_pos(pos):
        if pos not in seen:
            seen.add(pos)
            ordered.append(pos)

    for name in ("System Settings", "Atlas", "Alacritty"):
        try:
            add_pos(dock_tile_pos(layout, name))
        except RuntimeError:
            pass
    for t in layout["tiles"]:
        if len(ordered) >= 4:
            break
        if not t["kind"].startswith("stack_"):
            add_pos((int(round(t["cx"])), cy))
    if not ordered:
        raise RuntimeError(f"Dock layout contains no tiles: {layout}")
    return ordered[:4]


def crop_differs(a, b, threshold=40):
    """True if any RGB byte in two equal-length crops differs by more than threshold."""
    return len(a) != len(b) or any(abs(p - q) > threshold for p, q in zip(a, b))


def find_broken_boxes(ref_boxes, now_boxes, threshold=40):
    """Returns [(box_index, max_diff), ...] for every box whose pixels drifted past threshold."""
    broken = []
    for i, (ref, now) in enumerate(zip(ref_boxes, now_boxes)):
        if len(ref) != len(now):
            broken.append((i, 255))
            continue
        diff = max((abs(p - q) for p, q in zip(ref, now)), default=0)
        if diff > threshold:
            broken.append((i, diff))
    return broken


def evaluate_steadiness(opened, frames, broken, min_frames=15):
    """True when the target visibly opened, enough frames were sampled, and 0 frames broke."""
    return bool(opened) and frames >= min_frames and broken == 0


def evaluate_settle(last_change_s, budget_s, moved):
    """True when motion occurred and the screen stopped changing within budget_s after release."""
    return bool(moved) and last_change_s <= budget_s


def _load_cpu_perf_probe():
    """Import sibling cpu_perf_probe module regardless of sys.path working directory."""
    try:
        import cpu_perf_probe  # type: ignore
        return cpu_perf_probe
    except ImportError:
        import importlib.util
        from pathlib import Path

        probe_path = Path(__file__).resolve().with_name("cpu_perf_probe.py")
        spec = importlib.util.spec_from_file_location("cpu_perf_probe", probe_path)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod


def evaluate_cpu_perf_runs(run_logs, smp=4, **kwargs):
    """Hook into cpu_perf_probe.evaluate_runs with EDEN_GUI_BREAK=frame_budget support."""
    mod = _load_cpu_perf_probe()
    if "inject_fault" not in kwargs:
        kwargs["inject_fault"] = "frame_budget" in BROKEN or mod.is_frame_budget_broken()
    return mod.evaluate_runs(run_logs, smp=smp, **kwargs)


def evaluate_desktop_perf_runs(run_logs, smp=4, **kwargs):
    """Evaluate GitHub #149 desktop scenarios with frame-budget fault injection."""
    mod = _load_cpu_perf_probe()
    if "inject_fault" not in kwargs:
        kwargs["inject_fault"] = "frame_budget" in BROKEN or mod.is_frame_budget_broken()
    return mod.evaluate_desktop_runs(run_logs, smp=smp, **kwargs)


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
        dx0, dx1, dock_y = dock_span(self.dock_layout())
        dspan = max(1, dx1 - dx0)

        def over_wallpaper():
            for i in range(60):
                if "cost" in BROKEN:  # the Dock repaints as the pointer crosses it
                    self.q.move_abs(dx0 + (i * 11) % dspan, dock_y)
                else:
                    self.q.move_abs(x0 + (i * 7) % (x1 - x0), y0 + (i * 5) % (y1 - y0))
                time.sleep(0.016)
            for i in range(60):
                self.move_rel(2 if (i // 10) % 2 == 0 else -2, 0)

        def over_dock():
            for i in range(30):
                self.q.move_abs(dx0 + (i * 11) % dspan, dock_y)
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

    def _drag_step(self, x0, y0, dx, dy):
        """Short window drag used to simulate a late-draining drag backlog during watch()."""
        self.q.move_abs(x0, y0)
        self.q.button("left", True)
        time.sleep(0.03)
        for i in range(1, 5):
            self.q.move_abs(x0 + dx * i / 4, y0 + dy * i / 4)
            time.sleep(0.015)
        self.release()

    def _window_replay(self, x, y, dx=24, dy=12):
        """Two-step late drag (out at 0.8s, back at 1.2s) so watch() always observes late motion."""
        return (
            (0.8, lambda: self._drag_step(x, y, dx, dy)),
            (1.2, lambda: self._drag_step(x + dx, y + dy, -dx, -dy)),
        )

    def settle_window(self):
        area, home = (0, 30, W, 700), self.org
        at, worst, motion, frames, pixels, full = home, 0.0, True, 0, 0, 0
        break_settle = bool({"settle", "settle_window"} & BROKEN)
        break_cost = bool({"cost", "cost_window"} & BROKEN)
        for leg, (dx, dy) in enumerate(((60, 30), (-60, -30))):
            x, y = at[0] + self.width / 2, at[1] + 14
            self.glide(x, y)
            time.sleep(0.8)
            before = self.stats()
            n = len(self.log())
            start = self.crop(self.frame(), area, 2)
            self.q.button("left", True)
            time.sleep(0.05)
            steps = 220 if break_cost else 60
            for i in range(1, steps + 1):
                if break_cost and i <= 160:
                    wobble = 20 if (i // 8) % 2 == 0 else -20
                    self.q.move_abs(x + dx * i / steps + wobble, y + dy * i / steps)
                else:
                    self.q.move_abs(x + dx * i / steps, y + dy * i / steps)
                time.sleep(1 / 60)
            self.release()
            self.pos = (x + dx, y + dy)
            later = self._window_replay(x + dx, y + dy) if (break_settle and leg == 0) else ()
            when, _, last = self.watch(area, 2.0, later)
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
        self.check("settle-window", evaluate_settle(worst, SETTLE_S, motion),
                   f"last_change={worst:.3f}s budget={SETTLE_S}s window_moved={motion}")
        per = pixels // max(1, frames)
        self.check("cost-window-drag",
                   evaluate_window_drag_cost(frames, pixels, full, self.scale, moves=120),
                   f"moves=120 frames={frames} min_frames={WINDOW_MIN_FRAMES} pixels_per_frame={per} full_repaints={full}")
        time.sleep(0.5)
        self.locate()

    # --- pointer realism (P2-LIVE-50) ----------------------------------------
    def pointer_realism(self):
        """Drives the pointer like a hand: micro relative moves, long drag+settle, post-release flick."""
        # 1. Small relative micro-steps onto a Dock tile, then 1px jitter without phantom status hover.
        layout = self.dock_layout()
        dbox = dock_box(layout)
        status_box = (1066, 2, 1170, 24)  # status icons only (excludes clock minute rollover)
        tile_x, tile_y = dock_hover_tile_pos(layout)
        start_x, start_y = tile_x - 32, tile_y - 32
        self.glide(*PARK)
        time.sleep(0.6)
        status_ref = self.crop(self.frame(), status_box)
        self.glide(start_x, start_y)
        time.sleep(0.5)
        idle_dock = self.crop(self.frame(), dbox)
        drop_rel = bool({"micro_rel", "pointer"} & BROKEN)
        for _ in range(32):
            self.move_rel(0 if drop_rel else self.scale, 0 if drop_rel else self.scale)
        phantom = 0
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)) * 3:
            self.move_rel(0 if drop_rel else dx, 0 if drop_rel else dy)
            time.sleep(0.04)
            phantom += self.crop(self.frame(), status_box) != status_ref
        time.sleep(0.35)
        hover = self.crop(self.frame(), dbox) != idle_dock
        self.pos = (tile_x, tile_y)
        self.glide(*PARK)
        time.sleep(0.4)
        self.check("pointer-micro-rel", hover and not phantom,
                   f"dock_hover={hover} phantom_hover={phantom}/12")

        # 2. Continuous multi-second window drag with settle-time check after release (P2-LIVE-47).
        area = (0, 30, W, 700)
        x, y = self.org[0] + self.width / 2, self.org[1] + 14
        self.glide(x, y)
        time.sleep(0.5)
        n = len(self.log())
        self.q.button("left", True)
        time.sleep(0.05)
        waypoints = ((0, 0), (50, 25), (50, -10), (-30, 20), (0, 0))
        seen = set()
        steps_per_seg = 65  # 4 * 65 / 60Hz ~= 4.3s continuous drag
        for (ax, ay), (bx, by) in zip(waypoints, waypoints[1:]):
            for i in range(1, steps_per_seg + 1):
                cx = x + ax + (bx - ax) * i / steps_per_seg
                cy = y + ay + (by - ay) * i / steps_per_seg
                self.q.move_abs(cx, cy)
                time.sleep(1 / 60)
                if i % 20 == 0:
                    seen.add(self.crop(self.frame(), area, 8))
        self.release()
        self.pos = (x, y)
        later = self._window_replay(x, y) if ({"long_drag", "pointer", "settle"} & BROKEN) else ()
        when, samples, _ = self.watch(area, 2.0, later)
        m = self.wait_log(r"wm drag-end wid=(\d+) origin=\((-?\d+),(-?\d+)\)", n, 1)
        drag_ended = bool(m and int(m[1]) == self.wid)
        self.glide(*PARK)
        self.check("pointer-long-drag-settle",
                   drag_ended and len(seen) >= 4 and evaluate_settle(when, SETTLE_S, True),
                   f"last_change={when:.3f}s budget={SETTLE_S}s frames_seen={len(seen)} "
                   f"drag_end={drag_ended} samples={samples}")
        time.sleep(0.4)
        self.locate()

        # 3. Quick flick straight after button release on a mouseUp-triggered control (P2-LIVE-43).
        home = self.org
        self.glide(*self.button(2, "centre", home))
        self.q.button("left", True)
        time.sleep(0.04)
        if {"flick", "pointer"} & BROKEN:
            # Drag off before release so the click is cancelled.
            self.q.move_abs(*PARK)
            time.sleep(0.02)
            self.release()
        else:
            # Release on Zoom button, then flick away immediately with zero pause.
            self.release()
            self.q.move_abs(*PARK)
        self.pos = PARK
        landed = self.until(self.covers_edge, 1.5)
        self.check("pointer-release-flick", landed, f"zoomed={landed}")
        if landed:
            self.settle()
            self.org = (0, 0)
            at = self.origin()
            if at is not None:
                self.press(*self.button(2, "centre", at))
                self.glide(*PARK)
                self.until(lambda: not self.covers_edge(), 3)
                self.settle()
            self.locate()
        else:
            self.glide(*PARK)
            time.sleep(0.3)

    # --- CPU frame-time budget & app launch hook (P1-LIVE-67) ----------------
    def cpu_perf_budget(self, smp=4, json_out=None):
        """Evaluate P1-LIVE-67 NEON-CA perf lines from this run's serial log."""
        mod = _load_cpu_perf_probe()
        report = evaluate_cpu_perf_runs([self.log()], smp=smp)
        if json_out is not None:
            import json
            from pathlib import Path

            p = Path(json_out)
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        host = report["host"]
        self.check(
            "cpu-perf-host-load",
            not host["busy"],
            f"verdict={'NOT MEASURED' if host['busy'] else 'PASS'} "
            f"load1={host['load1']:.3f} limit={host['load_limit']:.3f} "
            f"cpus={host['cpu_count']} smp={host['smp']}",
        )
        for name in mod.SCENARIOS:
            sc = report["scenarios"][name]
            self.check(
                f"cpu-perf-{name}",
                (not host["busy"]) and sc["pass"],
                f"avg_ms={sc['median_avg_ms']:.3f} p99_ms={sc['median_p99_ms']:.3f} "
                f"max_ms={sc['median_max_ms']:.3f} frames={sc['median_frames']}",
            )
        return report

    def desktop_perf_budget(self, smp=4, json_out=None):
        """Evaluate GitHub #149 desktop scenarios from this run's serial log."""
        mod = _load_cpu_perf_probe()
        report = evaluate_desktop_perf_runs([self.log()], smp=smp)
        if json_out is not None:
            import json
            from pathlib import Path

            p = Path(json_out)
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        host = report["host"]
        self.check(
            "desktop-perf-host-load",
            not host["busy"],
            f"verdict={'NOT MEASURED' if host['busy'] else 'PASS'} "
            f"load1={host['load1']:.3f} limit={host['load_limit']:.3f} "
            f"cpus={host['cpu_count']} smp={host['smp']}",
        )
        for name in mod.DESKTOP_PERF_SCENARIOS:
            sc = report["scenarios"][name]
            self.check(
                f"desktop-perf-{name}",
                (not host["busy"]) and sc["pass"],
                f"avg_ms={sc['median_avg_ms']:.3f} p99_ms={sc['median_p99_ms']:.3f} "
                f"max_ms={sc['median_max_ms']:.3f} frames={sc['median_frames']}",
            )
        return report
