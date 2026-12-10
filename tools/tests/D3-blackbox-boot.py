#!/usr/bin/env python3
"""D3: boot the laptop USB stick with no UART, leave its black box on the stick.

The loader writes \\ravyn\\loader.log to the ESP before ExitBootServices, so the
host can read the boot trace from usb.img after QEMU is stopped.  No serial
device and no monitor are opened: this is the no-UART case the black box is
for.  The image is written in place (the same file a real stick would be).

Usage: D3-blackbox-boot.py OUTDIR [SECONDS]
OUTDIR must contain usb.img and vars.fd (built with --laptop --image-only).
"""
from __future__ import annotations

import os
import signal
import subprocess
import sys
import time

FW = os.environ.get("QEMU_FW_DIR", "/opt/homebrew/share/qemu")
OUT = sys.argv[1]
SECS = int(sys.argv[2]) if len(sys.argv) > 2 else 45

args = [
    "qemu-system-x86_64", "-machine", "q35", "-cpu", "Skylake-Client",
    "-m", "8G", "-smp", "4", "-display", "none", "-no-reboot", "-no-shutdown",
    "-drive", f"if=pflash,format=raw,readonly=on,file={FW}/edk2-x86_64-code.fd",
    "-drive", f"if=pflash,format=raw,file={os.path.join(OUT, 'vars.fd')}",
    "-device", "qemu-xhci,id=xhci",
    "-drive", f"if=none,id=stick,format=raw,file={os.path.join(OUT, 'usb.img')}",
    "-device", "usb-storage,bus=xhci.0,drive=stick,bootindex=0",
    "-device", "virtio-rng-pci", "-serial", "none",
]
with open(os.path.join(OUT, "d3-boot-qemu.log"), "wb") as log:
    p = subprocess.Popen(args, stdout=log, stderr=subprocess.STDOUT)
    try:
        time.sleep(SECS)
        print(f"D3: stopped no-UART boot after {SECS}s")
    finally:
        p.send_signal(signal.SIGTERM)
        try:
            p.wait(timeout=15)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait(timeout=10)
