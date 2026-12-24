#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-DOCK-reopen-event-gate.sh -- Host macOS oracle + arm64 HVF desktop gate for
# P1-LIVE-82 (Dock reopen event delivery & exact-path process matching).
# Exercises Dock icon click after window close for Atlas, Alacritty, and Hex Fiend.
#
# Usage:
#   sh tools/tests/HB-DOCK-reopen-event-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "DOCK-reopen-event" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/nsapplication_reopen_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
[ -d "$HOST_SDK" ] || gate_die "macOS SDK not found"

mkdir -p "$GATE_OUT"
HOST_BIN="$GATE_OUT/nsapplication_reopen_host"
HOST_OUT="$GATE_OUT/host.probe.out"

gate_info "[host] Compiling macOS oracle apitest"
xcrun clang -isysroot "$HOST_SDK" -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "[host] Running macOS oracle apitest"
"$HOST_BIN" > "$HOST_OUT" 2>&1 || {
    cat "$HOST_OUT" >&2
    gate_die "[host] macOS oracle apitest FAILED (test must pass on macOS first)"
}
cat "$HOST_OUT"
grep -q "^SUMMARY: PASS=[0-9][0-9]* FAIL=0 FAILS=0$" "$HOST_OUT" \
    || gate_die "[host] macOS oracle did not report FAILS=0"
echo "CHECK host_oracle_pass: PASS"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "GATE-OK: DOCK-reopen-event host FAILS=0"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] \
    || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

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

# 1. Cross-compile stock-SDK apitest for arm64
_probe_bin="$_out/nsapplication_reopen_probe"
gate_info "[arm64] Cross-compiling stock-SDK apitest"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

# 2. Build a temporary staging root and boot image
gate_info "[arm64] Staging binaries and building cold boot image"
gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -a "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp -f "$_probe_bin" "$_stage/usr/local/bin/nsapplication_reopen_probe"
chmod +x "$_stage/usr/local/bin/nsapplication_reopen_probe"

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
gate_info "[arm64] Booting QEMU HVF (2560x1600) for P1-LIVE-82 Dock reopen live checks (slot=$BOOTSLOT)"

python3 - "$_out" "$_qbin" "$_edk2" "$GATE_ROOT" << 'PYEOF'
import os, re, select, subprocess, sys, time

out, qbin, edk2, root = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

esp = os.path.join(out, "gate.esp.img")
hfs = os.path.join(out, "gate.hfs.img")
qmp_prefix = os.path.join(out, "qmp")
for suf in (".in", ".out"):
    pf = qmp_prefix + suf
    if os.path.exists(pf):
        os.unlink(pf)
    os.mkfifo(pf)

SW, SH = 2560.0, 1600.0

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=2560,yres=1600",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-chardev", f"pipe,id=qmp0,path={qmp_prefix}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser_path = os.path.join(out, "serial.log")
clean_path = os.path.join(out, "serial.clean.log")
eden_out_path = os.path.join(out, "eden.probe.out")
live_out_path = os.path.join(out, "live.checks.out")

