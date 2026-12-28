#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: EdenOS Contributors
# Contributor email: contributors@edenos.org
# Year: 2026
#
# HB-SUI-settings-pages-gate.sh -- live arm64 gate for issue #412: the Wi-Fi,
# Sound, Appearance and Clock popover settings rows must open the matching
# System Settings page both when Settings is closed (launch --pane) and when
# Settings is already running on another page (notify + focus).
set -eu
. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "SUI-SETTINGS-PAGES" "$@"

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) gate_die "run with --arch arm64 (live HVF desktop gate)" ;;
esac

SYS="${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}"
SYSROOT_BIN="$SYS/System/Library/CoreServices/SystemUIServer"
[ -x "$SYSROOT_BIN" ] || gate_die "missing staged SystemUIServer: $SYSROOT_BIN"
gate_verify_code "$GATE_ROOT/CoreServices/SystemUIServer/SUIAppState.m" \
    "$GATE_ROOT/CoreServices/SystemUIServer/Popups/SUIWiFiPopover.m" \
    "$GATE_ROOT/CoreServices/SystemUIServer/Popups/SUISoundPopover.m" \
    "$GATE_ROOT/CoreServices/SystemUIServer/Popups/SUIAppearancePopover.m" \
    "$GATE_ROOT/CoreServices/SystemUIServer/Popups/SUIClockPopover.m"
gate_verify_bin arm64 "$SYSROOT_BIN"

OUTDIR="$GATE_OUT/arm64"
mkdir -p "$OUTDIR"
gate_info "[arm64] building desktop image with staged SystemUIServer"
gate_vm_image "$OUTDIR/img"

/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$OUTDIR" <<'PYEOF'
import re, sys, time
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out = sys.argv[2]
SW, SH = 1280.0, 800.0
# Status-item centres and popover settings-row points at 1280x800@1x.
ICONS = {"wifi": 1114, "sound": 1082, "appearance": 1146, "clock": 1217}
ROW_Y = 15
ROWS = {"wifi": (1080, 217), "sound": (1060, 267),
        "appearance": (1084, 266), "clock": (1070, 300)}
EXPECT = {"wifi": "network", "sound": "sound",
          "appearance": "appearance", "clock": "about"}


def ss_proc(vm):
    rc, txt = vm.run("ps -axo pid,args | grep -E 'MacOS/System Settings' | grep -v grep")
    rows = []
    for ln in txt.splitlines():
        m = re.match(r"\s*(\d+)\s+(.*)", ln)
        if m:
            rows.append((int(m.group(1)), m.group(2)))
    return rows


def parse_ready(vm):
    rc, txt = vm.run("cat /tmp/systemuiserver.ready 2>/dev/null || true")
    out = {}
    m = re.search(r"disp_w=(\d+)\s+disp_h=(\d+)", txt)
    if m:
        out["disp"] = (float(m.group(1)), float(m.group(2)))
    b = re.search(r"builtin sound_cx=(\d+) net_cx=(\d+) theme_cx=(\d+) clock_cx=(\d+) cy=(\d+)", txt)
    if b:
        out["sound"] = int(b.group(1)); out["wifi"] = int(b.group(2))
        out["appearance"] = int(b.group(3)); out["clock"] = int(b.group(4))
        out["cy"] = int(b.group(5))
    return out


def wait_log(vm, needle, timeout=6.0):
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout:
        txt = vm.read("/tmp/systemuiserver.log")
        if needle in txt:
            return True, txt
        time.sleep(0.15)
    return False, vm.read("/tmp/systemuiserver.log")


def region_delta(a, b, bbox=(300, 90, 980, 680)):
    da, db = a.region_bytes(bbox), b.region_bytes(bbox)
    return sum(1 for i in range(0, len(da) - 3, 3 * 17) if da[i:i+3] != db[i:i+3])


def click_settings(vm, name):
    ready = parse_ready(vm)
    assert ready.get("disp") == (SW, SH), f"unexpected display {ready}"
    q = vm.qmp
    q.click(ready[name], ready.get("cy", ROW_Y), sw=SW, sh=SH)
    time.sleep(0.5)
    x, y = ROWS[name]
    q.click(x, y, sw=SW, sh=SH)


