#!/usr/bin/env python3
"""Assemble and verify a two-partition MBR disk for real ravynOS boots.

The other writers in this directory make single filesystems: ``fat.py`` emits a
bare FAT16 volume (or a one-partition GPT disk) and ``hfs.py`` emits a bare
HFS+/HFSX volume (or a one-partition 0xAF MBR disk).  A real XNU boot needs
both on the *same* disk: an EFI system partition firmware can load
``EFI/BOOT/BOOTX64.EFI`` from, and an Apple_HFS (0xAF) slice the kernel finds
as its root.  This module packs the two bare volumes into one MBR disk and
verifies the result independently.

It is deliberately pure Python: no root, no mount, no mdconfig/hdiutil, so the
same bytes are produced on macOS and Linux.  Used by ``mkimage.sh --format
real`` and checkable with ``verify.py``-style CLI::

    disk.py build --esp ESP.img --hfs ROOT.img -o out/ravynos.img
    disk.py verify out/ravynos.img

Exit status: 0 = valid, 1 = invalid, 2 = usage error.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import Optional, Sequence

SECTOR = 512
MBR_SIGNATURE = 0xAA55
MBR_ENTRY_OFF = 446
MBR_ENTRY_SIZE = 16
MBR_PART_COUNT = 4

# MBR system ids we accept as a FAT/ESP partition and as the XNU root.
FAT_TYPES = (0x06, 0x0B, 0x0C, 0xEF)
APPLE_HFS_TYPE = 0xAF

# 2048 sectors = 1 MiB, the same alignment hfs.py and fat.py use by default.
DEFAULT_ALIGN_LBA = 2048

# macOS write(2)/read(2) reject single transfers > INT_MAX (2 GiB - 1) with
# EIO/EINVAL (P2-LIVE-32). Stream partition payloads and padding in 16 MiB
# chunks so >2 GiB HFS root images assemble and verify cleanly without large
# single writes or multi-GiB RAM spikes.
CHUNK_BYTES = 16 * 1024 * 1024


class DiskError(Exception):
    """Raised for a malformed disk layout or an invalid argument."""


def _copy_chunked(src_path: Path, dst_fh, chunk_size: int = CHUNK_BYTES) -> int:
    """Stream ``src_path`` into ``dst_fh`` in bounded chunks; return bytes written."""
    if chunk_size <= 0:
        raise DiskError("chunk_size must be positive")
    written = 0
    with open(src_path, "rb") as src_fh:
        while True:
            buf = src_fh.read(chunk_size)
            if not buf:
                break
            dst_fh.write(buf)
            written += len(buf)
    return written


def _write_zeros(dst_fh, nbytes: int, chunk_size: int = CHUNK_BYTES) -> None:
    """Write ``nbytes`` zero bytes to ``dst_fh`` in bounded chunks."""
    if nbytes <= 0:
        return
    if chunk_size <= 0:
        raise DiskError("chunk_size must be positive")
    zero_chunk = b"\x00" * min(nbytes, chunk_size)
    remaining = nbytes
    while remaining > 0:
        step = min(remaining, len(zero_chunk))
        dst_fh.write(zero_chunk if step == len(zero_chunk) else zero_chunk[:step])
        remaining -= step


def _read_exact(src_fh, nbytes: int, chunk_size: int = CHUNK_BYTES) -> bytes:
    """Read exactly ``nbytes`` from ``src_fh`` in bounded chunks."""
    if nbytes == 0:
        return b""
    chunks = []
    remaining = nbytes
    while remaining > 0:
        part = src_fh.read(min(remaining, chunk_size))
        if not part:
            raise DiskError(f"unexpected EOF (wanted {nbytes} bytes, got {nbytes - remaining})")
        chunks.append(part)
        remaining -= len(part)
    return b"".join(chunks)


def _chs_max() -> bytes:
    # LBA-only CHS tuple (1023, 254, 63); matches hfs.build_mbr_sector.
    return bytes((0xFE, 0xFF, 0xFF))


def parse_mbr(data: bytes) -> list[dict]:
    """Return the four MBR partition entries of ``data`` as dicts."""
    if len(data) < SECTOR:
        raise DiskError("image is smaller than one 512-byte sector")
    if struct.unpack_from("<H", data, 510)[0] != MBR_SIGNATURE:
        raise DiskError("missing 0xAA55 MBR signature at offset 510")
    parts = []
    for index in range(MBR_PART_COUNT):
        off = MBR_ENTRY_OFF + index * MBR_ENTRY_SIZE
        bootid, _, systid, _, start, count = struct.unpack_from(
            "<B3sB3sII", data, off)
        parts.append({
            "index": index,
            "bootid": bootid,
            "type": systid,
            "start_lba": start,
            "sectors": count,
            "offset": start * SECTOR,
            "size": count * SECTOR,
        })
    return parts


def build_mbr(partitions: Sequence[dict]) -> bytes:
    """Build a 512-byte MBR from up to four ``{bootid,type,start_lba,sectors}``."""
    if len(partitions) > MBR_PART_COUNT:
        raise DiskError("MBR has only four partition entries")
    mbr = bytearray(SECTOR)
    chs = _chs_max()
    for index, part in enumerate(partitions):
        bootid = int(part.get("bootid", 0))
        systid = int(part["type"])
        start = int(part["start_lba"])
        count = int(part["sectors"])
        if not 0 <= bootid <= 0xFF or not 0 <= systid <= 0xFF:
            raise DiskError("partition id out of byte range")
        if start <= 0 or count <= 0 or start + count > 0xFFFFFFFF:
            raise DiskError("invalid partition geometry")
        if bootid & 0x7F and systid == APPLE_HFS_TYPE:
            # IOFDiskPartitionScheme::isPartitionCorrupt requires (bootid & 0x7F)
            # == 0 for the Apple_HFS slice (see hfs.build_mbr_sector).
            raise DiskError("Apple_HFS slice must have (bootid & 0x7F) == 0")
        struct.pack_into("<B3sB3sII", mbr, MBR_ENTRY_OFF + index * MBR_ENTRY_SIZE,
                         bootid, chs, systid, chs, start, count)
    struct.pack_into("<H", mbr, 510, MBR_SIGNATURE)
    return bytes(mbr)


def pack(esp_path: Path, hfs_path: Path, out_path: Path, *,
         align_lba: int = DEFAULT_ALIGN_LBA,
         chunk_size: int = CHUNK_BYTES) -> dict:
    """Concatenate a bare FAT ESP and a bare HFS volume into one MBR disk."""
    esp_path = Path(esp_path)
    hfs_path = Path(hfs_path)
    esp_size = esp_path.stat().st_size
    hfs_size = hfs_path.stat().st_size
    for name, size in (("esp", esp_size), ("hfs", hfs_size)):
        if size <= 0:
            raise DiskError(f"{name} image is empty")
        if size % SECTOR:
            raise DiskError(f"{name} image is not a multiple of {SECTOR} bytes")
    if align_lba <= 0 or align_lba % 8:
        raise DiskError("align_lba must be a positive multiple of 8")

    esp_sectors = esp_size // SECTOR
    hfs_sectors = hfs_size // SECTOR
    # The Apple_HFS slice must be MBR entry 1: this kernel's disk partition
    # scheme only looks at the first entry when choosing the BSD root, and it
    # ignores a 0xAF slice in entry 2 (IOFindBSDRoot waits forever).  OVMF
    # still finds the ESP by its 0x0B type in entry 2.
    hfs_start = align_lba
    esp_start = ((hfs_start + hfs_sectors + align_lba - 1) // align_lba) * align_lba
    total_sectors = esp_start + esp_sectors

    partitions = [
        {"bootid": 0x00, "type": APPLE_HFS_TYPE, "start_lba": hfs_start,
         "sectors": hfs_sectors},
        {"bootid": 0x80, "type": 0x0B, "start_lba": esp_start,
         "sectors": esp_sectors},
    ]
    mbr = build_mbr(partitions)

    out_path = Path(out_path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as fh:
        fh.write(mbr)
        _write_zeros(fh, (hfs_start - 1) * SECTOR, chunk_size=chunk_size)
        if _copy_chunked(hfs_path, fh, chunk_size=chunk_size) != hfs_size:
            raise DiskError("hfs image size changed during pack")
        _write_zeros(fh, (esp_start - hfs_start - hfs_sectors) * SECTOR,
                     chunk_size=chunk_size)
        if _copy_chunked(esp_path, fh, chunk_size=chunk_size) != esp_size:
            raise DiskError("esp image size changed during pack")
    return {
        "image": str(out_path),
        "image_bytes": out_path.stat().st_size,
        "sectors": total_sectors,
        "partitions": [
            {"index": i, "type": f"0x{p['type']:02x}",
             "start_lba": p["start_lba"], "sectors": p["sectors"]}
            for i, p in enumerate(partitions)
        ],
    }


def verify_disk(path: Path) -> dict:
    """Independently validate both filesystem slices of a packed disk."""
    path = Path(path)
    image_size = path.stat().st_size
    if image_size < SECTOR:
        raise DiskError("image is smaller than one 512-byte sector")
    with open(path, "rb") as fh:
        mbr = _read_exact(fh, SECTOR)
        parts = parse_mbr(mbr)
        live = [p for p in parts if p["type"] != 0 and p["sectors"]]
        for p in live:
            if p["offset"] + p["size"] > image_size:
                raise DiskError(f"partition {p['index']} extends past end of image")
        esp = [p for p in live if p["type"] in FAT_TYPES]
        hfs = [p for p in live if p["type"] == APPLE_HFS_TYPE]
        if not esp:
            raise DiskError("no FAT/ESP partition (expected type 0x0B)")
        if not hfs:
            raise DiskError("no Apple_HFS partition (expected type 0xAF)")
        esp_part, hfs_part = esp[0], hfs[0]
        if hfs_part["bootid"] & 0x7F:
            raise DiskError("Apple_HFS slice bootid has bits 0..6 set")
        fh.seek(esp_part["offset"])
        esp_bytes = _read_exact(fh, esp_part["size"])

    here = str(Path(__file__).resolve().parent)
    if here not in sys.path:
        sys.path.insert(0, here)
    import hfs as hfsmod   # noqa: E402  (path set up above)
    import verify as verifymod  # noqa: E402

    fat = verifymod.verify_fat16(esp_bytes, "ESP")
    fat_files = [f["path"] for f in fat["files"]]
    # Firmware loads BOOTX64.EFI on x86_64 and BOOTAA64.EFI on AArch64; an ESP
    # carrying either name is bootable on its own architecture.
    if not any(n in fat_files for n in
               ("EFI/BOOT/BOOTX64.EFI", "EFI/BOOT/BOOTAA64.EFI")):
        raise DiskError("ESP has no EFI/BOOT/BOOTX64.EFI (x86_64) or "
                        "EFI/BOOT/BOOTAA64.EFI (arm64) (firmware cannot boot it)")

    hfsinfo = hfsmod.verify_hfs_image(path, slice_index=hfs_part["index"])
    entries = hfsinfo.get("entries", {})
    return {
        "image": str(path),
        "image_bytes": image_size,
        "partitions": [
            {"index": p["index"], "type": f"0x{p['type']:02x}",
             "start_lba": p["start_lba"], "sectors": p["sectors"]}
            for p in live
        ],
        "esp": {"label": fat["label"], "files": len(fat_files)},
        "hfs": {
            "mbr": hfsinfo["has_mbr"],
            "folders": hfsinfo["folder_count"],
            "files": hfsinfo["file_count"],
            "entries": len(entries),
        },
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    b = sub.add_parser("build", help="pack a bare FAT ESP and a bare HFS volume")
    b.add_argument("--esp", type=Path, required=True, help="bare FAT16 ESP image")
    b.add_argument("--hfs", type=Path, required=True, help="bare HFS+/HFSX root image")
    b.add_argument("-o", "--output", type=Path, required=True)
    b.add_argument("--align-lba", type=int, default=DEFAULT_ALIGN_LBA)

    v = sub.add_parser("verify", help="verify both slices of a packed disk")
    v.add_argument("image", type=Path)
    v.add_argument("--json", action="store_true")

    args = ap.parse_args(argv)
    try:
        if args.cmd == "build":
            info = pack(args.esp, args.hfs, args.output, align_lba=args.align_lba)
            print("disk: wrote {} ({} bytes, {} partitions)".format(
                info["image"], info["image_bytes"], len(info["partitions"])))
        else:
            info = verify_disk(args.image)
            if args.json:
                print(json.dumps(info, indent=2, sort_keys=True))
            else:
                print("VERIFY OK: disk({} partitions, esp={} files, hfs={} files)".format(
                    len(info["partitions"]), info["esp"]["files"], info["hfs"]["files"]))
        return 0
    except (DiskError, ValueError, OSError) as exc:
        print(f"disk: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
