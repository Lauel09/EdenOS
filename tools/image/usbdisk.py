#!/usr/bin/env python3
"""Build and verify a bootable USB stick image for a real x86_64 UEFI laptop.

Layout: protective MBR + GPT with two partitions: a FAT32 EFI System
Partition at 1 MiB, and (by default) a second Apple_HFS partition named
RAVYNROOT holding the bare HFS+ root volume.  The ESP holds what the firmware
and kernel boot from:

    EFI/BOOT/BOOTX64.EFI          ravynOS UEFI loader (removable-media path,
                                  UEFI spec 3.5.1.1)
    System/Library/Kernels/kernel
    System/Library/Extensions/    booter kexts
    boot-args                     extra kernel arguments (no rd=md0 here)

The loader reads the root partition's stable GPT partition UUID and publishes
it as /chosen/boot-uuid; the kernel finds that volume through
AppleFileSystemDriver's boot-uuid-media resource, so the USB stick stays
writable across restarts and is limited only by its own size.

``--ramdisk`` keeps the old boot option: the root volume is copied into the
ESP as ravyn/root.img and loaded into RAM by the loader (boot-args carries
rd=md0, limited to 960 MiB, changes lost on restart).

FAT32 rather than fat.py's FAT16: root.img alone can be over 2 GiB.  The disk
is written sparsely and the ESP is formatted in place (mtools' ``@@offset``
image syntax), so a multi-GiB image never has to fit in Python memory.

    usbdisk.py build --esp-dir out/X/fat --root-img out/X/root.img -o usb.img
        [--loader PATH/BOOTX64.EFI] [--ramdisk]
    usbdisk.py verify usb.img
    usbdisk.py read usb.img ravyn/loader.log

A second, removable data disk (MBR + FAT32, type 0x0C) for the guest to
mount and write a log to is built and read back with:

    usbdisk.py data --mb 64 -o data.img
    usbdisk.py read-data data.img logs/kernel.log

The same file is what QEMU boots (`xnu-boot.sh --laptop`) and what
`dd` writes to a stick: there is one image, never a "test" and a "real" one.

Exit status: 0 = ok, 1 = invalid/failed, 2 = usage error.
"""

from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import uuid
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fat  # noqa: E402  (protective_mbr, gpt_header, gpt_entries, GUIDs)

SECTOR = fat.SECTOR
MIB_SECTORS = (1 << 20) // SECTOR
PART_START = MIB_SECTORS                  # 1 MiB alignment
LABEL = "RAVYNUSB"
ROOT_PART_NAME = "RAVYNROOT"
HFS_TYPE_GUID = uuid.UUID("48465300-0000-11AA-AA11-00306543ECAC")
RAMDISK_REL = "ravyn/root.img"
# uefi_stub.c XNU_BOOT_DATA_MAX_END (960 MiB): XNU's static map covers NKPT*2M.
RAMDISK_MAX_BYTES = 0x3C000000
# MBR data disk: one FAT32 LBA partition (0x0C) at 1 MiB.  IOFDiskPartitionScheme
# maps type 0x0C to DOS_FAT_32, which msdosfs mounts (Info.plist Content Table).
DATA_LABEL = "RAVYNDATA"
DATA_TYPE = 0x0C
DATA_START = MIB_SECTORS


def tree_bytes(path: Path) -> int:
    total = 0
    for dirpath, _dirs, files in os.walk(path):
        for name in files:
            p = Path(dirpath) / name
            if not p.is_symlink():
                total += p.stat().st_size
    return total


def run(cmd: list[str]) -> None:
    env = dict(os.environ, MTOOLS_SKIP_CHECK="1", MTOOLS_NO_VFAT="0")
    r = subprocess.run(cmd, env=env, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"{' '.join(cmd[:3])}... failed: {r.stderr.strip()}")