ser = open(ser_path, "wb", buffering=0)
qerr = open(os.path.join(out, "qemu.log"), "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qerr, bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(proc.pid))

qmp = QMPDriver.connect_pipe(qmp_prefix)
buf = bytearray()

def pump_until(pattern, timeout_s=30.0, start_pos=None):
    if start_pos is None:
        start_pos = len(buf)
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout_s:
        if proc.poll() is not None:
            return None
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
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

def run_and_capture(cmd, tag, timeout_s=20.0):
    pos = len(buf)
    send_cmd(f"printf '===%s_B===\n' {tag}; {cmd}; printf '\n===%s_E===\n' {tag}")
    m = pump_until(rf"==={tag}_E===", timeout_s=timeout_s, start_pos=pos)
    if not m:
        return ""
    txt = buf[pos:].decode("utf-8", "replace").replace("\r", "")
    bm = re.search(rf"==={tag}_B===\n(.*?)==={tag}_E===", txt, re.S)
    return bm.group(1) if bm else ""

live_checks = []
def live_check(name, cond, detail=""):
    status = "PASS" if cond else "FAIL"
    line = f"CHECK {name}: {status}"
    if detail:
        line += f" # {detail}"
    live_checks.append(line)
    print(f"  [arm64-live] {line}", flush=True)

def read_dock_ready(tag):
    txt = run_and_capture("cat /tmp/dock.ready 2>/dev/null || true", tag)
    disp_w, disp_h = SW, SH
    hm = re.search(r"disp_w=(\d+)\s+disp_h=(\d+)", txt)
    if hm:
        disp_w, disp_h = float(hm.group(1)), float(hm.group(2))
    tiles = {}
    for ln in txt.splitlines():
        tm = re.match(
            r"tile\[\d+\]=(.+?)\s+cx=(\d+)\s+cy=(\d+)\s+running=(\d+)\s+min=(\d+)\s+badge=.*?\s+pinned=(\d+)\s+scale=[0-9.]+\s+icon_src=\d+\s+pid=(\d+)\s+wid=(\d+)\s+wids=(\d+)",
            ln.strip(),
        )
        if tm:
            tname = tm.group(1)
            tiles[tname] = {
                "name": tname,
                "cx": int(tm.group(2)),
                "cy": int(tm.group(3)),
                "running": int(tm.group(4)),
                "min": int(tm.group(5)),
                "pinned": int(tm.group(6)),
                "pid": int(tm.group(7)),
                "wid": int(tm.group(8)),
                "wids": int(tm.group(9)),
            }
    return disp_w, disp_h, tiles, txt

def get_app_pids(proc_names, tag):
    out_txt = run_and_capture("ps -axo pid,stat,comm || true", tag)
    want = {n.lower() for n in proc_names}
    pids = []
    for ln in out_txt.splitlines():
        parts = ln.strip().split(None, 2)
        if len(parts) < 3 or not parts[0].isdigit() or "Z" in parts[1]:
            continue
        comm = parts[2].strip()
        base = os.path.basename(comm).lower()
        if base in want or comm.lower() in want:
            pids.append(int(parts[0]))
    return sorted(pids)

def dock_log_len(tag):
    out_txt = run_and_capture("wc -c < /tmp/dock.log 2>/dev/null || echo 0", tag).strip()
    return int(out_txt) if out_txt.isdigit() else 0

def dock_log_since(offset, tag):
    return run_and_capture(f"tail -c +{offset + 1} /tmp/dock.log 2>/dev/null || true", tag)

def wait_for_window(tile_name, want_visible, timeout_s=8.0, tag_prefix="WIN"):
    t0 = time.monotonic()
    idx = 0
    last_info = None
    while time.monotonic() - t0 < timeout_s:
        idx += 1
        dw, dh, tiles, _ = read_dock_ready(f"{tag_prefix}_{idx}")
        info = tiles.get(tile_name)
        last_info = (dw, dh, info)
        if info is not None:
            has_win = (info["wid"] != 0 or info["wids"] > 0)
            if has_win == want_visible:
                return True, dw, dh, info
        time.sleep(0.25)
    return False, (last_info[0] if last_info else SW), (last_info[1] if last_info else SH), (last_info[2] if last_info else None)

def exercise_app_reopen(tag_id, tile_name, proc_pattern, do_fast_repeat=False, strict_same_pid=True):
    dw, dh, tiles, raw = read_dock_ready(f"{tag_id}_RDY0")
    info = tiles.get(tile_name)
    if not info:
        live_check(f"{tag_id}_tile_found", False, f"tile={tile_name} missing in dock.ready")
        return

    # Ensure clean start if already running
    pids0 = get_app_pids(proc_pattern, f"{tag_id}_PID0")
    if not pids0:
        qmp.click(info["cx"], info["cy"], sw=dw, sh=dh)
    ok_open, dw, dh, info = wait_for_window(tile_name, True, timeout_s=10.0, tag_prefix=f"{tag_id}_OPEN")
    pids_open = get_app_pids(proc_pattern, f"{tag_id}_PID1")
    live_check(f"{tag_id}_launch_visible", ok_open and len(pids_open) == 1,
               f"ok_open={ok_open} pids={pids_open} info={info}")
    if not (ok_open and len(pids_open) == 1):
        return
    orig_pid = pids_open[0]

    # Close window via Cmd+W (real HID keyboard chord)
    qmp.chord(["cmd"], "w")
    ok_closed, dw, dh, info = wait_for_window(tile_name, False, timeout_s=6.0, tag_prefix=f"{tag_id}_CLOSE")
    pids_closed = get_app_pids(proc_pattern, f"{tag_id}_PID2")

    if not ok_closed:
        live_check(f"{tag_id}_window_closed", False, f"window did not close info={info} pids={pids_closed}")
        return

    if len(pids_closed) == 0 and not strict_same_pid:
        # App intentionally terminates after last window closed; clicking Dock relaunches cleanly
        qmp.click(info["cx"], info["cy"], sw=dw, sh=dh)
        ok_re, dw, dh, info_re = wait_for_window(tile_name, True, timeout_s=8.0, tag_prefix=f"{tag_id}_RELAUNCH")
        pids_re = get_app_pids(proc_pattern, f"{tag_id}_PID_RE")
        live_check(f"{tag_id}_reopen_or_relaunch", ok_re and len(pids_re) == 1,
                   f"mode=exited_on_close_relaunched orig_pid={orig_pid} new_pids={pids_re} info={info_re}")
        return

    live_check(f"{tag_id}_alive_without_window", pids_closed == [orig_pid],
               f"orig_pid={orig_pid} pids_closed={pids_closed}")
    if pids_closed != [orig_pid]:
        return

    # Click real Dock icon via HID pointer
    log_off = dock_log_len(f"{tag_id}_LOGOFF")
    qmp.click(info["cx"], info["cy"], sw=dw, sh=dh)
    ok_reopen, dw, dh, info_re = wait_for_window(tile_name, True, timeout_s=8.0, tag_prefix=f"{tag_id}_REOPEN")
    pids_after = get_app_pids(proc_pattern, f"{tag_id}_PID3")
    dlog = dock_log_since(log_off, f"{tag_id}_DLOG").strip()

    same_pid = (pids_after == [orig_pid])
    no_skip = ("skipped relaunch" not in dlog)
    has_activated = ("activated=1" in dlog)
    live_check(f"{tag_id}_reopen_same_pid_and_window",
               same_pid and ok_reopen and has_activated and no_skip,
               f"orig_pid={orig_pid} pids_after={pids_after} ok_reopen={ok_reopen} "
               f"has_activated={has_activated} no_skip={no_skip} dlog={dlog!r}")

    if do_fast_repeat and same_pid and ok_reopen:
        # Fast close + immediate Dock click repeat
        log_off2 = dock_log_len(f"{tag_id}_LOGOFF2")
        qmp.chord(["cmd"], "w")
        time.sleep(0.25)
        qmp.click(info_re["cx"], info_re["cy"], sw=dw, sh=dh)
        ok_fast, dw, dh, info_fast = wait_for_window(tile_name, True, timeout_s=8.0, tag_prefix=f"{tag_id}_FAST")
        pids_fast = get_app_pids(proc_pattern, f"{tag_id}_PID4")
        dlog2 = dock_log_since(log_off2, f"{tag_id}_DLOG2").strip()
        fast_ok = (pids_fast == [orig_pid] and ok_fast and ("skipped relaunch" not in dlog2))
        live_check(f"{tag_id}_fast_close_click_repeat", fast_ok,
                   f"orig_pid={orig_pid} pids_fast={pids_fast} ok_fast={ok_fast} dlog2={dlog2!r}")

    # Cleanly quit app before next test
    qmp.cmd_q()
    time.sleep(0.6)
    rem = get_app_pids(proc_pattern, f"{tag_id}_CLEAN")
    if rem:
        run_and_capture(f"kill -TERM {' '.join(str(p) for p in rem)} 2>/dev/null || true", f"{tag_id}_KILL")
        time.sleep(0.5)

try:
    if not pump_until(r"login:", timeout_s=120.0, start_pos=0):
        raise RuntimeError("Timed out waiting for login:")
    pos = len(buf)
    send_cmd("root")
    pump_until(r"(root@localhost|~ #|~#|\$ )", timeout_s=15.0, start_pos=pos)
    time.sleep(1.0)

    pump_until(r"LOGINWINDOW: login screen ready", timeout_s=30.0, start_pos=0)
    unlock_pos = len(buf)
    qmp.type_text("eden")
    time.sleep(0.2)
    qmp.press_return()
    pump_until(r"LOGINWINDOW: desktop session ready", timeout_s=25.0, start_pos=unlock_pos)
    time.sleep(2.0)

    # Part A: Run stock-SDK NSApplication reopen apitest on EdenOS
    pos = len(buf)
    send_cmd("printf '===DOCK_REOPEN_PROBE_%s===\n' BEGIN; /usr/local/bin/nsapplication_reopen_probe; printf 'DOCK_REOPEN_PROBE_RC=%d\n' $?; printf '===DOCK_REOPEN_PROBE_%s===\n' END")
    pump_until(r"(?m)^===DOCK_REOPEN_PROBE_END===\r?$", timeout_s=45.0, start_pos=pos)

    # Wait for Dock ready file
    for _ in range(20):
        _, _, tiles, _ = read_dock_ready("WAIT_DOCK")
        if tiles:
            break
        time.sleep(0.4)

    # Part B: Exercise primary target app (with fast close+click repeat) + secondary apps
    targets = [
        ("app1", "Atlas", ("Atlas", "Filer"), True, True),
        ("app2", "Alacritty", ("alacritty", "Alacritty"), False, False),
        ("app3", "Hex Fiend", ("Hex Fiend", "HexFiend"), False, False),
    ]
    for tid, tname, ppat, fast_rep, strict_pid in targets:
        exercise_app_reopen(tid, tname, ppat, do_fast_repeat=fast_rep, strict_same_pid=strict_pid)

    # Verify zero zombie processes left behind by Dock (P2-LIVE-62 guard)
    time.sleep(1.0)
    ps_z = run_and_capture("ps -axo pid,ppid,stat,comm", "PS_ZOMB")
    zombies = [ln.strip() for ln in ps_z.splitlines()[1:] if len(ln.strip().split(None, 3)) >= 4 and "Z" in ln.strip().split(None, 3)[2]]
    live_check("zero_zombies", len(zombies) == 0, f"zombies={zombies[:3]}")

    send_cmd("echo DOCK_REOPEN_ALL_DONE")
    pump_until(r"DOCK_REOPEN_ALL_DONE", timeout_s=10.0, start_pos=len(buf))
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

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

probe_lines = []
capture = False
for line in clean.splitlines():
    if "===DOCK_REOPEN_PROBE_BEGIN===" in line:
        capture = True
        continue
    if "===DOCK_REOPEN_PROBE_END===" in line:
        capture = False
        continue
    if capture and (line.startswith("CHECK ") or line.startswith("SUMMARY: ")):
        probe_lines.append(line)

with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")
for line in probe_lines:
    print(f"  [arm64] {line}")

with open(live_out_path, "w") as f:
    f.write("\n".join(live_checks) + "\n")
PYEOF

gate_assert_serial_clean "$_out/serial.clean.log"
gate_diff_compare "$HOST_OUT" "$_out/eden.probe.out" "arm64"

_live_fails=$(grep -c ": FAIL" "$_out/live.checks.out" 2>/dev/null || true)
[ "$_live_fails" -eq 0 ] || gate_die "[arm64] Live Dock reopen checks FAILED ($_live_fails failures)"

echo "GATE-OK: DOCK-reopen-event arm64 FAILS=0"
