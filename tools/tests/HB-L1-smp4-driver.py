#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# HB-L1-smp4-driver.py: Drives qemu-system-aarch64 -smp 4 -m 4G over stdio
# (no Unix socket bind needed), runs HB-L1-smp4-stress, checks 0 panics,
# 0 stuck U-state tasks, and clean fsck_hfs -n.
import os, re, select, subprocess, sys, time

serial_path, qemu_log_path, done_path, duration_s, timeout_s = (
    sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), float(sys.argv[5])
)
qemu_cmd = sys.argv[6:]

t0 = time.monotonic()
deadline = t0 + timeout_s


def log(msg):
    print(f"[{time.monotonic() - t0:6.1f}s] {msg}", flush=True)


ser_fp = open(serial_path, "wb", buffering=0)
qerr_fp = open(qemu_log_path, "wb", buffering=0)
proc = subprocess.Popen(
    qemu_cmd,
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=qerr_fp,
    bufsize=0,
)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()


def pump():
    while True:
        r, _, _ = select.select([proc.stdout], [], [], 0)
        if not r:
            break
        chunk = proc.stdout.read(65536)
        if not chunk:
            break
        buf.extend(chunk)
        ser_fp.write(chunk)


def wait_for(pat, max_s, start_off=0):
    end = min(deadline, time.monotonic() + max_s)
    rx = re.compile(pat, re.MULTILINE)
    panic_rx = re.compile(rb"panic\(|Debugger called|Kernel panic|Sync Exception", re.IGNORECASE)
    while time.monotonic() < end:
        pump()
        data = bytes(buf[start_off:])
        if panic_rx.search(data):
            return None, data, "panic"
        m = rx.search(data)
        if m:
            return m, data, "ok"
        if proc.poll() is not None:
            pump()
            return None, bytes(buf[start_off:]), f"qemu_exit_{proc.returncode}"
        time.sleep(0.15)
    pump()
    return None, bytes(buf[start_off:]), "timeout"


def send_cmd(cmd, sentinel_pat, max_s):
    pump()
    off = len(buf)
    proc.stdin.write((cmd + "\n").encode("utf-8"))
    proc.stdin.flush()
    m, chunk, why = wait_for(sentinel_pat, max_s, off)
    return m, chunk.decode("utf-8", "replace"), why


rc = 2
verdict = "FAIL unknown"
try:
    log("Waiting for login: prompt...")
    m, _, why = wait_for(rb"login:\s*$", 240, 0)
    if not m:
        log(f"HB-SMP4-DRIVER FAIL: never reached login: ({why})")
        verdict = f"FAIL login_{why}"
        raise SystemExit(2)

    log("Reached login:, logging in as root...")
    m, out, why = send_cmd("root", rb"[#$]\s*$", 60)
    if not m:
        m, out, why = send_cmd("", rb"[#$]\s*$", 20)
    if not m:
        log(f"HB-SMP4-DRIVER FAIL: shell prompt after root login ({why})")
        verdict = f"FAIL shell_{why}"
        raise SystemExit(2)

    log("Shell ready; verifying sysctl hw.ncpu / hw.activecpu / hw.memsize...")
    m, out, why = send_cmd(
        "sysctl hw.ncpu hw.activecpu hw.memsize; echo SMP4-SYSCTL-RC=$?",
        rb"SMP4-SYSCTL-RC=\d+",
        30,
    )
    log(out.strip().replace("\r", ""))
    if not m or "hw.ncpu: 4" not in out or "hw.activecpu: 4" not in out:
        log(f"HB-SMP4-DRIVER FAIL: expected 4 active CPUs ({why})")
        verdict = "FAIL ncpu"
        raise SystemExit(2)

    log("Formatting & mounting secondary HFS+ scratch volume (/dev/disk1)...")
    m, out, why = send_cmd(
        "/sbin/newfs_hfs -v SMP4SCRATCH /dev/rdisk1 && mkdir -p /tmp/smp4-mnt && /sbin/mount_hfs /dev/disk1 /tmp/smp4-mnt; echo SMP4-MNT-RC=$?",
        rb"SMP4-MNT-RC=\d+",
        60,
    )
    for ln in out.splitlines():
        s = ln.strip()
        if s:
            log(f"MNT: {s[:200]}")
    if not m or not re.search(r"SMP4-MNT-RC=0\b", out):
        log(f"HB-SMP4-DRIVER FAIL: scratch HFS+ mount failed ({why})")
        verdict = f"FAIL mount_{why}"
        raise SystemExit(2)

    log(f"Running /usr/local/bin/HB-L1-smp4-stress {duration_s} /tmp/smp4-mnt...")
    m, out, why = send_cmd(
        f"/usr/local/bin/HB-L1-smp4-stress {duration_s} /tmp/smp4-mnt; echo SMP4-STRESS-RC=$?",
        rb"SMP4-STRESS-RC=\d+",
        duration_s + 180,
    )
    for ln in out.splitlines():
        s = ln.strip()
        if s:
            log(f"GUEST: {s[:300]}")
    stress_ok = bool(m and "HB-L1-SMP4-STRESS-PASS" in out and re.search(r"SMP4-STRESS-RC=0\b", out))
    if not stress_ok:
        log(f"HB-SMP4-DRIVER FAIL: stress failed (why={why})")
        verdict = f"FAIL stress_{why}"
        raise SystemExit(2)

    log("Checking for stuck U-state tasks via ps...")
    m, out, why = send_cmd(
        "ps -ax -o pid,stat,comm; echo SMP4-PS-RC=$?",
        rb"SMP4-PS-RC=\d+",
        30,
    )
    stuck_tasks = []
    for ln in out.splitlines():
        parts = ln.strip().split(None, 2)
        if len(parts) >= 3 and parts[0].isdigit():
            if "U" in parts[1]:
                stuck_tasks.append(ln.strip())
    log(f"PS check: stuck U-state tasks = {len(stuck_tasks)}")
    for st in stuck_tasks:
        log(f"STUCK: {st}")

    log("Running sync + unmount + fsck_hfs -n /dev/rdisk1...")
    m, out, why = send_cmd(
        "sync; sync; /usr/local/bin/HB-L1-smp4-stress --unmount /tmp/smp4-mnt && /sbin/fsck_hfs -n /dev/rdisk1 2>&1; echo SMP4-FSCK-RC=$?",
        rb"SMP4-FSCK-RC=\d+",
        120,
    )
    for ln in out.splitlines():
        s = ln.strip()
        if s:
            log(f"FSCK: {s[:300]}")
    fsck_ok = bool(m and re.search(r"SMP4-FSCK-RC=0\b", out))

    full_log = bytes(buf)
    has_panic = bool(re.search(rb"panic\(|Debugger called|Kernel panic", full_log, re.IGNORECASE))

    if not has_panic and len(stuck_tasks) == 0 and fsck_ok and stress_ok:
        log("HB-L1-SMP4-GATE PASS (0 panics, 0 stuck U-state tasks, fsck_hfs -n clean)")
        verdict = "PASS"
        rc = 0
    else:
        log(f"HB-L1-SMP4-GATE FAIL panic={has_panic} stuck={len(stuck_tasks)} fsck_ok={fsck_ok}")
        verdict = f"FAIL panic={has_panic} stuck={len(stuck_tasks)} fsck={fsck_ok}"
        rc = 2
except SystemExit as e:
    rc = int(e.code) if isinstance(e.code, int) else 2
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    ser_fp.close()
    qerr_fp.close()
    open(done_path, "w").write(verdict + "\n")

sys.exit(rc)
