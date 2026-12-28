#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-APPKIT-issue410-relative-mouse-gate.sh -- Live arm64 HVF gate for #410:
# relative mouse (no tablet) clicks on Close, Zoom, list rows and a toolbar
# button after starting with the pointer in a corner and after a long resize,
# a drag while the app is losing movement, then the same clicks with an
# absolute tablet.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "APPKIT-issue410-relative-mouse" "$@"
if [ "$GATE_ARCH_MODE" != "arm64" ] && [ "$GATE_HOST_ONLY" -eq 0 ]; then
    gate_die "live #410 gate supports --arch arm64 only"
fi

PROBE_SRC="$GATE_ROOT/tools/tests/HB-APPKIT-issue410-relative-mouse-probe.m"
OUTDIR="$GATE_OUT"
mkdir -p "$OUTDIR"
PROBE_BIN="$OUTDIR/issue410-probe"
HOST_SDK=$(xcrun --show-sdk-path)

xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -I"$GATE_ROOT/include" -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation "$PROBE_SRC" -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only probe build PASS"
    exit 0
fi

IMG="$OUTDIR/img"
rm -rf "$IMG"
gate_vm_image "$IMG" "$PROBE_BIN:/usr/local/bin/issue410-probe"

gate_info "[arm64] Relative mouse (no tablet), corner start, long resize, then tablet"
/usr/bin/python3 - "$GATE_ROOT" "$IMG" "$OUTDIR" <<'PY'
import os
import shlex
import subprocess
import sys
import time
from pathlib import Path

root = Path(sys.argv[1])
img = sys.argv[2]
out = Path(sys.argv[3])
sys.path.insert(0, str(root / "tools/tests/lib"))
sys.path.insert(0, str(root / "tools/tests/desktop-e2e"))
from eden_vm import EdenVM

def qemu_cmd(outdir):
    env = os.environ.copy()
    env["EDEN_QEMU_REL_MOUSE"] = "1"
    args = ["sh", str(root / "tools/qemu/eden-desktop.sh"), "--arch", "arm64",
            "--autologin", "--headless", "--preset", "1280x800", "--hidpi", "1",
            "--no-audio", "--reuse-img", "--img-dir", img,
            "--qmp", f"pipe:{outdir}/qmp", "--dry-run"]
    text = subprocess.check_output(args, env=env, text=True)
    line = text.split("DRY-RUN QEMU COMMAND:\n", 1)[1].splitlines()[0]
    toks = shlex.split(line)
    cmd = []
    i = 0
    while i < len(toks):
        if toks[i] == "-device" and i + 1 < len(toks) and toks[i + 1] == "virtio-tablet-pci,id=vtab":
            i += 2
            continue
        cmd.append(toks[i])
        i += 1
    assert "virtio-mouse-pci,id=vmouse" in cmd and "virtio-tablet-pci,id=vtab" not in cmd
    return cmd

def read_geom(vm):
    geom = {}
    for ln in vm.read("/tmp/issue410-geom").splitlines():
        parts = ln.split()
        if len(parts) >= 5 and parts[0] == "win":
            geom["win"] = tuple(float(v) for v in parts[1:5])
        elif len(parts) >= 3 and parts[0] != "screen":
            geom[parts[0]] = (float(parts[1]), float(parts[2]))
    return geom

def events(vm):
    return vm.read("/tmp/issue410-events.log")

def drag_lines(vm):
    return [ln for ln in events(vm).splitlines() if ln.startswith("DRAG ")]

def wait_event(vm, needle, timeout=2.0):
    return vm.wait_until(lambda: needle in events(vm), timeout)

