#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""QEMU proof for the laptop USB root-partition image.

Boots the same usb.img twice with a dummy NVMe disk attached, writes a file
through a login shell, powers off cleanly, and checks the file comes back on
the second boot while the NVMe image hash is unchanged.  Also boots the
--ramdisk option and checks the missing-root refusal message.  Prints boot
times (QEMU start to login prompt) for both modes.
"""
import argparse
import hashlib
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time
import zlib

def _eden_qemu():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    script = (
        '. "$1/tools/lib/qemu.sh"; eden_qemu_select amd64 --firmware; '
        'printf "%s\\n%s\\n%s\\n" "$EDEN_QEMU_BIN" "$EDEN_QEMU_FW" "$EDEN_QEMU_FW_VARS"'
    )
    out = subprocess.check_output(
        ["sh", "-c", script, "sh", root], text=True
    ).splitlines()
    return out[0], out[1], out[2] if len(out) > 2 else ""


QEMU_BIN, FW, FW_VARS = _eden_qemu()
if not FW_VARS or not os.path.isfile(FW_VARS):
    raise SystemExit(f"OVMF variable store not found for {FW}; set EDEN_FW_VARS_AMD64")


class Guest:
    def __init__(self, out, usb_img, dummy=None):
        self.out = out
        os.makedirs(out, exist_ok=True)
        self.ser = os.path.join(out, "serial.log")
        self.sersock = os.path.join(out, "serial.sock")
        self.qmp = os.path.join(out, "qmp.sock")
        self.vars = os.path.join(out, "vars.fd")
        for path in (self.ser, self.sersock, self.qmp, self.vars):
            try:
                os.unlink(path)
            except FileNotFoundError:
                pass
        shutil.copyfile(FW_VARS, self.vars)
        cmd = [
            QEMU_BIN, "-machine", "q35", "-cpu", "Skylake-Client",
            "-m", "8G", "-smp", "4", "-display", "none", "-no-reboot",
            "-drive", f"if=pflash,format=raw,readonly=on,file={FW}",
            "-drive", f"if=pflash,format=raw,file={self.vars}",
            "-device", "qemu-xhci,id=xhci",
            "-drive", f"if=none,id=stick,format=raw,file={usb_img}",
            "-device", "usb-storage,bus=xhci.0,drive=stick,bootindex=0",
            "-device", "virtio-rng-pci",
        ]
        if dummy:
            cmd += [
                "-drive", f"if=none,id=nvme0,format=raw,file={dummy}",
                "-device", "nvme,drive=nvme0,serial=eden-internal-dummy,bootindex=9",
            ]
        cmd += [
            "-chardev", f"socket,id=s0,path={self.sersock},server=on,wait=off,logfile={self.ser}",
            "-serial", "chardev:s0",
            "-qmp", f"unix:{self.qmp},server=on,wait=off",
        ]
        self.start = time.monotonic()
        self.qemu_log = open(os.path.join(out, "qemu.log"), "wb")
        self.proc = subprocess.Popen(cmd, stdout=self.qemu_log,
                                     stderr=subprocess.STDOUT,
                                     stdin=subprocess.DEVNULL)
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            if os.path.exists(self.sersock) and os.path.exists(self.qmp):
                break
            if self.proc.poll() is not None:
                raise RuntimeError("qemu exited early: " +
                                   open(os.path.join(out, "qemu.log")).read())
            time.sleep(0.05)
        else:
            raise RuntimeError("qemu sockets did not appear")
        self.sock = None
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            try:
                sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                sock.connect(self.sersock)
                self.sock = sock
                break
            except OSError:
                time.sleep(0.1)
        if not self.sock:
            raise RuntimeError("cannot connect serial socket")
        self._drain_stop = False

        def _drain():
            self.sock.settimeout(0.5)
            while not self._drain_stop:
                try:
                    if not self.sock.recv(65536):
                        break
                except socket.timeout:
                    continue
                except OSError:
                    break

        self._drain_thread = threading.Thread(target=_drain, daemon=True)
        self._drain_thread.start()

    def text(self):
        try:
            with open(self.ser, "rb") as fh:
                return fh.read().decode("utf-8", "replace")
        except FileNotFoundError:
            return ""

    def wait_for(self, needle, timeout=240, since=0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if self.proc.poll() is not None:
                raise RuntimeError(f"qemu exited while waiting for {needle!r}")
            idx = self.text()[since:].find(needle)
            if idx >= 0:
                return time.monotonic()
            time.sleep(0.2)
        raise TimeoutError(f"timed out waiting for {needle!r}; tail:\n{self.text()[-2000:]}")

    def send(self, data):
        self.sock.sendall(data.encode())

    def qmp_quit(self):
        try:
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.connect(self.qmp)
            sock.recv(65536)
            sock.sendall(b'{"execute":"qmp_capabilities"}\n')
            time.sleep(0.1)
            sock.recv(65536)
            sock.sendall(b'{"execute":"quit"}\n')
            time.sleep(0.1)
            sock.close()
        except OSError:
            pass
        try:
            self.proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self._drain_stop = True
        try:
            self.sock.close()
        except OSError:
            pass
        try:
            self.qemu_log.close()
        except OSError:
            pass

    def close(self):
        if self.proc.poll() is None:
            self.qmp_quit()


def boot_script(out, usb_img, dummy, script_lines, done_marker, timeout=300):
    guest = Guest(out, usb_img, dummy)
    try:
        t_login = guest.wait_for("login: ", timeout=timeout)
        dt_login = t_login - guest.start
        guest.send("root\n")
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            text = guest.text()
            if "root@localhost" in text and "# " in text:
                break
            time.sleep(0.2)
        else:
            raise TimeoutError("no shell prompt after login:\n" + guest.text()[-3000:])
        pos = len(guest.text())
        for line in script_lines:
            guest.send(line + "\n")
            time.sleep(0.4)
        t_done = guest.wait_for(done_marker, timeout=90, since=pos)
        dt_done = t_done - guest.start
        # Clean shutdown so HFS+ unmounts and clears its dirty flag.
        guest.send("sync\n")
        time.sleep(1.0)
        guest.send("shutdown -h now\n")
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline and guest.proc.poll() is None:
            time.sleep(0.2)
        time.sleep(0.5)
        text = guest.text()
    finally:
        guest.close()
    return {"login_s": round(dt_login, 2), "done_s": round(dt_done, 2),
            "serial": text}


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(8 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def mutate_no_root(src, dst):
    shutil.copyfile(src, dst)
    with open(dst, "r+b") as fh:
        fh.seek(1024)
        entries = bytearray(fh.read(16384))
        entries[128:144] = b"\0" * 16
        crc = zlib.crc32(bytes(entries)) & 0xffffffff
        fh.seek(1024)
        fh.write(entries)
        fh.seek(512)
        hdr = bytearray(fh.read(512))
        struct.pack_into("<I", hdr, 88, crc)
        struct.pack_into("<I", hdr, 16, 0)
        struct.pack_into("<I", hdr, 16, zlib.crc32(bytes(hdr[:92])) & 0xffffffff)
        fh.seek(512)
        fh.write(hdr)
        total = os.path.getsize(dst) // 512
        fh.seek((total - 1 - 32) * 512)
        fh.write(entries)
        fh.seek((total - 1) * 512)
        bhdr = bytearray(fh.read(512))
        struct.pack_into("<I", bhdr, 88, crc)
        struct.pack_into("<I", bhdr, 16, 0)
        struct.pack_into("<I", bhdr, 16, zlib.crc32(bytes(bhdr[:92])) & 0xffffffff)
        fh.seek((total - 1) * 512)
        fh.write(bhdr)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--part-img", required=True)
    ap.add_argument("--ram-img", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--evidence", required=True)
    args = ap.parse_args()
    os.makedirs(args.work, exist_ok=True)
    os.makedirs(args.evidence, exist_ok=True)
    dummy = os.path.join(args.work, "dummy-internal-nvme.img")
    with open(dummy, "wb") as fh:
        for i in range(8192):
            fh.write(bytes([0x5A]) * 4096 + f"INTERNAL-DUMMY-DISK-{i:04d}".encode() +
                     b"\0" * (4096 - 23))
    dummy_before = sha256_file(dummy)
    persist_path = "/etc/rootfs-persist.txt"
    token = "EDEN-ROOTFS-PERSIST-DEADBEEF-20261228"
    b1 = boot_script(os.path.join(args.work, "boot1"), args.part_img, dummy,
                     [f'echo "{token}" > {persist_path}',
                      "sync",
                      "echo ROOT_INFO=$(stat -f '%Hd,%Ld' /) $(df / | tail -1)",
                      "sync",
                      "echo PERSIST-WRITE-DONE-$((40+2))"],
                     "PERSIST-WRITE-DONE-42")
    b2 = boot_script(os.path.join(args.work, "boot2"), args.part_img, dummy,
                     [f"cat {persist_path}",
                      "echo PERSIST-READ-DONE-$((40+2))"],
                     "PERSIST-READ-DONE-42")
    dummy_after = sha256_file(dummy)
    idx = b2["serial"].find(f"cat {persist_path}")
    persist_ok = idx >= 0 and token in b2["serial"][idx:]
    part_timing = boot_script(os.path.join(args.work, "timing-part"), args.part_img,
                              dummy, ["echo PAR-TIME-DONE-$((40+2))"],
                              "PAR-TIME-DONE-42")
    ram_timing = boot_script(os.path.join(args.work, "timing-ram"), args.ram_img,
                             None, ["echo RAM-TIME-DONE-$((40+2))"],
                             "RAM-TIME-DONE-42")
    bad_img = os.path.join(args.work, "usb-no-root.img")
    mutate_no_root(args.part_img, bad_img)
    bad = Guest(os.path.join(args.work, "missing-root"), bad_img, dummy)
    try:
        t_bad = bad.wait_for("refusing to fall back", timeout=120)
        bad_text = bad.text()
    finally:
        bad.close()
    try:
        os.unlink(bad_img)
    except OSError:
        pass
    result = {
        "dummy_sha256_before": dummy_before,
        "dummy_sha256_after": dummy_after,
        "dummy_unchanged": dummy_before == dummy_after,
        "persist_token": token,
        "persist_ok": persist_ok,
        "partition_boot_login_s": part_timing["login_s"],
        "partition_boot_done_s": part_timing["done_s"],
        "ramdisk_boot_login_s": ram_timing["login_s"],
        "ramdisk_boot_done_s": ram_timing["done_s"],
        "missing_root_refusal_s": round(t_bad - bad.start, 2),
        "missing_root_message": "refusing to fall back" in bad_text,
        "missing_root_no_kernel_boot": "Darwin Kernel Version" not in bad_text,
        "ramdisk_root_md0": "BSD root: md0" in ram_timing["serial"],
        "partition_root_disk": "BSD root: disk" in b1["serial"] and
                               "RAVYNROOT@2" in b1["serial"],
    }
    with open(os.path.join(args.evidence, "rootfs-usb-proof.json"), "w") as fh:
        json.dump(result, fh, indent=2)
    for name, content in [
        ("boot1-serial.log", b1["serial"]),
        ("boot2-serial.log", b2["serial"]),
        ("timing-part-serial.log", part_timing["serial"]),
        ("timing-ram-serial.log", ram_timing["serial"]),
        ("missing-root-serial.log", bad_text),
    ]:
        with open(os.path.join(args.evidence, name), "w") as fh:
            fh.write(content)
    print(json.dumps(result, indent=2))
    ok = (result["dummy_unchanged"] and result["persist_ok"] and
          result["missing_root_message"] and result["missing_root_no_kernel_boot"] and
          result["ramdisk_root_md0"] and result["partition_root_disk"])
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
