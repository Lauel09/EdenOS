#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Saves what a panicked guest can still tell: the whole serial log and every CPU's backtrace.

The guest is stopped first and left stopped; the caller ends it. The GDB stub is opened only
now, on a unix socket, so it is local and two VMs cannot collide on a port.

Usage: panic_capture.py --serial LOG --qmp SOCK --kernel KERNEL --kexts DIR --out DIR [--log FILE]
Exit: 0 captured, 1 the log holds no panic, 2 panic seen but the backtrace failed.
"""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from qmp_driver import PANIC_PATTERNS, QMPDriver  # noqa: E402

DEBUG_SH = Path(__file__).resolve().parents[2] / "qemu" / "eden-debug.sh"


def macho(data, at=0):
    """(uuid, {segment: (vmaddr, vmsize, fileoff)}) of the 64-bit Mach-O header at this offset."""
    uuid, segments = None, {}
    if data[at:at + 4] != b"\xcf\xfa\xed\xfe":
        return uuid, segments
    off = at + 32
    for _ in range(struct.unpack_from("<I", data, at + 16)[0]):
        cmd, size = struct.unpack_from("<II", data, off)
        if cmd == 0x1B:  # LC_UUID
            uuid = data[off + 8:off + 24]
        elif cmd == 0x19:  # LC_SEGMENT_64
            name = data[off + 8:off + 24].rstrip(b"\0").decode()
            vmaddr, vmsize, fileoff = struct.unpack_from("<QQQ", data, off + 24)
            segments[name] = (vmaddr, vmsize, fileoff)
        off += size
    return uuid, segments


def macho_arch(path):
    """Return 'arm64' or 'x86_64' from the Mach-O header cputype, defaulting to 'arm64'."""
    try:
        hdr = Path(path).read_bytes()[:8]
        if len(hdr) >= 8 and hdr[:4] == b"\xcf\xfa\xed\xfe":
            cputype = struct.unpack_from("<I", hdr, 4)[0]
            if cputype == 0x01000007:
                return "x86_64"
            if cputype == 0x0100000C:
                return "arm64"
    except OSError:
        pass
    return "arm64"


def symbol_frames(trace, kernel, kernelcache, kexts):
    """Names every frame from the booted kernelcache and its kexts. LLDB does not name the kexts
    of a prelinked cache, and names nothing when the sysroot's kernel is not the booted one. The
    cache holds fewer symbols than the kernel file, so its names are only near in that case."""
    cache = kernelcache.read_bytes()
    segments = macho(cache)[1]
    base, text = segments["__TEXT"][0], segments["__PRELINK_TEXT"]
    booted = re.search(r"Kernel UUID: ([0-9A-F-]{36})", trace)
    exact = booted and macho(kernel.read_bytes())[0] == bytes.fromhex(booted[1].replace("-", ""))
    symbols = kernel if exact else kernelcache
    arch = macho_arch(symbols)
    binaries = {}
    for f in kexts.glob("**/Contents/MacOS/*"):
        uuid, own = macho(f.read_bytes())
        if uuid and "__TEXT_EXEC" in own:
            binaries[uuid] = (f, own["__TEXT_EXEC"][0])
    ranges = []  # (start in memory, end, binary, its own start)
    for at in range(text[2], text[2] + text[1], 0x1000):
        uuid, loaded = macho(cache, at)
        if uuid in binaries and "__TEXT_EXEC" in loaded:
            start, size, _ = loaded["__TEXT_EXEC"]
            ranges.append((start, start + size) + binaries[uuid])
    out = [] if exact else [f"{kernel} is not the booted kernel: kernel names below are approximate"]
    for addr in dict.fromkeys(int(m, 16) for m in re.findall(r"frame #\d+: (0x[0-9a-f]{16})", trace)):
        where = (symbols, base, addr)
        for start, end, f, own in ranges:
            if start <= addr < end:
                where = (f, 0, addr - start + own)
        name = subprocess.run(
            ["xcrun", "atos", "-o", str(where[0]), "-arch", arch, "-l", hex(where[1]), hex(where[2])],
            capture_output=True, text=True, timeout=60).stdout.strip()
        out.append(f"{addr:#018x}  {name}")
    return out


def panic_line(log):
    """The first serial line that says the kernel panicked, or None."""
    if not log.exists():
        return None
    for line in log.read_text(errors="replace").splitlines():
        if any(p in line for p in PANIC_PATTERNS):
            return line.strip()
    return None


def wait_quiet(log, quiet=3.0, timeout=30.0):
    """The panic report takes a while to print."""
    end, size, since = time.monotonic() + timeout, -1, time.monotonic()
    while time.monotonic() < end and time.monotonic() - since < quiet:
        if log.stat().st_size != size:
            size, since = log.stat().st_size, time.monotonic()
        time.sleep(0.2)


def main():
    ap = argparse.ArgumentParser()
    for name in ("serial", "qmp", "kernel", "kexts", "out"):
        ap.add_argument(f"--{name}", required=True, type=Path)
    ap.add_argument("--log", type=Path, action="append", default=[], help="also keep this file")
    a = ap.parse_args()

    line = panic_line(a.serial)
    if line is None:
        return 1
    a.out.mkdir(parents=True, exist_ok=True)
    wait_quiet(a.serial)
    trace, sock = a.out / "backtrace.txt", f"{a.qmp}.gdb"
    ok = False
    try:
        q = QMPDriver.connect_unix(a.qmp, timeout=10)
        status = q.execute("query-status")["status"]
        q.execute("stop")
        (a.out / "panic.txt").write_text(f"{line}\nVM status when found: {status}\n")
        q.screendump(a.out / "screen.png")
        q.human_monitor_command(f"gdbserver unix:{sock},server=on,wait=off")
        r = subprocess.run(
            ["sh", str(DEBUG_SH), "attach", "--batch", "--all-cpus", "--socket", sock,
             "--kernel", str(a.kernel), "--kexts", str(a.kexts)],
            capture_output=True, text=True, errors="replace", timeout=180)
        trace.write_text(r.stdout + r.stderr)
        ok = "frame #0" in r.stdout
        q.execute("stop")  # detaching resumed the guest
        q.close()
        named = symbol_frames(r.stdout, a.kernel, a.kernel.with_name("kernelcache"), a.kexts)
        with trace.open("a") as f:
            f.write("\nFrames named from the booted kernel, kexts and kernelcache:\n" + "".join(n + "\n" for n in named))
    except Exception as exc:  # whatever failed, the logs below are still worth keeping
        with trace.open("a") as f:
            f.write(f"\ncapture failed: {type(exc).__name__}: {exc}\n")
    for src in [a.serial] + a.log:
        if src.exists():
            shutil.copy(src, a.out / ("serial.log" if src == a.serial else os.path.basename(src)))
    print(f"PANIC: {line}")
    print(f"PANIC evidence ({'with' if ok else 'WITHOUT'} backtrace): {a.out.resolve()}")
    return 0 if ok else 2


if __name__ == "__main__":
    sys.exit(main())
