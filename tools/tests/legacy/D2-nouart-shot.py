#!/usr/bin/env python3
"""D2: boot a laptop USB stick with no UART and dump the framebuffer *after*
the guest has booted, through QEMU's HMP monitor.

xnu-boot.sh's --screendump with no marker fires on the first watcher tick
(about 1 s in), which captures OVMF's "Guest has not initialized the display"
banner rather than the booted GUI.  This helper connects once, late, so the
image proves the guest got all the way to the graphical console.

Usage: D2-nouart-shot.py OUTDIR SHOT.ppm [SECONDS]
OUTDIR must contain usb.img and vars.fd (built with --laptop --image-only).
"""
from __future__ import annotations

import os
import re
import signal
import socket
import subprocess
import sys
import time
from pathlib import Path

def _eden_qemu():
    root = Path(__file__).resolve().parents[3]
    script = (
        '. "$1/tools/lib/qemu.sh"; eden_qemu_select amd64 --firmware; '
        'printf "%s\\n%s\\n%s\\n" "$EDEN_QEMU_BIN" "$EDEN_QEMU_FW" "$EDEN_QEMU_FW_VARS"'
    )
    out = subprocess.check_output(
        ["sh", "-c", script, "sh", str(root)], text=True
    ).splitlines()
    return out[0], out[1], out[2] if len(out) > 2 else ""


QEMU_BIN, FW, _FW_VARS = _eden_qemu()
OUT, SHOT = sys.argv[1:3]
SECS = int(sys.argv[3]) if len(sys.argv) > 3 else 90
mon = os.path.join(OUT, "d2-shot.sock")
try:
    os.unlink(mon)
except FileNotFoundError:
    pass

args = [
    QEMU_BIN, "-machine", "q35", "-cpu", "Skylake-Client",
    "-m", "2G", "-smp", "4", "-display", "none", "-no-reboot", "-no-shutdown",
    "-drive", f"if=pflash,format=raw,readonly=on,file={FW}",
    "-drive", f"if=pflash,format=raw,file={os.path.join(OUT, 'vars.fd')}",
    "-device", "qemu-xhci,id=xhci",
    "-drive", f"if=none,id=stick,format=raw,file={os.path.join(OUT, 'usb.img')}",
    "-device", "usb-storage,bus=xhci.0,drive=stick,bootindex=0",
    "-device", "virtio-rng-pci", "-serial", "none",
    "-monitor", f"unix:{mon},server=on,wait=off",
]
with open(os.path.join(OUT, "d2-shot-qemu.log"), "wb") as log:
    p = subprocess.Popen(args, stdout=log, stderr=subprocess.STDOUT)
    try:
        time.sleep(SECS)
        s = None
        for _ in range(100):
            try:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.connect(mon)
                break
            except OSError:
                time.sleep(0.2)
        if s is None:
            raise RuntimeError("no QEMU monitor on " + mon)
        s.settimeout(1.0)

        def hmp(command, settle=0.5):
            # Consume the initial prompt before the first command: QEMU echoes
            # each typed character, and parsing that echo would misread hex.
            s.sendall((command + "\n").encode())
            time.sleep(settle)
            buf = b""
            while not buf.rstrip().endswith(b"(qemu)"):
                try:
                    chunk = s.recv(65536)
                except socket.timeout:
                    break
                if not chunk:
                    break
                buf += chunk
            return buf.decode("utf-8", "replace")

        def xp(addr, fmt, count):
            reply = hmp("xp/%d%s 0x%x" % (count, fmt, addr))
            if fmt == "gx":
                m = re.search(r"^%08x:\s+0x([0-9a-fA-F]+)" % addr, reply, re.M)
                return int(m.group(1), 16) if m else None
            out = bytearray()
            for line in reply.splitlines():
                m = re.match(r"^[0-9a-f]+:\s+((?:0x[0-9a-fA-F]{2}\s*)+)", line)
                if m:
                    out += bytes(int(x, 16) for x in
                                 re.findall(r"0x([0-9a-fA-F]{2})", m.group(1)))
            return bytes(out)

        # The loader publishes its boot_args physical address at 0x6000.
        # CommandLine is at boot_args+8 (see tools/bootloader/uefi_stub.c).
        ba_phys = xp(0x6000, "gx", 1)
        if not ba_phys or not (0x100000 < ba_phys < 0x3C000000):
            raise RuntimeError("implausible boot_args address 0x%x" % (ba_phys or 0))
        raw = xp(ba_phys + 8, "bx", 96)
        cmdline = raw.split(b"\x00", 1)[0].decode("ascii", "replace")
        print(f"D2-CMDLINE={cmdline}")

        s.sendall(f"screendump {os.path.abspath(SHOT)}\n".encode())
        time.sleep(2)  # QEMU writes the PPM asynchronously
        s.close()
        for _ in range(50):
            if os.path.exists(SHOT) and os.path.getsize(SHOT) > 0:
                break
            time.sleep(0.1)
        if not os.path.exists(SHOT) or os.path.getsize(SHOT) == 0:
            raise RuntimeError("screendump produced no PPM")
        print(f"D2: screendump {SHOT} ({os.path.getsize(SHOT)} bytes)")
    finally:
        p.send_signal(signal.SIGTERM)
        try:
            p.wait(timeout=10)
        except subprocess.TimeoutExpired:
            p.kill()
