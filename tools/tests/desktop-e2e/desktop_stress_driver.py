#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Nightly desktop stress driver and failure-detector harness (P2-LIVE-52).

Reuses qmp_driver.py (QMPDriver, PANIC_PATTERNS, CRASH_PATTERNS) and
panic_capture.py (panic_line + full all-CPU LLDB backtrace capture).

Drives deterministic seeded rounds of pointer sweeps/clicks (abs + rel),
keyboard strokes, Sound/volume popover drags, and window focus/zoom/drag
actions under optional host CPU load while continuously monitoring the guest
serial log for kernel panics, .ips/signal crashes, lost shell processes, or
watchdog silence/hang.

Supports --self-test (host-only, zero QEMU) verifying clean pass plus all 4
EDEN_STRESS_BREAK fault-injected failure modes: panic, crash, lost_shell, hang.
"""

from __future__ import annotations

import argparse
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import List, Optional, Tuple

sys.dont_write_bytecode = True
THIS_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(THIS_DIR))

from panic_capture import panic_line  # noqa: E402
from qmp_driver import CRASH_PATTERNS, PANIC_PATTERNS, QMPDriver  # noqa: E402

PANIC_CAPTURE_PY = THIS_DIR / "panic_capture.py"
LOGICAL_W = 1280
LOGICAL_H = 800
SOUND_ICON = (1084, 13)
SLIDER_X = (1015, 1145)
SLIDER_Y = 104
PARK_POS = (900, 655)

EXTRA_CRASH_MARKERS = ("SIGSEGV", "SIGABRT", "EXC_BAD_ACCESS", "EXC_CRASH")
WATCHDOG_START_RE = re.compile(r"STRESS_WATCHDOG_START\b")
LOST_PROC_RE = re.compile(r"STRESS_LOST_PROC\s+(\S+)")
NEW_CRASH_RE = re.compile(r"STRESS_NEW_CRASH\s+(\d+)")
TICK_RE = re.compile(r"STRESS_TICK\s+")


class HostLoadWorkers:
    """Optional background host CPU load workers, cleanly reaped on exit."""

    def __init__(self, count: int) -> None:
        self.count = max(0, int(count))
        self.procs: List[subprocess.Popen] = []

    def start(self) -> None:
        code = "x = 1\nwhile True:\n x = (x * 1664525 + 1013904223) & 0xffffffff\n"
        for _ in range(self.count):
            proc = subprocess.Popen(
                [sys.executable, "-c", code],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            self.procs.append(proc)

    def stop(self) -> None:
        for proc in self.procs:
            if proc.poll() is None:
                proc.terminate()
        for proc in self.procs:
            try:
                proc.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=2.0)
        self.procs.clear()

    def __enter__(self) -> "HostLoadWorkers":
        self.start()
        return self

    def __exit__(self, *_exc) -> None:
        self.stop()


class SerialStressMonitor:
    """Line-buffered incremental serial-log scanner for panics, crashes, lost procs, and hangs."""

    def __init__(self, serial_path: Path, hang_timeout: float = 45.0) -> None:
        self.serial_path = serial_path
        self.hang_timeout = max(0.05, float(hang_timeout))
        self.offset = 0
        self.watchdog_started = False
        self.ticks_seen = 0
        self.last_tick_time = time.monotonic()

    def _read_new_text(self) -> str:
        if not self.serial_path.exists():
            return ""
        data = self.serial_path.read_bytes()
        if len(data) <= self.offset:
            return ""
        nl = data.rfind(b"\n", self.offset)
        if nl < 0:
            return ""
        chunk = data[self.offset : nl + 1]
        self.offset = nl + 1
        return chunk.decode("utf-8", errors="replace")

    def poll(self, now: Optional[float] = None) -> Optional[Tuple[str, str]]:
        """Return (reason, detail) on first detected failure, or None if healthy."""
        ts = time.monotonic() if now is None else now
        chunk = self._read_new_text()
        if chunk:
            if WATCHDOG_START_RE.search(chunk):
                self.watchdog_started = True
                self.last_tick_time = ts
            if TICK_RE.search(chunk):
                self.ticks_seen += len(TICK_RE.findall(chunk))
                self.last_tick_time = ts

            pline = panic_line(self.serial_path)
            if pline is not None:
                return ("panic", pline)

            m_lost = LOST_PROC_RE.search(chunk)
            if m_lost:
                return ("lost_shell", f"lost required shell process: {m_lost.group(1)}")

            m_crash = NEW_CRASH_RE.search(chunk)
            if m_crash and int(m_crash.group(1)) > 0:
                return ("crash", f"watchdog reported {m_crash.group(1)} new .ips crash report(s)")

            for pat in CRASH_PATTERNS + EXTRA_CRASH_MARKERS:
                if pat in chunk:
                    return ("crash", f"serial matched crash marker: {pat}")
        elif self.serial_path.exists():
            pline = panic_line(self.serial_path)
            if pline is not None:
                return ("panic", pline)

        if ts - self.last_tick_time > self.hang_timeout:
            elapsed = ts - self.last_tick_time
            return ("hang", f"watchdog silent for {elapsed:.2f}s (> {self.hang_timeout:.2f}s)")
        return None


def preserve_evidence(
    reason: str,
    detail: str,
    serial_path: Path,
    driver_log: Path,
    evidence_dir: Path,
    qmp_sock: Optional[Path] = None,
    kernel: Optional[Path] = None,
    kexts: Optional[Path] = None,
) -> Path:
    """Preserve serial.log, driver.log, and panic_capture.py artifacts on failure."""
    evidence_dir.mkdir(parents=True, exist_ok=True)
    if reason == "panic" and qmp_sock and qmp_sock.exists() and kernel and kexts:
        cmd = [
            sys.executable,
            str(PANIC_CAPTURE_PY),
            "--serial",
            str(serial_path),
            "--qmp",
            str(qmp_sock),
            "--kernel",
            str(kernel),
            "--kexts",
            str(kexts),
            "--out",
            str(evidence_dir),
        ]
        # Avoid shutil.SameFileError in panic_capture.py if driver_log is already inside evidence_dir
        if driver_log.exists() and driver_log.resolve().parent != evidence_dir.resolve():
            cmd.extend(["--log", str(driver_log)])
        subprocess.run(cmd, check=False, timeout=240)

    if serial_path.exists():
        dst_serial = evidence_dir / "serial.log"
        if serial_path.resolve() != dst_serial.resolve():
            shutil.copy2(serial_path, dst_serial)
    if driver_log.exists():
        dst_drv = evidence_dir / "driver.log"
        if driver_log.resolve() != dst_drv.resolve():
            shutil.copy2(driver_log, dst_drv)

    if reason == "panic":
        panic_txt = evidence_dir / "panic.txt"
        if not panic_txt.exists():
            line = panic_line(serial_path) or detail
            panic_txt.write_text(f"{line}\n", encoding="utf-8")
        bt_txt = evidence_dir / "backtrace.txt"
        if not bt_txt.exists():
            bt_txt.write_text(
                f"panic_capture skipped (no live QMP/GDB socket): {detail}\n",
                encoding="utf-8",
            )
    return evidence_dir


def move_rel(qmp: QMPDriver, dx: int, dy: int) -> None:
    events = []
    if dx:
        events.append({"type": "rel", "data": {"axis": "x", "value": int(dx)}})
    if dy:
        events.append({"type": "rel", "data": {"axis": "y", "value": int(dy)}})
    if events:
        qmp.send_events(events)


def drive_stress_round(
    qmp: QMPDriver, rng: random.Random, round_idx: int, scale: int, log_fn
) -> None:
    """Execute one deterministic seeded desktop stress round."""
    action = round_idx % 4
    if action == 0:
        # Pointer absolute sweep + relative micro-steps + safe click
        x0 = rng.randint(120, 900)
        y0 = rng.randint(120, 620)
        qmp.move_abs(x0, y0, sw=LOGICAL_W, sh=LOGICAL_H)
        for _ in range(12):
            move_rel(qmp, rng.choice((-3, -1, 1, 3)) * scale, rng.choice((-2, 0, 2)) * scale)
            time.sleep(0.015)
        qmp.click(PARK_POS[0], PARK_POS[1], sw=LOGICAL_W, sh=LOGICAL_H)
        log_fn(f"round={round_idx} action=pointer_sweep start=({x0},{y0})")
    elif action == 1:
        # Keyboard strokes & app-switcher chord
        qmp.cmd_tab()
        time.sleep(0.12)
        qmp.tap_key(rng.choice(["a", "s", "d", "f", "spc", "backspace"]))
        time.sleep(0.08)
        qmp.press_esc()
        log_fn(f"round={round_idx} action=keyboard")
    elif action == 2:
        # Sound popover open + volume slider drag + Esc dismiss
        qmp.click(SOUND_ICON[0], SOUND_ICON[1], sw=LOGICAL_W, sh=LOGICAL_H)
        time.sleep(0.25)
        x_start = rng.randint(SLIDER_X[0], SLIDER_X[0] + 40)
        x_end = rng.randint(SLIDER_X[1] - 40, SLIDER_X[1])
        qmp.drag(x_start, SLIDER_Y, x_end, SLIDER_Y, steps=12, sw=LOGICAL_W, sh=LOGICAL_H)
        time.sleep(0.15)
        qmp.press_esc()
        qmp.move_abs(PARK_POS[0], PARK_POS[1], sw=LOGICAL_W, sh=LOGICAL_H)
        log_fn(f"round={round_idx} action=sound_volume drag=({x_start}->{x_end})")
    else:
        # Window titlebar focus/drag round-trip
        wx, wy = 640, 140
        dx = rng.randint(-60, 60)
        dy = rng.randint(-20, 40)
        qmp.drag(wx, wy, wx + dx, wy + dy, steps=14, sw=LOGICAL_W, sh=LOGICAL_H)
        time.sleep(0.12)
        qmp.drag(wx + dx, wy + dy, wx, wy, steps=14, sw=LOGICAL_W, sh=LOGICAL_H)
        qmp.move_abs(PARK_POS[0], PARK_POS[1], sw=LOGICAL_W, sh=LOGICAL_H)
        log_fn(f"round={round_idx} action=window_drag delta=({dx},{dy})")


def _run_synthetic_case(case_name: str, break_mode: str, base_dir: Path) -> Tuple[int, Optional[str], Path]:
    """Run the real monitor + evidence pipeline against a synthetic serial log."""
    case_dir = base_dir / case_name
    case_dir.mkdir(parents=True, exist_ok=True)
    serial_path = case_dir / "raw_serial.log"
    driver_log = case_dir / "raw_driver.log"
    evidence_dir = case_dir / "evidence"

    serial_path.write_text(
        "STRESS_WATCHDOG_START duration=10 interval_ms=500 hda=active baseline_ips=0\n"
        "STRESS_TICK t=0 alive=5/5 ips=0 hda_ops=48 hda_errs=0\n",
        encoding="utf-8",
    )
    driver_log.write_text(f"synthetic case={case_name} break={break_mode}\n", encoding="utf-8")

    hang_timeout = 0.12 if break_mode == "hang" else 10.0
    monitor = SerialStressMonitor(serial_path, hang_timeout=hang_timeout)
    t0 = time.monotonic()
    res = monitor.poll(now=t0)
    if res is not None:
        return (1, res[0], evidence_dir)

    if break_mode == "panic":
        with serial_path.open("a", encoding="utf-8") as f:
            f.write("panic(cpu 0 caller 0xfffffe0000123456): EdenIntelHDA spinlock timeout\n")
        res = monitor.poll(now=t0 + 0.05)
    elif break_mode == "crash":
        with serial_path.open("a", encoding="utf-8") as f:
            f.write("STRESS_NEW_CRASH 1\nReportCrash: wrote /Library/Logs/DiagnosticReports/Dock.ips\n")
        res = monitor.poll(now=t0 + 0.05)
    elif break_mode == "lost_shell":
        with serial_path.open("a", encoding="utf-8") as f:
            f.write("STRESS_LOST_PROC SkyLightServer\n")
        res = monitor.poll(now=t0 + 0.05)
    elif break_mode == "hang":
        res = monitor.poll(now=t0 + hang_timeout + 0.05)
    else:
        with serial_path.open("a", encoding="utf-8") as f:
            f.write("STRESS_TICK t=1 alive=5/5 ips=0 hda_ops=96 hda_errs=0\n")
        res = monitor.poll(now=t0 + 0.05)

    if res is not None:
        reason, detail = res
        preserve_evidence(reason, detail, serial_path, driver_log, evidence_dir)
        return (1, reason, evidence_dir)
    return (0, None, evidence_dir)


def run_self_test(evidence_root: Optional[Path]) -> int:
    """Host-only self-test: clean pass + panic, crash, lost_shell, hang fault injection."""
    owns_tmp = evidence_root is None
    work_dir = Path(tempfile.mkdtemp(prefix="eden-p2-live52-selftest-")) if owns_tmp else evidence_root
    work_dir.mkdir(parents=True, exist_ok=True)
    fails = 0
    try:
        # Verify host CPU load workers start and stop cleanly
        with HostLoadWorkers(1) as workers:
            time.sleep(0.05)
            alive_ok = len(workers.procs) == 1 and workers.procs[0].poll() is None
        stopped_ok = len(workers.procs) == 0
        if alive_ok and stopped_ok:
            print("CHECK stress-host-load-workers: PASS")
        else:
            print(f"CHECK stress-host-load-workers: FAIL alive={alive_ok} stopped={stopped_ok}")
            fails += 1

        # 1. Clean case must pass (rc=0)
        rc, reason, _ = _run_synthetic_case("clean", "", work_dir)
        if rc == 0 and reason is None:
            print("CHECK stress-selftest-clean: PASS")
        else:
            print(f"CHECK stress-selftest-clean: FAIL rc={rc} reason={reason}")
            fails += 1

        # 2. All 4 broken cases must fail non-zero and preserve evidence
        for mode in ("panic", "crash", "lost_shell", "hang"):
            rc, reason, ev = _run_synthetic_case(f"break_{mode}", mode, work_dir)
            has_serial = (ev / "serial.log").is_file() and (ev / "serial.log").stat().st_size > 0
            has_drv = (ev / "driver.log").is_file() and (ev / "driver.log").stat().st_size > 0
            extra_ok = True
            if mode == "panic":
                has_panic = (ev / "panic.txt").is_file() and (ev / "panic.txt").stat().st_size > 0
                has_bt = (ev / "backtrace.txt").is_file() and (ev / "backtrace.txt").stat().st_size > 0
                extra_ok = has_panic and has_bt
            ok = rc != 0 and reason == mode and has_serial and has_drv and extra_ok
            status = "PASS" if ok else "FAIL"
            print(
                f"CHECK stress-selftest-break-{mode}: {status} "
                f"rc={rc} reason={reason} serial={has_serial} driver={has_drv} extra={extra_ok}"
            )
            if not ok:
                fails += 1

        # 3. Split-chunk line-buffering check (markers split across serial flushes must not be dropped)
        split_serial = work_dir / "split_serial.log"
        split_mon = SerialStressMonitor(split_serial, hang_timeout=10.0)
        t0 = time.monotonic()
        split_serial.write_bytes(b"STRESS_WATCHDOG_")
        r_s0 = split_mon.poll(now=t0)
        with split_serial.open("ab") as f:
            f.write(b"START duration=10\nSTRESS_TI")
        r_s1 = split_mon.poll(now=t0 + 0.01)
        with split_serial.open("ab") as f:
            f.write(b"CK t=0 alive=5/5\nSTRESS_LOST_")
        r_s2 = split_mon.poll(now=t0 + 0.02)
        with split_serial.open("ab") as f:
            f.write(b"PROC Dock\n")
        r_s3 = split_mon.poll(now=t0 + 0.03)
        split_ok = (
            r_s0 is None
            and not (split_mon.watchdog_started and split_mon.ticks_seen == 0 and r_s1 is not None)
            and split_mon.watchdog_started
            and split_mon.ticks_seen == 1
            and r_s2 is None
            and r_s3 is not None
            and r_s3[0] == "lost_shell"
            and "Dock" in r_s3[1]
        )
        print(
            f"CHECK stress-selftest-split-chunk: {'PASS' if split_ok else 'FAIL'} "
            f"started={split_mon.watchdog_started} ticks={split_mon.ticks_seen} r3={r_s3}"
        )
        if not split_ok:
            fails += 1

        # 4. Same-dir driver_log preservation check (must never raise SameFileError)
        same_ev = work_dir / "same_dir_ev"
        same_ev.mkdir(parents=True, exist_ok=True)
        same_drv = same_ev / "driver.log"
        same_drv.write_text("driver log inside evidence dir\n", encoding="utf-8")
        same_ser = work_dir / "same_serial.log"
        same_ser.write_text("panic(cpu 0): synthetic test\n", encoding="utf-8")
        preserve_evidence("panic", "synthetic", same_ser, same_drv, same_ev)
        same_ok = (same_ev / "driver.log").is_file() and (same_ev / "panic.txt").is_file()
        print(f"CHECK stress-selftest-same-dir-log: {'PASS' if same_ok else 'FAIL'}")
        if not same_ok:
            fails += 1
    finally:
        if owns_tmp:
            shutil.rmtree(work_dir, ignore_errors=True)

    print(f"STRESS_DRIVER_SELFTEST={'PASS' if fails == 0 else 'FAIL'} FAILS={fails}")
    return 0 if fails == 0 else 1


def connect_qmp(qmp_spec: str) -> Tuple[QMPDriver, Optional[Path]]:
    if qmp_spec.startswith("pipe:"):
        return QMPDriver.connect_pipe(qmp_spec[len("pipe:") :]), None
    raw = qmp_spec[len("unix:") :] if qmp_spec.startswith("unix:") else qmp_spec
    sock_path = Path(raw)
    return QMPDriver.connect_unix(sock_path, timeout=90.0), sock_path


def run_live(args: argparse.Namespace) -> int:
    breaks = set(filter(None, os.environ.get("EDEN_STRESS_BREAK", "").split(",")))
    evidence_dir = Path(args.evidence_dir)
    evidence_dir.mkdir(parents=True, exist_ok=True)
    # Keep live driver_log outside evidence_dir so panic_capture.py --log never hits SameFileError
    drv_tmp = Path(tempfile.mkdtemp(prefix="eden-p2-live52-drv-"))
    driver_log = drv_tmp / "driver.log"
    serial_path = Path(args.serial)

    def log_fn(msg: str) -> None:
        line = f"[{time.strftime('%H:%M:%S')}] {msg}\n"
        with driver_log.open("a", encoding="utf-8") as f:
            f.write(line)

    qmp, qmp_sock = connect_qmp(args.qmp)
    qmp_closed = False
    monitor = SerialStressMonitor(serial_path, hang_timeout=args.hang_timeout)
    rng = random.Random(args.seed)
    round_idx = 0

    def handle_failure(reason: str, detail: str) -> int:
        nonlocal qmp_closed
        log_fn(f"FAILURE reason={reason} detail={detail}")
        if not qmp_closed:
            qmp.close()
            qmp_closed = True
        preserve_evidence(
            reason,
            detail,
            serial_path,
            driver_log,
            evidence_dir,
            qmp_sock=qmp_sock,
            kernel=Path(args.kernel) if args.kernel else None,
            kexts=Path(args.kexts) if args.kexts else None,
        )
        print(f"CHECK desktop-stress-run: FAIL reason={reason} detail={detail}")
        return 1

    try:
        with HostLoadWorkers(args.host_load_workers):
            log_fn(
                f"start duration={args.duration}s seed={args.seed} "
                f"workers={args.host_load_workers} breaks={sorted(breaks)}"
            )

            # Wait for STRESS_WATCHDOG_START (up to hang_timeout) before driving stress rounds
            start_deadline = time.monotonic() + args.hang_timeout
            while not monitor.watchdog_started and time.monotonic() < start_deadline:
                failure = monitor.poll()
                if failure is not None:
                    return handle_failure(failure[0], failure[1])
                time.sleep(0.25)
            if not monitor.watchdog_started:
                return handle_failure(
                    "hang",
                    f"STRESS_WATCHDOG_START not observed within {args.hang_timeout:.1f}s",
                )

            deadline = time.monotonic() + args.duration
            break_injected = False
            while time.monotonic() < deadline:
                if breaks and not break_injected:
                    # Fault injection flows through the real serial stream + monitor.poll()
                    break_injected = True
                    if "panic" in breaks:
                        with serial_path.open("a", encoding="utf-8") as f:
                            f.write("panic(cpu 0 caller 0x0): EDEN_STRESS_BREAK=panic injected\n")
                    elif "crash" in breaks:
                        with serial_path.open("a", encoding="utf-8") as f:
                            f.write("STRESS_NEW_CRASH 1\n")
                    elif "lost_shell" in breaks:
                        with serial_path.open("a", encoding="utf-8") as f:
                            f.write("STRESS_LOST_PROC SkyLightServer\n")
                    elif "hang" in breaks:
                        monitor.last_tick_time = time.monotonic() - args.hang_timeout - 1.0

                failure = monitor.poll()
                if failure is not None:
                    return handle_failure(failure[0], failure[1])

                drive_stress_round(qmp, rng, round_idx, args.scale, log_fn)
                round_idx += 1
                time.sleep(0.25)

            # Final poll & mandatory watchdog-tick check (even when duration <= hang_timeout)
            failure = monitor.poll()
            if failure is not None:
                return handle_failure(failure[0], failure[1])
            if monitor.ticks_seen <= 0:
                return handle_failure(
                    "hang",
                    f"watchdog produced 0 STRESS_TICK lines over {args.duration}s",
                )
    finally:
        if not qmp_closed:
            qmp.close()
            qmp_closed = True
        shutil.rmtree(drv_tmp, ignore_errors=True)

    if breaks:
        print(f"CHECK desktop-stress-run: FAIL EDEN_STRESS_BREAK set ({sorted(breaks)})")
        return 1

    print(
        f"CHECK desktop-stress-run: PASS rounds={round_idx} ticks={monitor.ticks_seen} "
        f"duration={args.duration}s"
    )
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="EdenOS P2-LIVE-52 desktop stress driver")
    ap.add_argument("--self-test", action="store_true", help="Run host-only detector self-tests")
    ap.add_argument("--qmp", help="QMP endpoint (unix:<path> or pipe:<prefix>)")
    ap.add_argument("--serial", help="Guest serial log file path")
    ap.add_argument("--duration", type=int, default=600, help="Stress duration in seconds")
    ap.add_argument("--seed", type=int, default=52, help="PRNG seed for deterministic rounds")
    ap.add_argument("--scale", type=int, default=2, help="Display backing scale factor (1 or 2)")
    ap.add_argument("--host-load-workers", type=int, default=2, help="Host CPU load workers")
    ap.add_argument("--hang-timeout", type=float, default=45.0, help="Watchdog silence timeout (s)")
    ap.add_argument("--evidence-dir", default="/tmp/eden-p2-live52-evidence", help="Evidence dir")
    ap.add_argument("--kernel", help="Path to booted kernel Mach-O for panic_capture.py")
    ap.add_argument("--kexts", help="Path to kexts directory for panic_capture.py")
    args = ap.parse_args()

    if args.self_test:
        ev = Path(args.evidence_dir) if args.evidence_dir else None
        return run_self_test(ev)
    if not args.qmp or not args.serial:
        ap.error("--qmp and --serial are required unless --self-test is set")
    return run_live(args)


if __name__ == "__main__":
    sys.exit(main())
