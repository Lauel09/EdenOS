#!/usr/bin/env python3
"""D3: boot the laptop USB stick with no UART, leave its black box on the stick.

The loader writes \\ravyn\\loader.log to the ESP before ExitBootServices, so the
host can read the boot trace from usb.img after QEMU is stopped.  No serial
device and no monitor are opened: this is the no-UART case the black box is
for.  The image is written in place (the same file a real stick would be).

Polls the ESP (via tools/image/usbdisk.py read) every second and stops QEMU
as soon as every expected loader.log line from D3-blackbox.host.txt is
present, plus one settle poll.  SECONDS is the hard deadline, not a fixed
sleep.  D3_BLACKBOX_FIXED=1 restores the old fixed sleep.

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

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
WANT = []
want_path = os.environ.get("D3_BLACKBOX_EXPECT",
                           os.path.join(HERE, "D3-blackbox.host.txt"))
try:
    with open(want_path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if line and not line.lstrip().startswith("#"):
                WANT.append(line)
except OSError:
    WANT = []


def loader_log_text() -> str:
    try:
        r = subprocess.run(
            ["python3", os.path.join(ROOT, "tools/image/usbdisk.py"), "read",
             os.path.join(OUT, "usb.img"), "ravyn/loader.log"],
            capture_output=True, text=True, timeout=20)
        return r.stdout if r.returncode == 0 else ""
    except Exception:
        return ""


args = [
    "qemu-system-x86_64", "-machine", "q35", "-cpu", "Skylake-Client",
    "-m", "2G", "-smp", "4", "-display", "none", "-no-reboot", "-no-shutdown",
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
        start = time.time()
        if WANT and not os.environ.get("D3_BLACKBOX_FIXED"):
            settled = None
            while time.time() - start < SECS:
                if p.poll() is not None:
                    print(f"D3: QEMU exited early (rc={p.returncode}) "
                          f"after {time.time() - start:.0f}s")
                    break
                text = loader_log_text()
                if text and all(w in text for w in WANT):
                    if settled is not None and len(text) == settled:
                        print(f"D3: loader.log complete after "
                              f"{time.time() - start:.0f}s (poll)")
                        break
                    settled = len(text)
                else:
                    settled = None
                time.sleep(1)
            else:
                print(f"D3: stopped no-UART boot at {SECS}s deadline "
                      f"(expected loader lines not all seen)")
        else:
            time.sleep(SECS)
            print(f"D3: stopped no-UART boot after {SECS}s")
    finally:
        if p.poll() is None:
            p.send_signal(signal.SIGTERM)
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait(timeout=5)
