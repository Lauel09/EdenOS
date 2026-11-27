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
import signal
import socket
import subprocess
import sys
import time

FW = os.environ.get("QEMU_FW_DIR", "/opt/homebrew/share/qemu")
OUT, SHOT = sys.argv[1:3]
SECS = int(sys.argv[3]) if len(sys.argv) > 3 else 90
mon = os.path.join(OUT, "d2-shot.sock")
try:
    os.unlink(mon)
except FileNotFoundError:
    pass

args = [
    "qemu-system-x86_64", "-machine", "q35", "-cpu", "Skylake-Client",
    "-m", "8G", "-smp", "4", "-display", "none", "-no-reboot", "-no-shutdown",
    "-drive", f"if=pflash,format=raw,readonly=on,file={FW}/edk2-x86_64-code.fd",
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