class RelMouse:
    def __init__(self, qmp):
        self.q = qmp
        self.x = 0.0
        self.y = 0.0
    def send(self, dx, dy):
        dx, dy = int(dx), int(dy)
        if dx or dy:
            self.q.send_events([
                {"type": "rel", "data": {"axis": "x", "value": dx}},
                {"type": "rel", "data": {"axis": "y", "value": dy}}])
            self.x = max(0.0, min(1279.0, self.x + dx))
            self.y = max(0.0, min(799.0, self.y + dy))
    def corner(self):
        self.send(-4000, -4000)
        self.x, self.y = 0.0, 0.0
        time.sleep(0.25)
    def move_to(self, tx, ty, steps=24, delay=0.007):
        sx, sy = self.x, self.y
        for i in range(1, steps + 1):
            nx = max(0.0, min(1279.0, float(round(sx + (tx - sx) * i / steps))))
            ny = max(0.0, min(799.0, float(round(sy + (ty - sy) * i / steps))))
            self.send(int(nx - self.x), int(ny - self.y))
            time.sleep(delay)
    def click(self, x, y):
        self.move_to(x, y)
        time.sleep(0.12)
        self.q.button("left", True)
        time.sleep(0.07)
        self.q.button("left", False)
        time.sleep(0.22)

def start_probe(vm):
    vm.run("rm -f /tmp/issue410-ready /tmp/issue410-geom /tmp/issue410-geom.* "
           "/tmp/issue410-events.log /tmp/issue410-probe.log")
    pid = vm.start("HOME=/var/root /usr/local/bin/issue410-probe", "/tmp/issue410-probe.log")
    if not vm.wait_file("/tmp/issue410-ready", 10):
        raise RuntimeError("probe did not show its window: " + vm.read("/tmp/issue410-probe.log"))
    time.sleep(0.3)
    return pid

def click_controls(vm, mouse, tag, relocate=False):
    geom = read_geom(vm)
    if relocate:
        mouse.click(*geom["row2"])
        vm.check(f"{tag}-row2", wait_event(vm, "ROW 2"), events(vm))
        mouse.click(*geom["row3"])
        vm.check(f"{tag}-row3", wait_event(vm, "ROW 3"), events(vm))
    else:
        vm.check(f"{tag}-row2", "ROW 2" in events(vm), events(vm))
        vm.check(f"{tag}-row3", "ROW 3" in events(vm), events(vm))
        geom = read_geom(vm)
    mouse.click(*geom["tool"])
    vm.check(f"{tag}-toolbar", wait_event(vm, "TOOLBAR"), events(vm))
    old_win = geom["win"]
    mouse.click(*geom["zoom"])
    vm.check(f"{tag}-zoom", wait_event(vm, "ZOOM"), events(vm))
    vm.wait_until(lambda: read_geom(vm).get("win") != old_win, 2.0)
    geom = read_geom(vm)
    mouse.click(*geom["close"])
    vm.check(f"{tag}-close", wait_event(vm, "CLOSE_CLICK"), events(vm))
    vm.check(f"{tag}-closed", wait_event(vm, "CLOSED"), events(vm))