def gpt_entries_multi(parts: list[tuple[uuid.UUID, uuid.UUID, int, int, str]]) -> bytes:
    entries = bytearray(fat.GPT_ENTRIES * fat.GPT_ENTRY_SIZE)
    for index, (type_guid, part_guid, start, end, name) in enumerate(parts):
        e = bytearray(fat.GPT_ENTRY_SIZE)
        e[0:16] = type_guid.bytes_le
        e[16:32] = part_guid.bytes_le
        struct.pack_into("<Q", e, 32, start)
        struct.pack_into("<Q", e, 40, end)
        struct.pack_into("<Q", e, 48, 0)  # attributes
        encoded = name.encode("utf-16-le")[:72]
        e[56:56 + len(encoded)] = encoded
        entries[index * fat.GPT_ENTRY_SIZE:(index + 1) * fat.GPT_ENTRY_SIZE] = e
    return bytes(entries)


def write_gpt(img: Path, total_sectors: int, part_sectors: int,
              root_sectors: int = 0) -> int:
    last_usable = total_sectors - 1 - fat.GPT_ENTRY_SECTORS - 1
    esp_end = PART_START + part_sectors - 1
    if esp_end > last_usable:
        raise ValueError("partition does not fit in the disk")
    disk_guid = fat.deterministic_guid(f"{LABEL}:disk")
    esp_guid = fat.deterministic_guid(f"{LABEL}:esp")
    parts = [(fat.ESP_TYPE_GUID, esp_guid, PART_START, esp_end, "EFI System Partition")]
    root_start = 0
    if root_sectors:
        root_start = ((esp_end + 1 + MIB_SECTORS - 1) // MIB_SECTORS) * MIB_SECTORS
        root_end = root_start + root_sectors - 1
        if root_end > last_usable:
            raise ValueError("root partition does not fit in the disk")
        root_guid = fat.deterministic_guid(f"{LABEL}:root")
        parts.append((HFS_TYPE_GUID, root_guid, root_start, root_end, ROOT_PART_NAME))
    entries = gpt_entries_multi(parts)
    crc = zlib.crc32(entries) & 0xFFFFFFFF
    backup_entries = total_sectors - 1 - fat.GPT_ENTRY_SECTORS
    with open(img, "r+b") as fh:
        fh.seek(0)
        fh.write(fat.protective_mbr(total_sectors))
        fh.write(fat.gpt_header(1, total_sectors - 1, fat.FIRST_USABLE_LBA,
                                last_usable, disk_guid, 2, crc))
        fh.write(entries)
        fh.seek(backup_entries * SECTOR)
        fh.write(entries)
        fh.write(fat.gpt_header(total_sectors - 1, 1, fat.FIRST_USABLE_LBA,
                                last_usable, disk_guid, backup_entries, crc))
    return root_start


def hfs_slice(root_img: Path, scratch: Path) -> Path:
    """Return a bare HFS+/HFSX volume for /dev/md0.

    XNU roots on md0 as a whole device (IOKitBSDInit.cpp:507-531), so the
    file system must start at byte 0.  hfs.py's default output (shared with
    ordinary boots and their image cache) is a one-partition 0xAF MBR disk:
    copy partition 1 out in that case.  The volume header signature ('H+' or
    'HX' at byte 1024, TN1150) is checked either way."""
    with open(root_img, "rb") as fh:
        head = fh.read(SECTOR)
        fh.seek(1024)
        bare_sig = fh.read(2)
    if bare_sig in (b"H+", b"HX"):
        return root_img
    if head[510:512] != b"\x55\xAA" or head[450] != 0xAF:
        raise ValueError(f"{root_img} is neither a bare HFS+ volume nor an 0xAF MBR disk")
    start, count = struct.unpack_from("<II", head, 454)
    dst = scratch / "root.hfs"
    with open(root_img, "rb") as src, open(dst, "wb") as out:
        src.seek(start * SECTOR + 1024)
        if src.read(2) not in (b"H+", b"HX"):
            raise ValueError(f"{root_img}: partition 1 has no HFS+ volume header")
        src.seek(start * SECTOR)
        left = count * SECTOR
        while left:
            buf = src.read(min(left, 64 << 20))
            if not buf:
                raise ValueError(f"{root_img}: partition 1 runs past end of file")
            out.write(buf)
            left -= len(buf)
    return dst


def cmd_build(a: argparse.Namespace) -> int:
    esp = Path(a.esp_dir)
    out = Path(a.output)
    root_img = hfs_slice(Path(a.root_img), out.parent)
    loader = Path(a.loader) if a.loader else esp / "EFI/BOOT/BOOTX64.EFI"
    if not loader.is_file() or not (esp / "EFI/BOOT").is_dir():
        print(f"usbdisk: no loader at {loader} or no EFI/BOOT in {esp}", file=sys.stderr)
        return 1
    rsize = root_img.stat().st_size
    if a.ramdisk:
        if rsize % 4096:
            print(f"usbdisk: {root_img} size {rsize} is not a multiple of 4096 "
                  "(the loader maps it in whole pages)", file=sys.stderr)
            return 1
        if rsize >= 4 << 30:
            print("usbdisk: root.img is 4 GiB or larger; FAT32 cannot hold it",
                  file=sys.stderr)
            return 1
        if rsize > RAMDISK_MAX_BYTES:
            print(f"usbdisk: {root_img} is {rsize >> 20} MiB, exceeding "
                  f"{RAMDISK_MAX_BYTES >> 20} MiB RAM-disk limit "
                  "(uefi_stub.c XNU_BOOT_DATA_MAX_END)", file=sys.stderr)
            return 1
    else:
        if rsize % SECTOR:
            print(f"usbdisk: {root_img} size {rsize} is not a multiple of {SECTOR} "
                  "(the root partition is a block device)", file=sys.stderr)
            return 1
    payload = tree_bytes(esp) + (rsize if a.ramdisk else 0)
    # FAT tables + cluster slack + headroom for logs written back by the loader.
    part_mib = (payload * 103 // 100 >> 20) + 128 + a.extra_mb
    part_mib = max(part_mib, 64)
    part_sectors = part_mib * MIB_SECTORS
    root_sectors = 0 if a.ramdisk else rsize // SECTOR
    if a.ramdisk:
        total_sectors = PART_START + part_sectors + MIB_SECTORS
    else:
        root_end = (((PART_START + part_sectors + MIB_SECTORS - 1) // MIB_SECTORS)
                    * MIB_SECTORS + root_sectors - 1)
        total_sectors = ((root_end + 1 + MIB_SECTORS + MIB_SECTORS - 1)
                         // MIB_SECTORS * MIB_SECTORS)

    tmp = out.with_name(out.name + ".tmp")
    tmp.unlink(missing_ok=True)
    with open(tmp, "wb") as fh:
        fh.truncate(total_sectors * SECTOR)          # sparse
    try:
        root_start = write_gpt(tmp, total_sectors, part_sectors, root_sectors)
        dev = f"{tmp}@@{PART_START * SECTOR}"
        run(["mformat", "-i", dev, "-F", "-T", str(part_sectors),
             "-h", "64", "-s", "32", "-v", LABEL, "-N", "52564e55", "::"])
        names = sorted(os.listdir(esp))
        run(["mcopy", "-i", dev, "-s", "-Q", "-m"] + [str(esp / n) for n in names] + ["::/"])
        if a.loader:
            run(["mcopy", "-i", dev, "-o", "-Q", str(loader), "::/EFI/BOOT/BOOTX64.EFI"])
        if a.ramdisk:
            run(["mmd", "-i", dev, "::/ravyn"])
            run(["mcopy", "-i", dev, "-Q", str(root_img), "::/" + RAMDISK_REL])
        else:
            with open(root_img, "rb") as src, open(tmp, "r+b") as dst:
                dst.seek(root_start * SECTOR)
                left = rsize
                while left:
                    buf = src.read(min(left, 64 << 20))
                    if not buf:
                        raise ValueError(f"{root_img} ended before its reported size")
                    dst.write(buf)
                    left -= len(buf)
        os.replace(tmp, out)
    finally:
        tmp.unlink(missing_ok=True)
        if root_img != Path(a.root_img):
            root_img.unlink(missing_ok=True)
    mib = total_sectors * SECTOR >> 20
    if a.ramdisk:
        print(f"usbdisk: wrote {out} ({mib} MiB, "
              f"FAT32 ESP {part_mib} MiB at 1 MiB, root.img {rsize >> 20} MiB)")
    else:
        print(f"usbdisk: wrote {out} ({mib} MiB, "
              f"FAT32 ESP {part_mib} MiB at 1 MiB, "
              f"Apple_HFS root partition {rsize >> 20} MiB at LBA {root_start})")
    return 0


def cmd_verify(a: argparse.Namespace) -> int:
    img = Path(a.image)
    errs: list[str] = []
    size = img.stat().st_size
    min_size = (PART_START + 64) * SECTOR
    if size < min_size:
        print(f"usbdisk: FAIL image truncated ({size} bytes < {min_size} minimum)")
        return 1
    if size % SECTOR != 0:
        print(f"usbdisk: FAIL image size {size} is not a multiple of {SECTOR} bytes")
        return 1
    total = size // SECTOR
    with open(img, "rb") as fh:
        mbr = fh.read(SECTOR)
        hdr = fh.read(SECTOR)
        entries = fh.read(fat.GPT_ENTRY_SECTORS * SECTOR)
        fh.seek((total - 1) * SECTOR)
        bhdr = fh.read(SECTOR)
    if mbr[510:512] != b"\x55\xAA" or mbr[450] != 0xEE:
        errs.append("no protective MBR (0xEE)")
    for name, h, lba in (("primary", hdr, 1), ("backup", bhdr, total - 1)):
        if h[0:8] != b"EFI PART":
            errs.append(f"{name} GPT header missing")
            continue
        raw = bytearray(h[:92])
        want = struct.unpack_from("<I", raw, 16)[0]
        raw[16:20] = b"\0\0\0\0"
        if zlib.crc32(bytes(raw)) & 0xFFFFFFFF != want:
            errs.append(f"{name} GPT header CRC mismatch")
        if struct.unpack_from("<Q", h, 24)[0] != lba:
            errs.append(f"{name} GPT header at wrong LBA")
    esp_start = PART_START
    esp_end = 0
    root_start = 0
    root_size = 0
    root_errs = 0
    if hdr[0:8] == b"EFI PART":
        if zlib.crc32(entries) & 0xFFFFFFFF != struct.unpack_from("<I", hdr, 88)[0]:
            errs.append("GPT entry array CRC mismatch")
        if entries[0:16] != fat.ESP_TYPE_GUID.bytes_le:
            errs.append("partition 1 is not an EFI System Partition")
        start = struct.unpack_from("<Q", entries, 32)[0]
        if start != PART_START:
            errs.append(f"ESP starts at LBA {start}, expected {PART_START}")
        esp_start = start
        esp_end = struct.unpack_from("<Q", entries, 40)[0]
        if esp_end < esp_start:
            errs.append("ESP end is before its start")
    dev = f"{img}@@{esp_start * SECTOR}"
    boot_args = ""
    if not errs:
        for rel in ("EFI/BOOT/BOOTX64.EFI", "System/Library/Kernels/kernel"):
            r = subprocess.run(["mdir", "-i", dev, "-b", "::/" + rel],
                               env=dict(os.environ, MTOOLS_SKIP_CHECK="1"),
                               capture_output=True, text=True)
            if r.returncode != 0:
                errs.append(f"ESP lacks {rel}")
        # boot-args is optional: partition-root images may write none at all.
        r = subprocess.run(["mtype", "-i", dev, "::/boot-args"],
                           env=dict(os.environ, MTOOLS_SKIP_CHECK="1"),
                           capture_output=True, text=True)
        if r.returncode == 0:
            boot_args = r.stdout
    ramdisk = "rd=md0" in boot_args.split()
    if not errs:
        if ramdisk:
            for rel in (RAMDISK_REL,):
                r = subprocess.run(["mdir", "-i", dev, "-b", "::/" + rel],
                                   env=dict(os.environ, MTOOLS_SKIP_CHECK="1"),
                                   capture_output=True, text=True)
                if r.returncode != 0:
                    errs.append(f"ESP lacks {rel}")
            r = subprocess.run(["mtype", "-i", dev, "::/" + RAMDISK_REL],
                               env=dict(os.environ, MTOOLS_SKIP_CHECK="1"),
                               capture_output=True)
            rsize = len(r.stdout)
            if r.returncode != 0 or rsize < 2048:
                errs.append("cannot read ravyn/root.img from ESP")
            else:
                if r.stdout[1024:1026] not in (b"H+", b"HX"):
                    errs.append("ravyn/root.img is not a bare HFS+ volume (md0 needs one)")
                if rsize % 4096 != 0:
                    errs.append(f"ravyn/root.img size {rsize} is not 4096-byte aligned")
                if rsize > RAMDISK_MAX_BYTES:
                    errs.append(f"ravyn/root.img is {rsize >> 20} MiB > "
                                f"{RAMDISK_MAX_BYTES >> 20} MiB XNU_BOOT_DATA_MAX_END limit")
            if entries[128:144] != b"\0" * 16:
                errs.append("ramdisk image has an unexpected second GPT partition")
        else:
            ent = entries[128:256]
            if ent[0:16] != HFS_TYPE_GUID.bytes_le:
                errs.append("partition 2 is not an Apple_HFS root partition")
                root_errs += 1
            else:
                guid = ent[16:32]
                esp_guid = entries[16:32]
                if guid == b"\0" * 16:
                    errs.append("root partition has no unique GPT partition UUID")
                elif guid == esp_guid:
                    errs.append("root partition shares the ESP unique GPT partition UUID")
                name_raw = ent[56:128]
                chars = []
                for i in range(0, 72, 2):
                    u = struct.unpack_from("<H", name_raw, i)[0]
                    if not u:
                        break
                    chars.append(chr(u))
                if "".join(chars) != ROOT_PART_NAME:
                    errs.append(f"root partition name is {''.join(chars)!r}, expected {ROOT_PART_NAME!r}")
                root_start = struct.unpack_from("<Q", ent, 32)[0]
                root_end = struct.unpack_from("<Q", ent, 40)[0]
                last_usable = total - 1 - fat.GPT_ENTRY_SECTORS - 1
                if root_end < root_start:
                    errs.append("root partition end is before its start")
                elif root_end > last_usable:
                    errs.append("root partition extends past last usable LBA")
                elif root_start <= esp_end:
                    errs.append("root partition overlaps the ESP")
                else:
                    root_size = (root_end - root_start + 1) * SECTOR
                    with open(img, "rb") as fh:
                        fh.seek(root_start * SECTOR + 1024)
                        sig = fh.read(2)
                    if sig not in (b"H+", b"HX"):
                        errs.append("root partition is not a bare HFS+ volume")
    for e in errs:
        print(f"usbdisk: FAIL {e}")
    if errs:
        return 1
    if ramdisk:
        print(f"usbdisk: OK {img} (GPT, FAT32 ESP at LBA {PART_START}, loader, "
              "kernel, boot-args rd=md0, ravyn/root.img)")
    else:
        print(f"usbdisk: OK {img} (GPT, FAT32 ESP at LBA {PART_START}, loader, "
              f"kernel, Apple_HFS root partition at LBA {root_start}, "
              f"unique partition UUID, no rd=md0)")
    return 0

def cmd_read(a: argparse.Namespace) -> int:
    """Print a file from the ESP on the host (D3 black-box gate)."""
    img = Path(a.image)
    dev = f"{img}@@{PART_START * SECTOR}"
    r = subprocess.run(["mtype", "-i", dev, "::/" + a.path.lstrip("/")],
                       env=dict(os.environ, MTOOLS_SKIP_CHECK="1"),
                       capture_output=True)
    if r.returncode != 0:
        print(f"usbdisk: cannot read {a.path}: {r.stderr.decode('utf-8', 'replace').strip()}",
              file=sys.stderr)
        return 1
    sys.stdout.buffer.write(r.stdout)
    return 0


def write_data_mbr(img: Path, part_sectors: int) -> None:
    """Master boot record with one FAT32 LBA partition at 1 MiB.

    The CHS tuple is the LBA-only sentinel 1023/254/63 used by fat.py and
    hfs.py; x86_64 UEFI and XNU both use the LBA fields."""
    mbr = bytearray(SECTOR)
    e = 446                                  # first partition entry
    mbr[e] = 0                               # not bootable
    mbr[e + 1:e + 4] = b"\xfe\xff\xff"       # CHS start (LBA-only)
    mbr[e + 4] = DATA_TYPE                   # 0x0C = FAT32 LBA
    mbr[e + 5:e + 8] = b"\xfe\xff\xff"       # CHS end (LBA-only)
    struct.pack_into("<II", mbr, e + 8, DATA_START, part_sectors)
    mbr[510:512] = b"\x55\xAA"
    with open(img, "r+b") as fh:
        fh.seek(0)
        fh.write(mbr)


def cmd_data(a: argparse.Namespace) -> int:
    """Build a standalone MBR+FAT32 data disk for the guest to mount."""
    out = Path(a.output)
    part_sectors = a.mb * MIB_SECTORS
    total_sectors = DATA_START + part_sectors + MIB_SECTORS // 2
    tmp = out.with_name(out.name + ".tmp")
    tmp.unlink(missing_ok=True)
    with open(tmp, "wb") as fh:
        fh.truncate(total_sectors * SECTOR)   # sparse
    try:
        write_data_mbr(tmp, part_sectors)
        dev = f"{tmp}@@{DATA_START * SECTOR}"
        run(["mformat", "-i", dev, "-F", "-T", str(part_sectors),
             "-h", "64", "-s", "32", "-v", DATA_LABEL, "-N", "52564e55", "::"])
        for spec in a.file:
            if ":" not in spec:
                raise ValueError(f"data file {spec!r} must be HOST:PATH")
            host, guest = spec.split(":", 1)
            run(["mcopy", "-i", dev, "-Q", host, "::/" + guest.lstrip("/")])
        os.replace(tmp, out)
    finally:
        tmp.unlink(missing_ok=True)
    print(f"usbdisk: wrote data disk {out} ({a.mb} MiB FAT32 at LBA {DATA_START}, "
          f"MBR type 0x{DATA_TYPE:02x})")
    return 0


def cmd_read_data(a: argparse.Namespace) -> int:
    """Print a file from the data disk on the host."""
    img = Path(a.image)
    dev = f"{img}@@{DATA_START * SECTOR}"
    r = subprocess.run(["mtype", "-i", dev, "::/" + a.path.lstrip("/")],
                       env=dict(os.environ, MTOOLS_SKIP_CHECK="1"),
                       capture_output=True)
    if r.returncode != 0:
        print(f"usbdisk: cannot read data {a.path}: "
              f"{r.stderr.decode('utf-8', 'replace').strip()}", file=sys.stderr)
        return 1
    sys.stdout.buffer.write(r.stdout)
    return 0


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--esp-dir", required=True)
    b.add_argument("--root-img", required=True)
    b.add_argument("--loader", help="BOOTX64.EFI to use in place of the ESP dir's")
    b.add_argument("--ramdisk", action="store_true",
                   help="keep the RAM-disk layout (ravyn/root.img in the ESP, rd=md0)")
    b.add_argument("--extra-mb", type=int, default=64,
                   help="free space left on the ESP for logs (default 64)")
    b.add_argument("-o", "--output", required=True)
    v = sub.add_parser("verify")
    v.add_argument("image")
    rd = sub.add_parser("read", help="print a file from the ESP on the host")
    rd.add_argument("image")
    rd.add_argument("path")
    d = sub.add_parser("data", help="build an MBR+FAT32 data disk")
    d.add_argument("--mb", type=int, default=64, help="data partition size in MiB")
    d.add_argument("--file", action="append", default=[], metavar="HOST:PATH",
                   help="copy a host file into the data disk (repeatable)")
    d.add_argument("-o", "--output", required=True)
    rdd = sub.add_parser("read-data", help="print a file from the data disk")
    rdd.add_argument("image")
    rdd.add_argument("path")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "build":
            return cmd_build(a)
        if a.cmd == "read":
            return cmd_read(a)
        if a.cmd == "data":
            return cmd_data(a)
        if a.cmd == "read-data":
            return cmd_read_data(a)
        return cmd_verify(a)
    except (OSError, ValueError, RuntimeError) as exc:
        print(f"usbdisk: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
