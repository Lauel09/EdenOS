#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Real-pointer arm64 HVF desktop driver for P1-LIVE-82 (Dock reopen event).

Launches Atlas, Hex Fiend, and Alacritty via real HID Dock clicks, closes each
window with Cmd+W, clicks its Dock icon again, and reports CHECK lines:
  - <app>_reopen_window_count
  - <app>_pid_count
  - <app>_click_latency_ms
Also verifies that a surviving helper process whose name starts with an app's
name (e.g. "Atlas Helper") does not block launching the real application, runs
the stock-SDK NSApplication reopen probe on EdenOS, and confirms zero zombies.
"""

import argparse
import os
import re
import select
import subprocess
import sys
import time


SW, SH = 2560.0, 1600.0


def main():
    ap = argparse.ArgumentParser(description="EdenOS arm64 HVF Dock reopen driver")
    ap.add_argument("--out", required=True, help="Gate arch output directory")
    ap.add_argument("--qemu", required=True, help="Path to qemu-system-aarch64")
    ap.add_argument("--edk2", required=True, help="Path to edk2-aarch64-code.fd")
    ap.add_argument("--root", required=True, help="EdenOS repository root")
    args = ap.parse_args()

    out = args.out
    sys.path.insert(0, os.path.join(args.root, "tools", "tests", "desktop-e2e"))
    from qmp_driver import QMPDriver

    esp = os.path.join(out, "gate.esp.img")
    hfs = os.path.join(out, "gate.hfs.img")
    qmp_prefix = os.path.join(out, "qmp")
    for suf in (".in", ".out"):
        pf = qmp_prefix + suf
        if os.path.exists(pf):
            os.unlink(pf)
        os.mkfifo(pf)

    argv = [
        args.qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", args.edk2,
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
    proc = subprocess.Popen(
        argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qerr, bufsize=0
    )
    with open(os.path.join(out, "qemu.pid"), "w") as pf_out:
        pf_out.write(str(proc.pid))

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
        send_cmd(f"printf '===%s_B===\\n' {tag}; {cmd}; printf '\\n===%s_E===\\n' {tag}")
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
                r"tile\[\d+\]=(.+?)\s+cx=(\d+)\s+cy=(\d+)\s+running=(\d+)\s+min=(\d+)\s+"
                r"badge=.*?\s+pinned=(\d+)\s+scale=[0-9.]+\s+icon_src=\d+\s+"
                r"pid=(\d+)\s+wid=(\d+)\s+wids=(\d+)",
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
        return (
            False,
            (last_info[0] if last_info else SW),
            (last_info[1] if last_info else SH),
            (last_info[2] if last_info else None),
        )

    def park_pointer_and_read_dock(tag, wait_no_transient=False):
        """Move pointer out of Dock hover band so magnification resets, then read dock.ready."""
        qmp.move_abs(SW / 2.0, SH / 4.0, sw=SW, sh=SH)
        time.sleep(0.15)
        dw, dh, tiles, txt = read_dock_ready(tag)
        if wait_no_transient:
            for i in range(15):
                transient = [
                    name for name, info in tiles.items()
                    if info.get("pinned", 1) == 0 and info.get("min", 0) == 0
                ]
                if not transient:
                    break
                time.sleep(0.3)
                dw, dh, tiles, txt = read_dock_ready(f"{tag}_SETTLE_{i}")
        return dw, dh, tiles, txt

    def test_surviving_helper_does_not_block_launch():
        """Spawn a helper whose name prefixes 'Atlas' and verify Dock still launches Atlas."""
        # Ensure Atlas is not running first and any transient probe tile has cleared
        existing = get_app_pids(("Atlas", "Filer"), "HELPER_PRE")
        if existing:
            run_and_capture(
                f"kill -TERM {' '.join(str(p) for p in existing)} 2>/dev/null || true",
                "HELPER_PREKILL",
            )
            time.sleep(0.6)

        hpid_txt = run_and_capture(
            'if [ -x /usr/local/bin/dock_untitled_helper ]; then '
            'cp /usr/local/bin/dock_untitled_helper "/tmp/Atlas Helper"; '
            'else cp /bin/sleep "/tmp/Atlas Helper"; fi '
            '&& chmod +x "/tmp/Atlas Helper" '
            '&& "/tmp/Atlas Helper" 120 >/dev/null 2>&1 & echo $!',
            "HELPER_SPAWN",
        ).strip()
        helper_pid = int(hpid_txt.splitlines()[-1]) if hpid_txt and hpid_txt.splitlines()[-1].isdigit() else 0
        time.sleep(0.8)

        # Re-read dock.ready AFTER helper spawn with pointer parked
        dw, dh, tiles, _ = park_pointer_and_read_dock("HELPER_RDY1", wait_no_transient=False)
        info = tiles.get("Atlas")
        if not info:
            live_check("helper_exact_path_launch", False, "Atlas tile missing in dock.ready")
            return
        pre_tile_pid = info["pid"]
        pre_tile_wid = info["wid"]

        log_off = dock_log_len("HELPER_LOGOFF")
        qmp.click(info["cx"], info["cy"], sw=dw, sh=dh)
        ok_open, dw, dh, info_after = wait_for_window("Atlas", True, timeout_s=10.0, tag_prefix="HELPER_OPEN")
        atlas_pids = get_app_pids(("Atlas", "Filer"), "HELPER_PIDS")
        dlog = dock_log_since(log_off, "HELPER_DLOG").strip()

        tile_pid = info_after["pid"] if info_after else 0
        win_cnt = info_after["wids"] if info_after else 0
        not_blocked = (
            helper_pid > 1
            and pre_tile_pid != helper_pid
            and ok_open
            and win_cnt >= 1
            and len(atlas_pids) == 1
            and atlas_pids[0] != helper_pid
            and tile_pid != helper_pid
            and "skipped relaunch" not in dlog
        )
        live_check(
            "helper_exact_path_launch",
            not_blocked,
            f"helper_pid={helper_pid} pre_tile_pid={pre_tile_pid} pre_tile_wid={pre_tile_wid} "
            f"atlas_pids={atlas_pids} tile_pid={tile_pid} "
            f"reopen_window_count={win_cnt} ok_open={ok_open} "
            f"click=({info['cx']},{info['cy']})",
        )

        # Clean up helper and Atlas before main reopen loop
        qmp.cmd_q()
        time.sleep(0.6)
        rem = get_app_pids(("Atlas", "Filer"), "HELPER_CLEAN")
        kill_list = [p for p in rem] + ([helper_pid] if helper_pid > 1 else [])
        if kill_list:
            run_and_capture(
                f"kill -TERM {' '.join(str(p) for p in kill_list)} 2>/dev/null || true",
                "HELPER_KILL",
            )
        run_and_capture('rm -f "/tmp/Atlas Helper" 2>/dev/null || true', "HELPER_RM")
        time.sleep(0.6)

    def exercise_app_reopen(tag_id, tile_name, proc_pattern, do_fast_repeat=True, strict_same_pid=True):
        dw, dh, tiles, _ = park_pointer_and_read_dock(f"{tag_id}_RDY0", wait_no_transient=True)
        info = tiles.get(tile_name)
        if not info:
            live_check(f"{tag_id}_reopen_window_count", False, f"tile={tile_name} missing")
            live_check(f"{tag_id}_pid_count", False, f"tile={tile_name} missing")
            live_check(f"{tag_id}_click_latency_ms", False, f"tile={tile_name} missing")
            if do_fast_repeat:
                live_check(f"{tag_id}_fast_close_click_repeat", False, f"tile={tile_name} missing")
            return

        pids0 = get_app_pids(proc_pattern, f"{tag_id}_PID0")
        if not pids0:
            qmp.click(info["cx"], info["cy"], sw=dw, sh=dh)
        ok_open, dw, dh, info = wait_for_window(tile_name, True, timeout_s=10.0, tag_prefix=f"{tag_id}_OPEN")
        pids_open = get_app_pids(proc_pattern, f"{tag_id}_PID1")
        live_check(
            f"{tag_id}_launch_visible",
            ok_open and len(pids_open) == 1,
            f"ok_open={ok_open} pids={pids_open} info={info}",
        )
        if not (ok_open and len(pids_open) == 1):
            live_check(f"{tag_id}_reopen_window_count", False, "reopen_window_count=0 launch failed")
            live_check(f"{tag_id}_pid_count", False, f"pid_count={len(pids_open)}")
            live_check(f"{tag_id}_click_latency_ms", False, "click_latency_ms=-1")
            if do_fast_repeat:
                live_check(f"{tag_id}_fast_close_click_repeat", False, "launch failed")
            return
        orig_pid = pids_open[0]

        # Close window via real HID Cmd+W
        qmp.chord(["cmd"], "w")
        ok_closed, dw, dh, info = wait_for_window(tile_name, False, timeout_s=6.0, tag_prefix=f"{tag_id}_CLOSE")
        pids_closed = get_app_pids(proc_pattern, f"{tag_id}_PID2")
        if not ok_closed:
            live_check(f"{tag_id}_reopen_window_count", False, f"window did not close info={info}")
            live_check(f"{tag_id}_pid_count", False, f"pid_count={len(pids_closed)}")
            live_check(f"{tag_id}_click_latency_ms", False, "click_latency_ms=-1")
            if do_fast_repeat:
                live_check(f"{tag_id}_fast_close_click_repeat", False, "window did not close")
            return

        exited_on_close = (len(pids_closed) == 0 and not strict_same_pid)
        if not exited_on_close:
            live_check(
                f"{tag_id}_alive_without_window",
                pids_closed == [orig_pid],
                f"orig_pid={orig_pid} pids_closed={pids_closed}",
            )

        # Park pointer and re-read tile coordinates before clicking real Dock icon
        dw, dh, tiles_re, _ = park_pointer_and_read_dock(f"{tag_id}_RDY_RE")
        info = tiles_re.get(tile_name) or info
        log_off = dock_log_len(f"{tag_id}_LOGOFF")
        t_click = time.monotonic()
        qmp.click(info["cx"], info["cy"], sw=dw, sh=dh)
        ok_reopen, dw, dh, info_re = wait_for_window(tile_name, True, timeout_s=8.0, tag_prefix=f"{tag_id}_REOPEN")
        latency_ms = int((time.monotonic() - t_click) * 1000)
        pids_after = get_app_pids(proc_pattern, f"{tag_id}_PID3")
        dlog = dock_log_since(log_off, f"{tag_id}_DLOG").strip()

        win_count = (info_re["wids"] if (ok_reopen and info_re) else 0)
        if ok_reopen and win_count == 0 and info_re and info_re["wid"] != 0:
            win_count = 1
        no_skip = ("skipped relaunch" not in dlog)
        has_activated = ("activated=1" in dlog) or exited_on_close

        live_check(
            f"{tag_id}_reopen_window_count",
            ok_reopen and win_count >= 1 and no_skip and has_activated,
            f"reopen_window_count={win_count} ok_reopen={ok_reopen} "
            f"has_activated={has_activated} no_skip={no_skip} dlog={dlog!r}",
        )

        pid_ok = (len(pids_after) == 1) and (exited_on_close or pids_after == [orig_pid])
        live_check(
            f"{tag_id}_pid_count",
            pid_ok,
            f"pid_count={len(pids_after)} orig_pid={orig_pid} pids_after={pids_after} "
            f"mode={'exited_on_close_relaunched' if exited_on_close else 'reopened_same_pid'}",
        )
        live_check(
            f"{tag_id}_click_latency_ms",
            ok_reopen and 0 <= latency_ms < 8000,
            f"click_latency_ms={latency_ms}",
        )

        if do_fast_repeat:
            if pid_ok and ok_reopen:
                dw, dh, tiles_fast, _ = park_pointer_and_read_dock(f"{tag_id}_RDY_FAST")
                info_fast = tiles_fast.get(tile_name) or info_re or info
                log_off2 = dock_log_len(f"{tag_id}_LOGOFF2")
                qmp.chord(["cmd"], "w")
                time.sleep(0.25)
                qmp.click(info_fast["cx"], info_fast["cy"], sw=dw, sh=dh)
                ok_fast, dw, dh, info_fast_after = wait_for_window(
                    tile_name, True, timeout_s=8.0, tag_prefix=f"{tag_id}_FAST"
                )
                pids_fast = get_app_pids(proc_pattern, f"{tag_id}_PID4")
                dlog2 = dock_log_since(log_off2, f"{tag_id}_DLOG2").strip()
                fast_pid_ok = (len(pids_fast) == 1) and (exited_on_close or pids_fast == [orig_pid])
                fast_win_ok = ok_fast and (
                    info_fast_after is not None and (info_fast_after["wid"] != 0 or info_fast_after["wids"] > 0)
                )
                fast_ok = fast_pid_ok and fast_win_ok and ("skipped relaunch" not in dlog2)
                live_check(
                    f"{tag_id}_fast_close_click_repeat",
                    fast_ok,
                    f"orig_pid={orig_pid} pids_fast={pids_fast} ok_fast={ok_fast} dlog2={dlog2!r}",
                )
            else:
                live_check(
                    f"{tag_id}_fast_close_click_repeat",
                    False,
                    f"reopen_failed pid_ok={pid_ok} ok_reopen={ok_reopen}",
                )

        # Cleanly quit app before next test
        qmp.cmd_q()
        time.sleep(0.6)
        rem = get_app_pids(proc_pattern, f"{tag_id}_CLEAN")
        if rem:
            run_and_capture(
                f"kill -TERM {' '.join(str(p) for p in rem)} 2>/dev/null || true",
                f"{tag_id}_KILL",
            )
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
        qmp.type_text("edenpass")
        time.sleep(0.2)
        qmp.press_return()
        pump_until(r"LOGINWINDOW: desktop session ready", timeout_s=25.0, start_pos=unlock_pos)
        time.sleep(2.0)

        # Part A: Run stock-SDK NSApplication reopen apitest on EdenOS
        pos = len(buf)
        send_cmd(
            "printf '===DOCK_REOPEN_PROBE_%s===\\n' BEGIN; "
            "/usr/local/bin/nsapplication_reopen_probe; "
            "printf 'DOCK_REOPEN_PROBE_RC=%d\\n' $?; "
            "printf '===DOCK_REOPEN_PROBE_%s===\\n' END"
        )
        pump_until(r"(?m)^===DOCK_REOPEN_PROBE_END===\r?$", timeout_s=45.0, start_pos=pos)

        for _ in range(20):
            _, _, tiles, _ = read_dock_ready("WAIT_DOCK")
            if tiles:
                break
            time.sleep(0.4)

        # Part B: Prove exact-path matching with a surviving helper process
        test_surviving_helper_does_not_block_launch()

        # Part C: Exercise Atlas, Hex Fiend, and Alacritty real-pointer reopen + fast-close repeat
        targets = [
            ("atlas", "Atlas", ("Atlas", "Filer"), True, True),
            ("hex_fiend", "Hex Fiend", ("Hex Fiend", "HexFiend"), True, False),
            ("alacritty", "Alacritty", ("alacritty", "Alacritty"), True, False),
        ]
        for tid, tname, ppat, fast_rep, strict_pid in targets:
            exercise_app_reopen(tid, tname, ppat, do_fast_repeat=fast_rep, strict_same_pid=strict_pid)

        # Part D: P2-LIVE-62 -- 5-quit + 5-crash Dock child cycle, 0 zombies after 2 s
        def get_dock_pid(tag):
            out_txt = run_and_capture("ps -axo pid,ppid,stat,comm || true", tag)
            for ln in out_txt.splitlines()[1:]:
                parts = ln.strip().split(None, 3)
                if len(parts) < 4 or not parts[0].isdigit() or "Z" in parts[2]:
                    continue
                comm = parts[3].strip()
                if os.path.basename(comm) == "Dock" or comm == "Dock":
                    return int(parts[0])
            return 0

        def get_app_proc_rows(proc_names, tag):
            out_txt = run_and_capture("ps -axo pid,ppid,stat,comm || true", tag)
            want = {n.lower() for n in proc_names}
            rows = []
            for ln in out_txt.splitlines()[1:]:
                parts = ln.strip().split(None, 3)
                if len(parts) < 4 or not parts[0].isdigit() or not parts[1].isdigit():
                    continue
                comm = parts[3].strip()
                comm_l = comm.lower()
                base = os.path.basename(comm_l)
                if base in want or comm_l in want or any(f"/{w}.app/" in comm_l for w in want):
                    rows.append((int(parts[0]), int(parts[1]), parts[2], comm))
            return rows

        def wait_pid_gone_or_zombie(pid, timeout_s, tag_prefix):
            t0 = time.monotonic()
            idx = 0
            while time.monotonic() - t0 < timeout_s:
                idx += 1
                out_txt = run_and_capture(f"ps -o pid=,stat= -p {pid} 2>/dev/null || true", f"{tag_prefix}_{idx}")
                lines = [ln.strip() for ln in out_txt.splitlines() if ln.strip()]
                if not lines:
                    return "gone"
                parts = lines[0].split()
                if len(parts) >= 2 and "Z" in parts[1]:
                    return "zombie"
                time.sleep(0.2)
            return "alive"

        def launch_dock_child(tile_name, proc_names, tag_prefix):
            # Ensure no stale instance is running before clicking Dock tile
            stale = [r[0] for r in get_app_proc_rows(proc_names, f"{tag_prefix}_PRE") if "Z" not in r[2]]
            if stale:
                run_and_capture(
                    f"kill -TERM {' '.join(str(p) for p in stale)} 2>/dev/null || true",
                    f"{tag_prefix}_PREKILL",
                )
                time.sleep(0.5)
            dw, dh, cur_tiles, _ = park_pointer_and_read_dock(f"{tag_prefix}_RDY", wait_no_transient=False)
            info = cur_tiles.get(tile_name)
            if not info:
                return 0, 0
            qmp.click(info["cx"], info["cy"], sw=dw, sh=dh)
            t0 = time.monotonic()
            idx = 0
            while time.monotonic() - t0 < 10.0:
                idx += 1
                live_rows = [r for r in get_app_proc_rows(proc_names, f"{tag_prefix}_POLL_{idx}") if "Z" not in r[2]]
                if live_rows:
                    return live_rows[0][0], live_rows[0][1]
                time.sleep(0.25)
            return 0, 0

        dock_pid = get_dock_pid("ZOMB_DOCKPID")
        _, _, cur_tiles, _ = park_pointer_and_read_dock("ZOMB_TILES", wait_no_transient=True)
        known_apps = [
            ("Atlas", ("Atlas", "Filer")),
            ("Hex Fiend", ("Hex Fiend", "HexFiend")),
            ("Alacritty", ("alacritty", "Alacritty")),
            ("System Settings", ("System Settings", "SystemSettings")),
            ("Pulse", ("Pulse",)),
            ("Beacon", ("Beacon",)),
        ]
        avail_apps = [a for a in known_apps if a[0] in cur_tiles]
        cycle_apps = []
        if avail_apps:
            for i in range(5):
                cycle_apps.append(avail_apps[i % len(avail_apps)])

        quit_ok = 0
        crash_ok = 0
        dock_child_count = 0
        expected_crash_pids = []

        for i, (tname, ppat) in enumerate(cycle_apps):
            pid, ppid = launch_dock_child(tname, ppat, f"ZQUIT_{i}")
            if pid > 0:
                if dock_pid > 0 and ppid == dock_pid:
                    dock_child_count += 1
                wait_for_window(tname, True, timeout_s=4.0, tag_prefix=f"ZQUIT_WIN_{i}")
                qmp.cmd_q()
                st = wait_pid_gone_or_zombie(pid, 2.5, f"ZQUIT_W1_{i}")
                if st == "alive":
                    run_and_capture(f"kill -TERM {pid} 2>/dev/null || true", f"ZQUIT_TERM_{i}")
                    st = wait_pid_gone_or_zombie(pid, 2.5, f"ZQUIT_W2_{i}")
                if st in ("gone", "zombie"):
                    quit_ok += 1

        for i, (tname, ppat) in enumerate(cycle_apps):
            pid, ppid = launch_dock_child(tname, ppat, f"ZCRASH_{i}")
            if pid > 0:
                if dock_pid > 0 and ppid == dock_pid:
                    dock_child_count += 1
                time.sleep(0.5)
                expected_crash_pids.append(pid)
                run_and_capture(f"kill -SEGV {pid} 2>/dev/null || true", f"ZCRASH_SEGV_{i}")
                st = wait_pid_gone_or_zombie(pid, 2.5, f"ZCRASH_W_{i}")
                if st in ("gone", "zombie"):
                    crash_ok += 1

        with open(os.path.join(out, "expected_crash_pids.txt"), "w") as cpf:
            for cpid in expected_crash_pids:
                cpf.write(f"{cpid}\n")

        # Wait > 2 s after 5 quits + 5 crashes and inspect ps for any zombies
        time.sleep(2.2)
        ps_z = run_and_capture("ps -axo pid,ppid,stat,comm", "PS_ZOMB")
        total_zombies = []
        dock_zombies = []
        for ln in ps_z.splitlines()[1:]:
            parts = ln.strip().split(None, 3)
            if len(parts) >= 4 and "Z" in parts[2]:
                total_zombies.append(ln.strip())
                if dock_pid > 0 and parts[1].isdigit() and int(parts[1]) == dock_pid:
                    dock_zombies.append(ln.strip())

        live_check(
            "dock_child_quit_crash_cycle",
            quit_ok == 5 and crash_ok == 5 and dock_child_count == 10,
            f"quits={quit_ok}/5 crashes={crash_ok}/5 dock_children={dock_child_count}/10 "
            f"dock_pid={dock_pid} apps={[a[0] for a in cycle_apps]}",
        )
        live_check(
            "zero_zombies",
            dock_pid > 0 and len(dock_zombies) == 0 and len(total_zombies) == 0,
            f"dock_pid={dock_pid} dock_zombies={len(dock_zombies)} total_zombies={len(total_zombies)} "
            f"zombies={total_zombies[:5]}",
        )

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


if __name__ == "__main__":
    main()
