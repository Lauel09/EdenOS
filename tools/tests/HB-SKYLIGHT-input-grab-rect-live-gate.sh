#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (c) 2026 EdenOS Contributors.
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-SKYLIGHT-input-grab-rect-live-gate.sh -- Live arm64 HVF two-process probe
# exercising SkyLightServer + AppKit modal input grabs and window input rects:
#   1. Real _appkit_should_deliver_pointer integration unit test on arm64
#   2. AppKit popup modal grab (DEFAULT + WINDOW_ONLY): inside popup, owner's
#      main window, outside click over second app's window, owner killed while
#      grabbing, and screen lock while grabbing (with shieldStateChanged check)
#   3. Window input_rect with a second app's window underneath
# Records who received every click and asserts clean serial logs.
#
# Usage:
#   sh tools/tests/HB-SKYLIGHT-input-grab-rect-live-gate.sh [--arch arm64]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "SKYLIGHT-input-grab-rect-live" "$@"

[ "$GATE_ARCHES" = "arm64" ] \
    || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/skylight/live_input_grab_rect_probe.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    if [ -f "$_out/qemu.pid" ]; then
        _qp=$(cat "$_out/qemu.pid" 2>/dev/null || true)
        if [ -n "$_qp" ]; then
            kill "$_qp" 2>/dev/null || true
        fi
        rm -f "$_out/qemu.pid"
    fi
    rm -f "$_out/qmp.in" "$_out/qmp.out" "$_out/gate.esp.img" "$_out/gate.hfs.img" "$_out/gate.img"
    release_bootslot
}

resolve_sdk() {
    if [ -d "$EDEN_SDK/usr/include" ]; then
        echo "$EDEN_SDK"
        return 0
    fi
    if [ -d "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk/usr/include" ]; then
        echo "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
        return 0
    fi
    echo "$EDEN_SYSROOT"
}

_clang="$GATE_TC/usr/bin/clang"
_ld="$GATE_TC/usr/bin/ld64"
[ -x "$_clang" ] || gate_die "EdenOS clang missing: $_clang"
_sdk=$(resolve_sdk)

_probe_bin="$_out/live_input_grab_rect_probe"
gate_info "[arm64] Cross-compiling live_input_grab_rect_probe.m against EdenOS AppKit + SkyLight"
"$_clang" -arch arm64 --target=arm64-apple-darwin20 -O2 -Wall -Wextra -fblocks \
    -Wno-deprecated-declarations -Wno-missing-method-return-type \
    -Wno-ignored-pragmas -Wno-nullability-completeness \
    --sysroot="$_sdk" -mmacos-version-min=11.0 \
    --ld-path="$_ld" \
    -I"$GATE_ROOT/CoreServices/SkyLightServer" \
    -I"$GATE_ROOT/Frameworks/SkyLight" \
    -I"$GATE_ROOT/Frameworks" \
    -I"$GATE_ROOT/include" \
    -isystem "$_sys/usr/include" \
    -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
    -F"$_sys/System/Library/Frameworks" \
    -F"$_sys/System/Library/PrivateFrameworks" \
    "$PROBE_SRC" \
    -framework AppKit -framework Foundation -framework CoreFoundation \
    -framework CoreGraphics -framework IOSurface -framework SkyLight \
    -lobjc -lSystem \
    -o "$_probe_bin" > "$_out/build-probe.log" 2>&1 || {
    cat "$_out/build-probe.log" >&2
    gate_die "[arm64] live_input_grab_rect_probe build failed"
}
chmod 755 "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

gate_info "[arm64] Staging probe into temporary root and building cold boot image"
gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -a "$_sys" "$_stage"
# The shared sysroot's /etc/eden-display-mode may have been left at 2x by
# another desktop test; this gate's coordinates are logical 1280x800@1x.
mkdir -p "$_stage/etc"
printf '1280x800@1x\n' > "$_stage/etc/eden-display-mode"
mkdir -p "$_stage/usr/local/bin"
cp -f "$_probe_bin" "$_stage/usr/local/bin/live_input_grab_rect_probe"
chmod 755 "$_stage/usr/local/bin/live_input_grab_rect_probe"

sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
    --root "$_stage" --boot-args "serial=3" \
    -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 40 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock

trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Booting QEMU HVF (1280x800@1x) for live input grab + input rect checks (slot=$BOOTSLOT)"

python3 - "$_out" "$_qbin" "$_edk2" "$GATE_ROOT" << 'PYEOF'
import os
import re
import select
import subprocess
import sys
import time

out, qbin, edk2, root = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

SW, SH = 1280.0, 800.0
esp = os.path.join(out, "gate.esp.img")
hfs = os.path.join(out, "gate.hfs.img")
qmp_prefix = os.path.join(out, "qmp")
for suf in (".in", ".out"):
    pf = qmp_prefix + suf
    if os.path.exists(pf):
        os.unlink(pf)
    os.mkfifo(pf)

argv = [
    qbin,
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=1280,yres=800",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-chardev", f"pipe,id=qmp0,path={qmp_prefix}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser_path = os.path.join(out, "serial.log")
clean_path = os.path.join(out, "serial.clean.log")
checks_path = os.path.join(out, "live.checks.out")
ser = open(ser_path, "wb", buffering=0)
qerr = open(os.path.join(out, "qemu.log"), "wb")
proc = subprocess.Popen(
    argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qerr, bufsize=0
)
with open(os.path.join(out, "qemu.pid"), "w") as pf_out:
    pf_out.write(str(proc.pid))

qmp = QMPDriver.connect_pipe(qmp_prefix)
buf = bytearray()

def pump_until(pattern, timeout_s=40.0, start_pos=None):
    if start_pos is None:
        start_pos = len(buf)
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout_s:
        if proc.poll() is not None:
            return None
        r, _, _ = select.select([proc.stdout], [], [], 0.15)
        if r:
            ch = os.read(proc.stdout.fileno(), 8192)
            if not ch:
                return None
            ser.write(ch)
            buf.extend(ch)
        txt = buf[start_pos:].decode("utf-8", "replace")
        m = re.search(pattern, txt)
        if m:
            return m
    return None

def send_cmd(cmd):
    proc.stdin.write((cmd + "\n").encode("utf-8"))
    proc.stdin.flush()

def run_capture(cmd, tag, timeout_s=25.0):
    pos = len(buf)
    send_cmd(f"printf '===%s_B===\\n' {tag}; {cmd}; printf '\\n===%s_E===\\n' {tag}")
    m = pump_until(rf"==={tag}_E===", timeout_s=timeout_s, start_pos=pos)
    if not m:
        return ""
    txt = buf[pos:].decode("utf-8", "replace").replace("\r", "")
    bm = re.search(rf"==={tag}_B===\n(.*?)==={tag}_E===", txt, re.S)
    return bm.group(1) if bm else ""

def wait_for_log(path, pattern, tag, timeout_s=10.0):
    t0 = time.monotonic()
    idx = 0
    while time.monotonic() - t0 < timeout_s:
        idx += 1
        txt = run_capture(f"cat {path} 2>/dev/null || true", f"{tag}_{idx}", timeout_s=10.0)
        if re.search(pattern, txt):
            return txt
        time.sleep(0.15)
    return run_capture(f"cat {path} 2>/dev/null || true", f"{tag}_final", timeout_s=10.0)

def count_clicks(txt, target):
    return len(re.findall(rf"^CLICK target={re.escape(target)}\b", txt, re.M))

checks = []
def record(name, cond, detail=""):
    st = "PASS" if cond else "FAIL"
    ln = f"CHECK {name}: {st}" + (f" # {detail}" if detail else "")
    checks.append(ln)
    print(f"  [arm64-live] {ln}", flush=True)

def click_and_settle(x, y, wait_s=0.35):
    qmp.click(x, y, button="left", sw=SW, sh=SH)
    time.sleep(wait_s)

def notify_state(topic, tag):
    out_txt = run_capture(
        f"/usr/local/bin/live_input_grab_rect_probe --mode notify_state --topic {topic}",
        tag,
        timeout_s=10.0,
    )
    m = re.search(rf"STATE {re.escape(topic)}=(\d+)", out_txt)
    return int(m.group(1)) if m else -1

try:
    # 1. Wait for login prompt & log in on serial, then unlock loginwindow
    if not pump_until(r"login:", timeout_s=120.0, start_pos=0):
        raise RuntimeError("Timed out waiting for login prompt")
    pos = len(buf)
    send_cmd("root")
    if not pump_until(r"(root@localhost|~ #|~#|\$ )", timeout_s=20.0, start_pos=pos):
        send_cmd("")
        time.sleep(1.0)

    if pump_until(r"LOGINWINDOW: login screen ready", timeout_s=30.0, start_pos=0):
        unlock_pos = len(buf)
        qmp.type_text("edenpass")
        time.sleep(0.2)
        qmp.press_return()
        pump_until(r"LOGINWINDOW: desktop session ready", timeout_s=25.0, start_pos=unlock_pos)

    # Wait for desktop / SkyLightServer ready
    t0 = time.monotonic()
    ready = False
    while time.monotonic() - t0 < 60.0:
        ps_txt = run_capture("ps -axo pid,comm | grep -E 'SkyLightServer|Dock' || true", "WAIT_SLS")
        if "SkyLightServer" in ps_txt and "Dock" in ps_txt:
            ready = True
            break
        time.sleep(1.0)
    record("desktop_ready", ready, "SkyLightServer+Dock running")
    if not ready:
        raise RuntimeError("Desktop did not become ready")
    time.sleep(1.5)

    # 2. Run real _appkit_should_deliver_pointer unit mode on arm64
    unit_out = run_capture("/usr/local/bin/live_input_grab_rect_probe --mode unit", "UNIT", timeout_s=30.0)
    for uln in unit_out.splitlines():
        if uln.startswith("UNIT_CHECK") or uln.startswith("SUMMARY:"):
            print(f"  [arm64-unit] {uln}", flush=True)
    record(
        "appkit_should_deliver_pointer_unit",
        bool(re.search(r"^SUMMARY: PASS=\d+ FAIL=0 FAILS=0$", unit_out, re.M)),
        "all real AppKit _appkit_should_deliver_pointer cases",
    )

    # 3. Launch Process B (B_main at SkyLight [200,900)x[200,600))
    run_capture("rm -f /tmp/p_b.log /tmp/p_a.log /tmp/p_rect.log /tmp/p_sh.log", "CLEAN_LOGS")
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_b --log /tmp/p_b.log >/dev/null 2>&1 & echo $! > /tmp/p_b.pid",
        "START_B",
    )
    b_txt = wait_for_log("/tmp/p_b.log", r"READY_B pid=", "WAIT_B")
    record("app_b_ready", "READY_B pid=" in b_txt, b_txt.strip().splitlines()[-1] if b_txt.strip() else "empty")

    # Baseline click on B_main at (700, 380)
    b0 = count_clicks(b_txt, "B_main")
    click_and_settle(700, 380)
    b_txt = run_capture("cat /tmp/p_b.log", "B_BASE")
    b1 = count_clicks(b_txt, "B_main")
    record("baseline_click_hits_B_main", b1 == b0 + 1, f"click(700,380) -> B_main={b1 - b0}")

    # 4. AppKit popup grab (DEFAULT): inside popup, owner main, outside over B_main
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_a_grab --flags 0 --log /tmp/p_a.log >/dev/null 2>&1 & echo $! > /tmp/p_a.pid",
        "START_A_DEF",
    )
    a_txt = wait_for_log("/tmp/p_a.log", r"READY_A pid=.*grab_rc=0", "WAIT_A_DEF")
    record("grab_default_acquired", "grab_rc=0" in a_txt, a_txt.strip().splitlines()[-1] if a_txt.strip() else "empty")

    # 4a. Inside popup (420, 390): A_popup gets click with real origin (300,320), B_main gets 0
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_IN"), "B_main")
    click_and_settle(420, 390)
    a_txt = run_capture("cat /tmp/p_a.log", "A_AFTER_IN")
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_IN"), "B_main")
    popup_clicks = count_clicks(a_txt, "A_popup")
    origin_ok = bool(re.search(r"CLICK target=A_popup .*frame=\(300\.0,320\.0,240\.0,180\.0\)", a_txt))
    loc_ok = bool(re.search(r"CLICK target=A_popup .*loc=\(120\.0,90\.0\)", a_txt))
    record(
        "grab_inside_popup_click",
        popup_clicks == 1 and b_after == b_before and origin_ok and loc_ok,
        f"click(420,390) -> A_popup={popup_clicks}, B_main={b_after - b_before}, real_frame={origin_ok}, loc_120_90={loc_ok}",
    )

    # 4b. Owner's main window (120, 420) under DEFAULT: A_main gets click, grab stays active
    click_and_settle(120, 420)
    a_txt = run_capture("cat /tmp/p_a.log", "A_AFTER_MAIN")
    main_clicks = count_clicks(a_txt, "A_main")
    not_dismissed = "DISMISSED" not in a_txt
    record(
        "grab_default_owner_main_click",
        main_clicks == 1 and not_dismissed,
        f"click(120,420) -> A_main={main_clicks}, dismissed={not not_dismissed}",
    )

    # 4c. Outside click over B_main (700, 380): dismisses grab (reason=1), NOBODY receives click
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_OUT"), "B_main")
    a_pop_before = count_clicks(a_txt, "A_popup")
    a_main_before = count_clicks(a_txt, "A_main")
    click_and_settle(700, 380, wait_s=0.45)
    a_txt = wait_for_log("/tmp/p_a.log", r"DISMISSED reason=1", "WAIT_DISMISS_OUT", timeout_s=5.0)
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_OUT"), "B_main")
    a_pop_after = count_clicks(a_txt, "A_popup")
    a_main_after = count_clicks(a_txt, "A_main")
    dismiss_out = bool(re.search(r"DISMISSED reason=1 wid=\d+", a_txt))
    record(
        "grab_outside_click_dismisses_and_swallows",
        dismiss_out and b_after == b_before and a_pop_after == a_pop_before and a_main_after == a_main_before,
        f"click(700,380) -> dismissed_r1={dismiss_out}, A_popup={a_pop_after - a_pop_before}, A_main={a_main_after - a_main_before}, B_main={b_after - b_before}",
    )

    # Stop app_a gracefully
    run_capture("kill -TERM $(cat /tmp/p_a.pid) 2>/dev/null || true; sleep 0.3", "STOP_A1")

    # 5. AppKit popup grab (WINDOW_ONLY): click on owner's main window (120,420) dismisses & swallows!
    run_capture("rm -f /tmp/p_a.log", "CLEAN_A2")
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_a_grab --flags 1 --log /tmp/p_a.log >/dev/null 2>&1 & echo $! > /tmp/p_a.pid",
        "START_A_WO",
    )
    a_txt = wait_for_log("/tmp/p_a.log", r"READY_A pid=.*grab_rc=0", "WAIT_A_WO")
    click_and_settle(120, 420, wait_s=0.45)
    a_txt = wait_for_log("/tmp/p_a.log", r"DISMISSED reason=1", "WAIT_WO_DISM", timeout_s=5.0)
    wo_main = count_clicks(a_txt, "A_main")
    wo_dism = bool(re.search(r"DISMISSED reason=1 wid=\d+", a_txt))
    record(
        "grab_window_only_owner_main_dismisses",
        wo_dism and wo_main == 0,
        f"click(120,420) under WINDOW_ONLY -> dismissed_r1={wo_dism}, A_main={wo_main}",
    )
    run_capture("kill -TERM $(cat /tmp/p_a.pid) 2>/dev/null || true; sleep 0.3", "STOP_A2")

    # 6. Owner killed (SIGKILL) while grabbing -> grab auto-released, B_main receives next click
    run_capture("rm -f /tmp/p_a.log", "CLEAN_A3")
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_a_grab --flags 0 --log /tmp/p_a.log >/dev/null 2>&1 & echo $! > /tmp/p_a.pid",
        "START_A_KILL",
    )
    a_txt = wait_for_log("/tmp/p_a.log", r"READY_A pid=.*grab_rc=0", "WAIT_A_KILL")
    record("grab_for_kill_acquired", "grab_rc=0" in a_txt, "owner grabbing before kill -9")
    run_capture("kill -9 $(cat /tmp/p_a.pid) 2>/dev/null || true; sleep 0.5", "KILL_A3")
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_KILL"), "B_main")
    click_and_settle(700, 380)
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_KILL"), "B_main")
    record(
        "grab_released_on_owner_kill",
        b_after == b_before + 1,
        f"after kill -9 owner, click(700,380) -> B_main={b_after - b_before}",
    )

    # 7. Screen lock while grabbing -> dismisses grab (reason=2) + shieldStateChanged 0->1->0, blocks clicks
    run_capture("rm -f /tmp/p_a.log /tmp/p_sh.log", "CLEAN_A4")
    sh_before = notify_state("org.edenos.skylight.shieldStateChanged", "SH_PRE")
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_a_grab --flags 0 --log /tmp/p_a.log >/dev/null 2>&1 & echo $! > /tmp/p_a.pid",
        "START_A_LOCK",
    )
    a_txt = wait_for_log("/tmp/p_a.log", r"READY_A pid=.*grab_rc=0", "WAIT_A_LOCK")
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode shield --log /tmp/p_sh.log >/dev/null 2>&1 & echo $! > /tmp/p_sh.pid",
        "START_SHIELD",
    )
    sh_txt = wait_for_log("/tmp/p_sh.log", r"SHIELD_UP pid=", "WAIT_SHIELD")
    a_txt = wait_for_log("/tmp/p_a.log", r"DISMISSED reason=2", "WAIT_LOCK_DISM", timeout_s=5.0)
    sh_during = notify_state("org.edenos.skylight.shieldStateChanged", "SH_DUR")
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_LOCK_CLK"), "B_main")
    a_pop_before = count_clicks(a_txt, "A_popup")
    click_and_settle(420, 390)
    a_txt2 = run_capture("cat /tmp/p_a.log", "A_AFTER_LOCK_CLK")
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_LOCK_CLK"), "B_main")
    run_capture("kill -TERM $(cat /tmp/p_sh.pid) 2>/dev/null || true; sleep 0.4", "STOP_SHIELD")
    sh_after = notify_state("org.edenos.skylight.shieldStateChanged", "SH_POST")
    run_capture("kill -TERM $(cat /tmp/p_a.pid) 2>/dev/null || true; sleep 0.3", "STOP_A4")

    lock_dism = bool(re.search(r"DISMISSED reason=2 wid=\d+", a_txt))
    lock_blocked = (count_clicks(a_txt2, "A_popup") == a_pop_before) and (b_after == b_before)
    record(
        "grab_dismissed_on_screen_lock",
        lock_dism and lock_blocked and sh_before == 0 and sh_during == 1 and sh_after == 0,
        f"shield_state={sh_before}->{sh_during}->{sh_after}, dismissed_r2={lock_dism}, click_blocked={lock_blocked}",
    )

    # 7b. Click-through: real AppKit tooltip window and ignoresMouseEvents window
    #     above B_main; clicks must reach B_main below (wm_hit_test_locked).
    run_capture("rm -f /tmp/p_b_tip.cmd /tmp/p_b_tip_hide.cmd /tmp/p_ct.log", "CLEAN_CT")
    qmp.move_abs(380.0, 340.0, sw=SW, sh=SH)
    time.sleep(0.2)
    run_capture("touch /tmp/p_b_tip.cmd", "SHOW_TIP")
    b_tip_txt = wait_for_log("/tmp/p_b.log", r"TOOLTIP_SHOW wid=\d+ frame=", "WAIT_TIP", timeout_s=5.0)
    tip_m = re.search(
        r"TOOLTIP_SHOW wid=(\d+) frame=\(([-\d.]+),([-\d.]+),([-\d.]+),([-\d.]+)\) qmp=\(([-\d.]+),([-\d.]+)\)",
        b_tip_txt,
    )
    tip_shown = tip_m is not None and float(tip_m.group(4)) > 5.0 and float(tip_m.group(5)) > 5.0
    tip_x = float(tip_m.group(6)) if tip_m else 0.0
    tip_y = float(tip_m.group(7)) if tip_m else 0.0
    record(
        "tooltip_window_shown",
        tip_shown,
        f"wid={tip_m.group(1) if tip_m else 'none'} qmp=({tip_x:.1f},{tip_y:.1f}) "
        f"frame={tip_m.group(2,3,4,5) if tip_m else 'none'}",
    )
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_TIP"), "B_main")
    click_and_settle(tip_x, tip_y, wait_s=0.4)
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_TIP"), "B_main")
    record(
        "tooltip_click_passes_to_B_main",
        tip_shown and b_after == b_before + 1,
        f"click({tip_x:.1f},{tip_y:.1f}) -> B_main={b_after - b_before}",
    )
    run_capture("touch /tmp/p_b_tip_hide.cmd; sleep 0.25", "HIDE_TIP")

    # Explicit ignoresMouseEvents window A_ghost (floating level, AppKit
    # 640,250,180,100 => SkyLight x[640,820) y[450,550)) over B_main.
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_a_clickthrough --log /tmp/p_ct.log >/dev/null 2>&1 & echo $! > /tmp/p_ct.pid",
        "START_CT",
    )
    ct_txt = wait_for_log("/tmp/p_ct.log", r"READY_CT pid=.*ghost_wid=\d+", "WAIT_CT")
    record(
        "clickthrough_window_ready",
        "READY_CT pid=" in ct_txt,
        ct_txt.strip().splitlines()[-1] if ct_txt.strip() else "empty",
    )
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_CT"), "B_main")
    click_and_settle(700.0, 500.0, wait_s=0.4)
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_CT"), "B_main")
    ct_txt = run_capture("cat /tmp/p_ct.log", "CT_AFTER_CLICK")
    ghost_clicks = count_clicks(ct_txt, "A_ghost")
    record(
        "ignores_mouse_events_click_passes_to_B_main",
        b_after == b_before + 1 and ghost_clicks == 0,
        f"click(700,500) -> B_main={b_after - b_before}, A_ghost={ghost_clicks}",
    )

    # Drag-and-drop through the click-through overlay (dnd_hit_test_locked).
    # Both A_ghost and B_main register drag types; the drag must target B_main.
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode drag_source --x 700 --y 500 --log /tmp/p_drag.log",
        "DRAG_THROUGH",
        timeout_s=20.0,
    )
    time.sleep(0.4)
    ct_txt = run_capture("cat /tmp/p_ct.log", "CT_AFTER_DRAG")
    b_drag_txt = run_capture("cat /tmp/p_b.log", "B_AFTER_DRAG")
    drag_src_txt = run_capture("cat /tmp/p_drag.log", "DRAG_SRC_LOG")
    b_enter = bool(re.search(r"^DRAG target=B_main wid=\d+ event=enter$", b_drag_txt, re.M))
    b_drop = bool(re.search(r"^DRAG target=B_main wid=\d+ event=drop$", b_drag_txt, re.M))
    ghost_drag = bool(re.search(r"^DRAG target=A_ghost\b", ct_txt, re.M))
    src_begin = bool(re.search(r"DRAG_SOURCE begin rc=0 sid=\d+", drag_src_txt))
    record(
        "dnd_clickthrough_routes_to_B_main",
        src_begin and b_enter and b_drop and not ghost_drag,
        f"begin={src_begin}, B_main_enter={b_enter}, B_main_drop={b_drop}, A_ghost_drag={ghost_drag}",
    )
    run_capture("kill -TERM $(cat /tmp/p_ct.pid) 2>/dev/null || true; sleep 0.3", "STOP_CT")

    # 8. Input rect with second app's window (B_main) underneath
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_a_rect --log /tmp/p_rect.log >/dev/null 2>&1 & echo $! > /tmp/p_rect.pid",
        "START_RECT",
    )
    r_txt = wait_for_log("/tmp/p_rect.log", r"READY_RECT pid=.*rect_rc=0", "WAIT_RECT")
    record("input_rect_window_ready", "rect_rc=0" in r_txt, r_txt.strip().splitlines()[-1] if r_txt.strip() else "empty")

    # 8a. Click inside input_rect (300, 380) -> hits A_rect (with full 700x400 frame!), B_main gets 0
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_RIN"), "B_main")
    click_and_settle(300, 380)
    r_txt = run_capture("cat /tmp/p_rect.log", "R_AFTER_IN")
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_RIN"), "B_main")
    r_in_clicks = count_clicks(r_txt, "A_rect")
    r_full_frame = bool(re.search(r"CLICK target=A_rect .*frame=\(200\.0,200\.0,700\.0,400\.0\)", r_txt))
    r_loc_ok = bool(re.search(r"CLICK target=A_rect .*loc=\(100\.0,220\.0\)", r_txt))
    record(
        "input_rect_inside_hits_top_full_frame",
        r_in_clicks == 1 and b_after == b_before and r_full_frame and r_loc_ok,
        f"click(300,380) -> A_rect={r_in_clicks}, B_main={b_after - b_before}, full_frame={r_full_frame}, loc_100_220={r_loc_ok}",
    )

    # 8b. Click in excluded right area (700, 380) -> passes through to B_main underneath!
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_ROUT"), "B_main")
    r_before = count_clicks(r_txt, "A_rect")
    click_and_settle(700, 380)
    r_txt = run_capture("cat /tmp/p_rect.log", "R_AFTER_OUT")
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_ROUT"), "B_main")
    r_after = count_clicks(r_txt, "A_rect")
    record(
        "input_rect_excluded_passes_to_underneath_B",
        b_after == b_before + 1 and r_after == r_before,
        f"click(700,380) -> B_main={b_after - b_before}, A_rect={r_after - r_before}",
    )

    run_capture("kill -TERM $(cat /tmp/p_rect.pid) 2>/dev/null || true; sleep 0.3", "STOP_RECT")

    # 9. Modal input grab hit-test skips an owner window with ignoresMouseEvents
    #    (wm_modal_grab_point_in_owner_locked).  A_ghost is over B_main and away
    #    from A_main/A_popup; clicking it must be an outside click (dismiss+swallow),
    #    not an inside-owner delivery.
    run_capture("rm -f /tmp/p_a.log", "CLEAN_A5")
    run_capture(
        "/usr/local/bin/live_input_grab_rect_probe --mode app_a_grab --flags 0 --log /tmp/p_a.log >/dev/null 2>&1 & echo $! > /tmp/p_a.pid",
        "START_A_GHOST_GRAB",
    )
    a_txt = wait_for_log("/tmp/p_a.log", r"READY_A pid=.*grab_rc=0", "WAIT_A_GHOST_GRAB")
    b_before = count_clicks(run_capture("cat /tmp/p_b.log", "B_PRE_GHOST_GRAB"), "B_main")
    click_and_settle(730.0, 500.0, wait_s=0.45)
    a_txt = wait_for_log("/tmp/p_a.log", r"DISMISSED reason=1", "WAIT_GHOST_DISM", timeout_s=5.0)
    b_after = count_clicks(run_capture("cat /tmp/p_b.log", "B_AFTER_GHOST_GRAB"), "B_main")
    ghost_clicks = count_clicks(a_txt, "A_ghost")
    popup_clicks = count_clicks(a_txt, "A_popup")
    main_clicks = count_clicks(a_txt, "A_main")
    ghost_dism = bool(re.search(r"DISMISSED reason=1 wid=\d+", a_txt))
    record(
        "modal_grab_ignores_clickthrough_owner_window",
        "grab_rc=0" in a_txt and ghost_dism and ghost_clicks == 0 and popup_clicks == 0
        and main_clicks == 0 and b_after == b_before,
        f"click(730,500) on owner A_ghost -> dismissed_r1={ghost_dism}, "
        f"A_ghost={ghost_clicks}, A_popup={popup_clicks}, A_main={main_clicks}, "
        f"B_main={b_after - b_before}",
    )
    run_capture("kill -TERM $(cat /tmp/p_a.pid) 2>/dev/null || true; sleep 0.3", "STOP_A5")

    # Clean teardown of remaining probe processes
    run_capture("kill -TERM $(cat /tmp/p_rect.pid) $(cat /tmp/p_b.pid) 2>/dev/null || true; sleep 0.3", "STOP_ALL")

finally:
    try:
        qmp.quit()
    except Exception:
        pass
    try:
        qmp.close()
    except Exception:
        pass
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    ser.close()
    qerr.close()
    raw = buf.decode("utf-8", "replace").replace("\r", "")
    clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
    with open(clean_path, "w", encoding="utf-8") as cf:
        cf.write(clean)
    with open(checks_path, "w", encoding="utf-8") as lf:
        for ln in checks:
            lf.write(ln + "\n")

fails = sum(1 for c in checks if ": FAIL" in c)
print(f"SUMMARY: PASS={len(checks) - fails} FAIL={fails} FAILS={fails}", flush=True)
sys.exit(0 if fails == 0 and len(checks) >= 12 else 1)
PYEOF

gate_assert_serial_clean "$_out/serial.clean.log"
echo "GATE-OK: SKYLIGHT-input-grab-rect-live arm64 FAILS=0"