def phase_relative():
    outdir = out / "rel"
    with EdenVM(img, str(outdir), command=qemu_cmd(outdir)) as vm:
        mouse = RelMouse(vm.qmp)
        mouse.corner()
        start_probe(vm)
        click_controls(vm, mouse, "corner", relocate=True)
        vm.run("killall -9 issue410-probe 2>/dev/null || true")

        mouse.corner()
        start_probe(vm)
        before = read_geom(vm)
        wx, wy, ww, wh = before["win"]
        mouse.move_to(wx + ww - 2.0, wy + wh - 2.0, steps=24)
        time.sleep(0.15)
        vm.qmp.button("left", True)
        time.sleep(0.12)
        for cycle in range(4):
            for _ in range(50):
                mouse.send(3, 2)
                time.sleep(0.003)
            if cycle < 3:
                for _ in range(50):
                    mouse.send(-3, -2)
                    time.sleep(0.003)
        time.sleep(0.15)
        vm.qmp.button("left", False)
        vm.wait_until(lambda: read_geom(vm).get("win") != before["win"], 5.0)
        time.sleep(0.3)
        after = read_geom(vm)
        vm.check("resize-happened", after["win"][2] > ww + 50 and after["win"][3] > wh + 40,
                 f"before={before['win']} after={after['win']}")
        mouse.click(*after["row2"])
        vm.check("resize-row2", wait_event(vm, "ROW 2"), events(vm))
        mouse.click(*after["row3"])
        vm.check("resize-row3", wait_event(vm, "ROW 3"), events(vm))
        mouse.click(*after["tool"])
        vm.check("resize-toolbar", wait_event(vm, "TOOLBAR"), events(vm))
        old_win = after["win"]
        mouse.click(*after["zoom"])
        vm.check("resize-zoom", wait_event(vm, "ZOOM"), events(vm))
        vm.wait_until(lambda: read_geom(vm).get("win") != old_win, 2.0)
        geom = read_geom(vm)
        mouse.click(*geom["close"])
        vm.check("resize-close", wait_event(vm, "CLOSE_CLICK"), events(vm))
        vm.check("resize-closed", wait_event(vm, "CLOSED"), events(vm))
        vm.run("killall -9 issue410-probe 2>/dev/null || true")

        # Drag inside the app while it is stopped and its HID event port fills,
        # so hidd drops motion for this drag. The dragged position must match
        # the real pointer before the button is released.
        mouse.corner()
        pid = start_probe(vm)
        geom = read_geom(vm)
        mouse.move_to(*geom["drag"], steps=24)
        time.sleep(0.12)
        vm.qmp.button("left", True)
        time.sleep(0.15)
        for _ in range(4):
            mouse.send(3, 1)
            time.sleep(0.02)
        time.sleep(0.1)
        vm.check("drag-start", "DRAG_DOWN" in events(vm), events(vm))
        vm.run(f"kill -STOP {pid}")
        time.sleep(0.1)
        for _ in range(20):
            mouse.send(10, 5)
            time.sleep(0.02)
        time.sleep(0.6)
        vm.run(f"kill -CONT {pid}")
        time.sleep(1.0)
        before_drags = len(drag_lines(vm))
        mouse.send(5, 0)
        time.sleep(0.2)
        vm.check("drag-event-after-loss",
                 vm.wait_until(lambda: len(drag_lines(vm)) > before_drags, 3.0),
                 events(vm))
        drags = drag_lines(vm)
        last = drags[-1].split() if drags else []
        actual_x, actual_y = (float(last[1]), float(last[2])) if len(last) >= 3 else (-1.0, -1.0)
        err_x, err_y = abs(actual_x - mouse.x), abs(actual_y - mouse.y)
        vm.check("drag-position-matches-pointer", err_x <= 2.0 and err_y <= 2.0,
                 f"dragged=({actual_x:.1f},{actual_y:.1f}) "
                 f"pointer=({mouse.x:.1f},{mouse.y:.1f})")
        vm.check("drag-not-released", "DRAG_UP" not in events(vm), events(vm))
        vm.qmp.button("left", False)
        vm.check("drag-release", wait_event(vm, "DRAG_UP"), events(vm))
        rc = vm.finish()
    return rc

def phase_tablet():
    with EdenVM(img, str(out / "tablet")) as vm:
        start_probe(vm)
        geom = read_geom(vm)
        vm.qmp.click(*geom["row2"])
        vm.check("tablet-row2", wait_event(vm, "ROW 2"), events(vm))
        geom = read_geom(vm)
        vm.qmp.click(*geom["row3"])
        vm.check("tablet-row3", wait_event(vm, "ROW 3"), events(vm))
        geom = read_geom(vm)
        vm.qmp.click(*geom["tool"])
        vm.check("tablet-toolbar", wait_event(vm, "TOOLBAR"), events(vm))
        old_win = geom["win"]
        vm.qmp.click(*geom["zoom"])
        vm.check("tablet-zoom", wait_event(vm, "ZOOM"), events(vm))
        vm.wait_until(lambda: read_geom(vm).get("win") != old_win, 2.0)
        geom = read_geom(vm)
        vm.qmp.click(*geom["close"])
        vm.check("tablet-close", wait_event(vm, "CLOSE_CLICK"), events(vm))
        vm.check("tablet-closed", wait_event(vm, "CLOSED"), events(vm))
        rc = vm.finish()
    return rc

rc = phase_relative()
rc |= phase_tablet()
sys.exit(rc)
PY

gate_info "HB-APPKIT-issue410-relative-mouse PASS"