with EdenVM(f"{out}/img", out) as vm:
    q = vm.qmp
    fails = 0

    # --- Phase 1: Settings closed -> each row launches Settings with --pane ---
    vm.check("settings_starts_closed", len(ss_proc(vm)) == 0)
    closed_shots = {}
    for name in ("wifi", "sound", "appearance", "clock"):
        before = vm.read("/tmp/systemuiserver.log")
        click_settings(vm, name)
        want = EXPECT[name]
        # wait for process and pane argument
        t0 = time.monotonic()
        procs = []
        while time.monotonic() - t0 < 6:
            procs = ss_proc(vm)
            if procs:
                break
            time.sleep(0.15)
        args = procs[0][1] if procs else ""
        pane_arg_ok = bool(procs) and f"--pane {want}" in args
        txt = vm.read("/tmp/systemuiserver.log")
        delta = txt[len(before):] if txt.startswith(before) else txt
        log_ok = (f"launched '/System/Applications/System Settings.app/Contents/MacOS/System Settings' pid=" in delta
                  and f"pane='{want}'" in delta)
        time.sleep(0.8)
        closed_shots[name] = vm.screenshot(f"closed-{name}.png")
        vm.check(f"closed_{name}_launch_pane_{want}", pane_arg_ok and log_ok,
                 f"args={args!r} log_pane={log_ok}")
        if not (pane_arg_ok and log_ok):
            fails += 1
        # kill Settings so the next row must launch again
        if procs:
            pid = procs[0][0]
            vm.run(f"kill -9 {pid}")
            vm.wait_until(lambda: len(ss_proc(vm)) == 0, 5)
        time.sleep(0.4)

    # --- Phase 2: Settings open on Displays -> rows notify and focus same pid ---
    # use a marker file so the launch page can be checked from startup output
    vm.run("rm -f /tmp/ss412-open.log")
    vm.start("env SS_VF6E_READY_MARKER=1 HOME=/var/root '/System/Applications/System Settings.app/Contents/MacOS/System Settings' --pane displays",
             "/tmp/ss412-open.log")
    t0 = time.monotonic()
    while time.monotonic() - t0 < 8:
        procs = ss_proc(vm)
        if procs and "SS_VF6E_LAUNCH_READY=displays" in vm.read("/tmp/ss412-open.log"):
            break
        time.sleep(0.2)
    procs = ss_proc(vm)
    pid = procs[0][0] if procs else -1
    vm.check("settings_open_on_displays", bool(procs) and "--pane displays" in procs[0][1],
             f"pid={pid} args={procs[0][1] if procs else ''!r}")
    time.sleep(0.7)
    prev = vm.screenshot("open-start-displays.png")
    open_shots = {}
    for name in ("wifi", "sound", "appearance", "clock"):
        want = EXPECT[name]
        before = vm.read("/tmp/systemuiserver.log")
        click_settings(vm, name)
        time.sleep(1.0)
        txt = vm.read("/tmp/systemuiserver.log")
        delta = txt[len(before):] if txt.startswith(before) else txt
        posted = f"posted Settings pane '{want}'" in delta or f"posted Settings pane '{want}'" in txt
        focused = f"focused existing 'System Settings' pid={pid}" in delta or f"focused existing 'System Settings' pid={pid}" in txt
        procs2 = ss_proc(vm)
        same_pid = len(procs2) == 1 and procs2[0][0] == pid
        im = vm.screenshot(f"open-{name}.png")
        changed = region_delta(prev, im) > 400
        open_shots[name] = im
        vm.check(f"open_{name}_notify_pane_{want}", posted and focused and same_pid and changed,
                 f"posted={posted} focused={focused} same_pid={same_pid} page_changed={changed}")
        if not (posted and focused and same_pid and changed):
            fails += 1
        prev = im
        time.sleep(0.3)

    # Leave Settings closed cleanly.
    if pid > 0:
        vm.run(f"kill -9 {pid}")
    vm.check("closed_phase_screenshots_distinct",
             len({im.crc32() for im in closed_shots.values()}) == 4,
             f"screenshots={len(closed_shots)}")
    sys.exit(vm.finish())
PYEOF
gate_info "HB-SUI-SETTINGS-PAGES-PASS"
