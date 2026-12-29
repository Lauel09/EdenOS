#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""QEMU proof for eden-rootgrow (grow the booted RAVYNROOT/HFS+ root at boot).

Scenarios (each on its own copy of the freshly built amd64 laptop image):
  main_grow        unjournaled image -> journal on (8 MiB) -> GPT grow
                   (FirstUsableLBA 66, primary array LBA 34) -> HFS grow ->
                   MBR size; a dummy NVMe is attached and must stay unchanged.
  rerun_noop       second boot on the grown disk is a no-op.
  mbr_only_fix     stale protective-MBR 0xEE size is fixed without GPT/HFS work.
  same_size        a disk the size of the image stays unjournaled and unchanged.
  large_journal    120 GiB sparse disk -> 16 MiB journal.
  no_rootgrow      -no_rootgrow stops before touching the disk.
  readonly_root    single-user, root remounted read-only: stops untouched.
  powercut_*       power cuts after journal enable, GPT backup, GPT primary
                   array and GPT primary header; the next boot must mount the
                   journaled volume, resume, fix the MBR and fsck clean.

Host checks: independent GPT/MBR/HFS/JIB parser (CRCs, backup table, layout),
gdisk -l (when available), fsck_hfs -n -f on the RAVYNROOT slice.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time
import zlib

MIB = 1 << 20
GIB = 1 << 30
ESP_OFF = 1 << 20
MTOOLS_ENV = dict(os.environ, MTOOLS_SKIP_CHECK="1")
def _find_tool(name):
    found = shutil.which(name)
    if found:
        return found
    for prefix in ("/opt/homebrew/bin", "/usr/local/bin"):
        cand = os.path.join(prefix, name)
        if os.path.exists(cand):
            return cand
    return None


GDISK = _find_tool("gdisk")
MCOPY = _find_tool("mcopy") or "/opt/homebrew/bin/mcopy"
MDEL = _find_tool("mdel") or "/opt/homebrew/bin/mdel"
MTYPE = _find_tool("mtype") or "/opt/homebrew/bin/mtype"
HFS_LOCK = threading.Lock()


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(8 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


# --- independent on-host disk verifier ------------------------------------

def crc32(b):
    return zlib.crc32(b) & 0xffffffff


def _parse_entries(data, ne, es):
    parts = []
    for i in range(ne):
        e = data[i * es:(i + 1) * es]
        if len(e) < es or e[:16] == b"\0" * 16:
            continue
        start, end = struct.unpack_from("<QQ", e, 32)
        name = e[56:128].decode("utf-16-le", "replace").split("\0")[0]
        parts.append({"i": i, "start": start, "end": end, "name": name,
                      "sectors": end - start + 1, "uuid": e[16:32].hex()})
    return parts


def raw_snapshot(path):
    """Read raw GPT/MBR/HFS fields without judging partial crash states."""
    total = os.path.getsize(path) // 512
    snap = {"total": total}
    with open(path, "rb") as f:
        mbr = f.read(512)
        ee = None
        for i in range(4):
            e = mbr[446 + i * 16:446 + (i + 1) * 16]
            if e[4] == 0xEE:
                ee = struct.unpack_from("<II", e, 8)
        snap["mbr_size"] = ee[1] if ee else None
        f.seek(512)
        ph = f.read(512)
        snap["p_sig_ok"] = ph[:8] == b"EFI PART"
        if snap["p_sig_ok"]:
            hsize = struct.unpack_from("<I", ph, 12)[0]
            stored = struct.unpack_from("<I", ph, 16)[0]
            tmp = bytearray(ph[:hsize])
            tmp[16:20] = b"\0\0\0\0"
            snap["p_crc_ok"] = stored == crc32(bytes(tmp))
            (snap["p_my"], snap["p_alt"], snap["p_fu"], snap["p_lu"]) = \
                struct.unpack_from("<QQQQ", ph, 24)
            elba, ne, es, ecrc = struct.unpack_from("<QIII", ph, 72)
            snap.update(p_elba=elba, p_ne=ne, p_es=es, p_ecrc=ecrc)
            if 0 < elba and (elba + (ne * es + 511) // 512) <= total:
                f.seek(elba * 512)
                ents = f.read(ne * es)
                snap["p_entries_crc_ok"] = crc32(ents) == ecrc
                root = [p for p in _parse_entries(ents, ne, es)
                        if p["name"] == "RAVYNROOT"]
                snap["p_root_start"] = root[-1]["start"] if root else None
                snap["p_root_end"] = root[-1]["end"] if root else None
            array34_lba = 34
            if (array34_lba + (ne * es + 511) // 512) <= total:
                f.seek(array34_lba * 512)
                a34 = f.read(ne * es)
                root = [p for p in _parse_entries(a34, ne, es)
                        if p["name"] == "RAVYNROOT"]
                snap["array34_root_end"] = root[-1]["end"] if root else None
                snap["array34_crc"] = crc32(a34)
        f.seek((total - 1) * 512)
        bh = f.read(512)
        snap["b_sig_ok"] = bh[:8] == b"EFI PART"
        if snap["b_sig_ok"]:
            hsize = struct.unpack_from("<I", bh, 12)[0]
            stored = struct.unpack_from("<I", bh, 16)[0]
            tmp = bytearray(bh[:hsize])
            tmp[16:20] = b"\0\0\0\0"
            snap["b_crc_ok"] = stored == crc32(bytes(tmp))
            (snap["b_my"], snap["b_alt"], snap["b_fu"], snap["b_lu"]) = \
                struct.unpack_from("<QQQQ", bh, 24)
            elba, ne, es, ecrc = struct.unpack_from("<QIII", bh, 72)
            snap.update(b_elba=elba, b_ecrc=ecrc)
            snap["array34_crc_ok_b"] = snap.get("array34_crc") == ecrc
            if 0 < elba and (elba + (ne * es + 511) // 512) <= total:
                f.seek(elba * 512)
                be = f.read(ne * es)
                root = [p for p in _parse_entries(be, ne, es)
                        if p["name"] == "RAVYNROOT"]
                snap["b_root_end"] = root[-1]["end"] if root else None
        start = snap.get("p_root_start")
        if start:
            f.seek(start * 512 + 1024)
            vh = f.read(512)
            if vh[:2] in (b"H+", b"HX"):
                bs, tb = struct.unpack_from(">II", vh, 40)
                attr = struct.unpack_from(">I", vh, 4)[0]
                jib = struct.unpack_from(">I", vh, 12)[0]
                snap.update(bs=bs, tb=tb, attr=attr, jib=jib,
                            vol_bytes=tb * bs, journaled=bool(attr & 0x2000))
                snap["jib_size"] = 0
                snap["jib_offset"] = 0
                snap["jib_flags"] = 0
                if jib:
                    f.seek(start * 512 + jib * bs)
                    j = f.read(512)
                    snap["jib_flags"] = struct.unpack_from(">I", j, 0)[0]
                    snap["jib_offset"] = struct.unpack_from(">Q", j, 36)[0]
                    snap["jib_size"] = struct.unpack_from(">Q", j, 44)[0]
    return snap


def inspect(path):
    info = {"path": path, "errors": []}
    errs = info["errors"]
    total = os.path.getsize(path) // 512
    info["total_sectors"] = total
    info["total_mib"] = total * 512 >> 20
    with open(path, "rb") as f:
        mbr = f.read(512)
        if mbr[510:512] != b"\x55\xaa":
            errs.append("MBR signature missing")
        prot = None
        for i in range(4):
            e = mbr[446 + i * 16:446 + (i + 1) * 16]
            if e[4] == 0xEE:
                prot = (i,) + struct.unpack_from("<II", e, 8)
        info["mbr_ee"] = prot
        want_mbr = min(total - 1, 0xFFFFFFFF)
        info["mbr_size_expected"] = want_mbr
        if prot is None:
            errs.append("no protective MBR 0xEE entry")
        else:
            if prot[1] != 1:
                errs.append(f"MBR 0xEE start LBA {prot[1]} != 1")
            if prot[2] != want_mbr:
                errs.append(f"MBR 0xEE size {prot[2]} != {want_mbr}")

        def hdr_at(lba):
            f.seek(lba * 512)
            h = f.read(512)
            if h[:8] != b"EFI PART":
                return None
            hsize = struct.unpack_from("<I", h, 12)[0]
            stored = struct.unpack_from("<I", h, 16)[0]
            tmp = bytearray(h[:hsize])
            tmp[16:20] = b"\0\0\0\0"
            my, alt, fu, lu = struct.unpack_from("<QQQQ", h, 24)
            elba, ne, es, ecrc = struct.unpack_from("<QIII", h, 72)
            return {"hsize": hsize, "crc_ok": stored == crc32(bytes(tmp)),
                    "my": my, "alt": alt, "fu": fu, "lu": lu,
                    "elba": elba, "ne": ne, "es": es, "ecrc": ecrc,
                    "dguid": h[56:72].hex()}

        p = hdr_at(1)
        if not p:
            errs.append("primary GPT header missing")
            return info
        b = hdr_at(total - 1)
        info["primary"] = p
        if not b:
            errs.append("backup GPT header missing at last LBA")
        else:
            info["backup"] = b
        for name, h in (("primary", p), ("backup", b)):
            if not h:
                continue
            if not h["crc_ok"]:
                errs.append(f"{name} header CRC bad")
            if h["my"] != (1 if name == "primary" else total - 1):
                errs.append(f"{name} MyLBA {h['my']}")
            if h["alt"] != (total - 1 if name == "primary" else 1):
                errs.append(f"{name} AlternateLBA {h['alt']}")
            if h["ne"] != 128 or h["es"] != 128 or h["hsize"] != 92:
                errs.append(f"{name} bad header geometry")
        if b:
            for k in ("fu", "lu", "ne", "es", "ecrc", "dguid"):
                if p[k] != b[k]:
                    errs.append(f"primary/backup differ {k}")
            if b["elba"] != total - 1 - 32:
                errs.append(f"backup entries LBA {b['elba']} != {total - 1 - 32}")
            if p["lu"] != b["elba"] - 1:
                errs.append(f"LastUsableLBA {p['lu']} != {b['elba'] - 1}")
        f.seek(p["elba"] * 512)
        pe = f.read(p["ne"] * p["es"])
        if crc32(pe) != p["ecrc"]:
            errs.append("primary entries CRC bad")
        if b:
            f.seek(b["elba"] * 512)
            be = f.read(b["ne"] * b["es"])
            if be != pe:
                errs.append("primary and backup entry arrays differ")
            if crc32(be) != b["ecrc"]:
                errs.append("backup entries CRC bad")
        parts = _parse_entries(pe, p["ne"], p["es"])
        info["parts"] = parts
        if not parts:
            errs.append("no partitions")
            return info
        info["min_part_start"] = min(x["start"] for x in parts)
        if info["min_part_start"] < 34:
            errs.append("a partition starts below LBA 34")
        root = [x for x in parts if x["name"] == "RAVYNROOT"]
        if not root:
            errs.append("no RAVYNROOT partition")
            return info
        r = root[-1]
        if r is not parts[-1]:
            errs.append("RAVYNROOT is not the last partition")
        info["root"] = r
        f.seek(r["start"] * 512 + 1024)
        vh = f.read(512)
        if vh[:2] not in (b"H+", b"HX"):
            errs.append("HFS+ volume header signature bad")
            return info
        bs, tb = struct.unpack_from(">II", vh, 40)
        attr = struct.unpack_from(">I", vh, 4)[0]
        jib = struct.unpack_from(">I", vh, 12)[0]
        info.update(bs=bs, tb=tb, attr=attr, jib=jib,
                    vol_bytes=tb * bs, part_bytes=r["sectors"] * 512,
                    journaled=bool(attr & 0x2000), jib_size=0,
                    jib_offset=0, jib_flags=0)
        if jib:
            f.seek(r["start"] * 512 + jib * bs)
            j = f.read(512)
            info["jib_flags"] = struct.unpack_from(">I", j, 0)[0]
            info["jib_offset"] = struct.unpack_from(">Q", j, 36)[0]
            info["jib_size"] = struct.unpack_from(">Q", j, 44)[0]
            if info["jib_flags"] & 1 == 0:
                errs.append("JIB missing kJIJournalInFSMask")
            if info["jib_size"] % bs or info["jib_offset"] % bs:
                errs.append("JIB offset/size not block aligned")
            if info["jib_offset"] + info["jib_size"] > info["part_bytes"]:
                errs.append("journal extends past partition")
    return info


def expect_full(info):
    errs = list(info["errors"])
    if not info.get("primary") or not info.get("root"):
        errs.append("missing GPT/HFS info")
        return errs
    p = info["primary"]
    r = info["root"]
    bs = info["bs"]
    if p["elba"] != 34:
        errs.append(f"primary entries LBA {p['elba']} != 34")
    if p["fu"] != 66:
        errs.append(f"FirstUsableLBA {p['fu']} != 66")
    avail = (p["lu"] - r["start"] + 1) * 512
    rounded = avail - avail % bs
    want_end = r["start"] + rounded // 512 - 1
    if r["end"] != want_end:
        errs.append(f"RAVYNROOT end {r['end']} != rounded {want_end}")
    if info["vol_bytes"] != info["part_bytes"]:
        errs.append(f"HFS volume {info['vol_bytes']} != partition {info['part_bytes']}")
    if info["mbr_ee"] and info["mbr_ee"][2] != info["mbr_size_expected"]:
        errs.append("MBR 0xEE size wrong")
    return errs


def fsck_hfs(path):
    info = inspect(path)
    r = info.get("root")
    if not r:
        return False, "no root partition"
    with HFS_LOCK:
        out = subprocess.run(
            ["hdiutil", "attach", "-nomount",
             "-imagekey", "diskimage-class=CRawDiskImage", path],
            capture_output=True, text=True)
        first = out.stdout.splitlines()[0].split() if out.stdout.strip() else []
        dev = first[0] if first else ""
        if out.returncode != 0 or not dev.startswith("/dev/disk"):
            return False, f"hdiutil attach failed: {out.stdout} {out.stderr}"
        slice_dev = f"{dev}s{r['i'] + 1}"
        try:
            r2 = subprocess.run(["/sbin/fsck_hfs", "-n", "-f", slice_dev],
                                capture_output=True, text=True)
            text = r2.stdout + r2.stderr
            return (r2.returncode == 0 and "appears to be OK" in text), text
        finally:
            subprocess.run(["hdiutil", "detach", dev], capture_output=True)


def gdisk_check(path, first_usable=66, table_start=34):
    if not GDISK:
        return True, "skipped: gdisk not installed"
    r = subprocess.run([GDISK, "-l", path], capture_output=True, text=True)
    text = r.stdout + r.stderr
    problems = []
    if r.returncode != 0:
        problems.append(f"rc={r.returncode}")
    if "Found valid GPT with protective MBR" not in text:
        problems.append("not a valid GPT with protective MBR")
    if f"First usable sector is {first_usable}" not in text:
        problems.append(f"First usable sector is not {first_usable}")
    want_tbl = (f"Main partition table begins at sector {table_start} "
                f"and ends at sector {table_start + 31}")
    if want_tbl not in text:
        problems.append(f"main partition table not at {table_start}-{table_start + 31}")
    low = text.lower()
    for bad in ("warning", "corrupt", "problem", "caution"):
        if bad in low:
            problems.append(f"gdisk reported {bad}")
    return not problems, text


def verify_full(path, journal_mib, want_fsck=True):
    info = inspect(path)
    errs = expect_full(info)
    if info.get("journaled"):
        if not info.get("jib"):
            errs.append("journaled but journalInfoBlock is 0")
        elif info["jib_size"] != journal_mib * MIB:
            errs.append(f"journal size {info['jib_size']} != {journal_mib} MiB")
    else:
        errs.append("volume is not journaled")
    gd_ok, gd_text = gdisk_check(path, 66)
    if not gd_ok:
        errs.append("gdisk -l: " + gd_text[-400:])
    fs_ok, fs_text = (True, "skipped")
    if want_fsck:
        fs_ok, fs_text = fsck_hfs(path)
        if not fs_ok:
            errs.append("fsck_hfs -n -f failed: " + fs_text[-500:])
    return errs, info, gd_text, fs_text


# --- QEMU guest -----------------------------------------------------------

def _eden_qemu(root):
    script = (
        '. "$1/tools/lib/qemu.sh"; eden_qemu_select amd64 --firmware; '
        'printf "%s\\n%s\\n%s\\n" "$EDEN_QEMU_BIN" "$EDEN_QEMU_FW" "$EDEN_QEMU_FW_VARS"'
    )
    out = subprocess.check_output(["sh", "-c", script, "sh", root],
                                  text=True).splitlines()
    return out[0], out[1], out[2] if len(out) > 2 else ""


class Guest:
    def __init__(self, out, usb_img, mem, dummy=None):
        self.out = out
        os.makedirs(out, exist_ok=True)
        self.ser = os.path.join(out, "serial.log")
        self.sersock = os.path.join(out, "serial.sock")
        self.qmp = os.path.join(out, "qmp.sock")
        self.vars = os.path.join(out, "vars.fd")
        for p in (self.ser, self.sersock, self.qmp, self.vars):
            try:
                os.unlink(p)
            except FileNotFoundError:
                pass
        shutil.copyfile(FW_VARS, self.vars)
        cmd = [
            QEMU_BIN, "-machine", "q35", "-cpu", "Skylake-Client",
            "-m", mem, "-smp", "4", "-display", "none", "-no-reboot",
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
        deadline = time.monotonic() + 20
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

    def wait_for(self, needle, timeout=300, since=0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if self.proc.poll() is not None:
                raise RuntimeError(f"qemu exited while waiting for {needle!r}")
            if needle in self.text()[since:]:
                return time.monotonic()
            time.sleep(0.2)
        raise TimeoutError(f"timed out waiting for {needle!r}; tail:\n{self.text()[-2500:]}")

    def send(self, data):
        self.sock.sendall(data.encode())

    def login(self, timeout=360):
        t = self.wait_for("login: ", timeout=timeout)
        self.send("root\n")
        deadline = time.monotonic() + 90
        while time.monotonic() < deadline:
            txt = self.text()
            if "root@localhost" in txt and "# " in txt:
                return t - self.start
            time.sleep(0.2)
        raise TimeoutError("no shell prompt after login:\n" + self.text()[-2500:])

    def run(self, lines, done, timeout=90):
        pos = len(self.text())
        for line in lines:
            self.send(line + "\n")
            time.sleep(0.4)
        self.wait_for(done, timeout=timeout, since=pos)
        time.sleep(0.3)
        return self.text()[pos:]

    def shutdown(self, timeout=45):
        self.send("sync\n")
        time.sleep(1.0)
        self.send("shutdown -h now\n")
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline and self.proc.poll() is None:
            time.sleep(0.2)
        timed_out = self.proc.poll() is None
        text = self.text()
        self.kill()
        return text, not timed_out

    def kill(self):
        """Hard power cut (QMP quit without guest sync/shutdown)."""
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


# --- image helpers --------------------------------------------------------

def copy_extend(src, dst, size_bytes=None):
    try:
        subprocess.run(["cp", "-c", src, dst], check=True)
    except subprocess.CalledProcessError:
        shutil.copyfile(src, dst)
    if size_bytes:
        with open(dst, "r+b") as f:
            f.truncate(size_bytes)


def set_bootargs(img, text):
    ba = img + ".boot-args"
    with open(ba, "w") as f:
        f.write(text)
    r = subprocess.run([MCOPY, "-i", f"{img}@@{ESP_OFF}", "-o", ba, "::/boot-args"],
                       env=MTOOLS_ENV, capture_output=True, text=True)
    os.unlink(ba)
    if r.returncode != 0:
        raise RuntimeError("mcopy failed: " + r.stderr)


def clear_bootargs(img):
    subprocess.run([MDEL, "-i", f"{img}@@{ESP_OFF}", "::/boot-args"],
                   env=MTOOLS_ENV, capture_output=True, text=True)


def rootgrow_lines(text):
    lines = []
    for l in text.splitlines():
        l = l.strip()
        idx = l.find("eden-rootgrow: ")
        if idx >= 0:
            lines.append(l[idx:].strip())
    return lines


def parse_df_1k(text):
    for line in text.splitlines():
        m = re.search(r"root_device\s+(\d+)", line)
        if m:
            return int(m.group(1))
    return None


def target_layout(base, total_sectors):
    r = base["root"]
    bs = base["bs"]
    ne = base["primary"]["ne"]
    es = base["primary"]["es"]
    array = ne * es // 512
    final_last_lba = total_sectors - 1
    backup_elba = final_last_lba - array
    last_usable = backup_elba - 1
    avail = (last_usable - r["start"] + 1) * 512
    rounded = avail - avail % bs
    end = r["start"] + rounded // 512 - 1
    return {"last_lba": final_last_lba, "backup_elba": backup_elba,
            "last_usable": last_usable, "end": end, "bytes": rounded}


def journal_size_mib(target_bytes, bs):
    scale = target_bytes // (100 * GIB)
    jsize = min(8 * MIB * (scale + 1), 512 * MIB)
    jsize -= jsize % bs
    return jsize // MIB


class Proof:
    def __init__(self, args):
        self.args = args
        self.base_img = args.base_img
        self.work = args.work
        self.evidence = args.evidence
        self.mem = args.mem
        self.grown_img = os.path.join(self.work, "grown.img")
        self.base = inspect(self.base_img)
        if self.base["errors"]:
            raise RuntimeError("base image invalid: " + repr(self.base["errors"]))
        if self.base["journaled"] or self.base["jib"]:
            raise RuntimeError("base image must be an unjournaled image")
        if self.base["root"] is not self.base["parts"][-1]:
            raise RuntimeError("base RAVYNROOT is not the last partition")
        self.base_mib = self.base["part_bytes"] >> 20
        grow3 = target_layout(self.base, (3 * GIB) // 512)
        self.grow = grow3
        self.grown_mib = grow3["bytes"] >> 20
        self.jmib3 = journal_size_mib(grow3["bytes"], self.base["bs"])
        self.base_last_usable = self.base["primary"]["lu"]
        self.base_root_end = self.base["root"]["end"]
        self.base_mbr = self.base["mbr_ee"][2]

    def ev(self, name, text):
        os.makedirs(self.evidence, exist_ok=True)
        with open(os.path.join(self.evidence, name), "w") as fh:
            fh.write(text)

    def boot_login(self, tag, img, dummy=None):
        out = os.path.join(self.work, "boot-" + tag)
        g = Guest(out, img, self.mem, dummy)
        try:
            dt_login = g.login(timeout=420)
            time.sleep(2.5)
            logs = rootgrow_lines(g.text())
            dfout = g.run(["df -k /", "echo RG-DONE-42"], "RG-DONE-42", timeout=120)
            df1k = parse_df_1k(dfout)
            text_after, clean = g.shutdown()
        except Exception:
            self.ev(tag + "-serial.log", g.text())
            g.kill()
            raise
        finally:
            g.kill()
        serial = g.text()
        self.ev(tag + "-serial.log", serial)
        return {"tag": tag, "login_s": round(dt_login, 1), "logs": logs,
                "df_1k": df1k, "shutdown_clean": clean, "serial": serial}

    def run_main(self):
        os.makedirs(self.work, exist_ok=True)
        copy_extend(self.base_img, self.grown_img, 3 * GIB)
        dummy = os.path.join(self.work, "dummy-nvme.img")
        with open(dummy, "wb") as fh:
            for i in range(4096):
                fh.write(bytes([0x5A]) * 4096 +
                         f"INTERNAL-DUMMY-{i:04d}".encode() +
                         b"\0" * (4096 - 18))
        dummy_before = sha256_file(dummy)
        boot = self.boot_login("main-grow", self.grown_img, dummy)
        dummy_after = sha256_file(dummy)
        os.unlink(dummy)
        want = (f"eden-rootgrow: journal=on {self.jmib3} MiB "
                f"gpt=grew {self.base_mib}->{self.grown_mib} MiB "
                f"hfs=grew {self.base_mib}->{self.grown_mib} MiB mbr=fixed")
        errs = []
        if boot["logs"] != [want]:
            errs.append(f"log {boot['logs']!r} != [{want!r}]")
        if not boot["shutdown_clean"]:
            errs.append("clean shutdown timed out")
        if dummy_before != dummy_after:
            errs.append("dummy NVMe changed")
        want_df = self.grow["bytes"] // 1024
        if boot["df_1k"] != want_df:
            errs.append(f"df 1K blocks {boot['df_1k']} != {want_df}")
        verrs, info, gd_text, fs_text = verify_full(self.grown_img, self.jmib3)
        errs += verrs
        self.ev("main-grow-gdisk.log", gd_text)
        self.ev("main-grow-fsck.log", fs_text)
        rec = {"errs": errs, "logs": boot["logs"],
               "boot": {k: v for k, v in boot.items() if k != "serial"},
               "dummy_unchanged": dummy_before == dummy_after,
               "primary": info["primary"], "root": info["root"],
               "vol_bytes": info["vol_bytes"], "jib_size": info["jib_size"],
               "df_1k": boot["df_1k"], "target_1k": want_df}
        return rec

    def run_rerun_noop(self):
        boot = self.boot_login("rerun-noop", self.grown_img)
        want = "eden-rootgrow: no-op (GPT, HFS and MBR already match the disk)"
        errs = []
        if boot["logs"] != [want]:
            errs.append(f"log {boot['logs']!r} != [{want!r}]")
        if not boot["shutdown_clean"]:
            errs.append("clean shutdown timed out")
        verrs, info, gd_text, fs_text = verify_full(self.grown_img, self.jmib3)
        errs += verrs
        self.ev("rerun-noop-gdisk.log", gd_text)
        self.ev("rerun-noop-fsck.log", fs_text)
        return {"errs": errs, "logs": boot["logs"],
                "primary": info["primary"], "root": info["root"],
                "vol_bytes": info["vol_bytes"], "jib_size": info["jib_size"],
                "df_1k": boot["df_1k"]}

    def run_mbr_only_fix(self):
        img = os.path.join(self.work, "mbrfix.img")
        copy_extend(self.grown_img, img)
        with open(img, "r+b") as f:
            f.seek(446)
            mbr = bytearray(f.read(512))
            for i in range(4):
                if mbr[i * 16 + 4] == 0xEE:
                    struct.pack_into("<I", mbr, i * 16 + 12, self.base_mbr)
            f.seek(446)
            f.write(mbr[0:64])
        pre = raw_snapshot(img)
        boot = self.boot_login("mbr-only-fix", img)
        want = "mbr=fixed"
        errs = []
        if boot["logs"] != ["eden-rootgrow: " + want]:
            errs.append(f"log {boot['logs']!r} != ['eden-rootgrow: {want}']")
        if not boot["shutdown_clean"]:
            errs.append("clean shutdown timed out")
        verrs, info, gd_text, fs_text = verify_full(img, self.jmib3)
        errs += verrs
        if pre["p_root_end"] != info["root"]["end"] or pre["p_fu"] != 66:
            errs.append("GPT changed in mbr-only scenario")
        if info["mbr_ee"][2] != info["mbr_size_expected"]:
            errs.append("MBR 0xEE size not fixed")
        self.ev("mbr-only-fix-gdisk.log", gd_text)
        self.ev("mbr-only-fix-fsck.log", fs_text)
        os.unlink(img)
        return {"errs": errs, "logs": boot["logs"], "mbr": info["mbr_ee"],
                "mbr_expected": info["mbr_size_expected"]}

    def run_same_size(self):
        img = os.path.join(self.work, "same-size.img")
        copy_extend(self.base_img, img)
        boot = self.boot_login("same-size", img)
        want = "eden-rootgrow: no-op (GPT, HFS and MBR already match the disk)"
        errs = []
        if boot["logs"] != [want]:
            errs.append(f"log {boot['logs']!r} != [{want!r}]")
        if not boot["shutdown_clean"]:
            errs.append("clean shutdown timed out")
        info = inspect(img)
        errs += info["errors"]
        for k in ("journaled",):
            if info[k]:
                errs.append("same-size disk became journaled")
        if info["jib"] != 0:
            errs.append("same-size disk got a journalInfoBlock")
        if info["vol_bytes"] != self.base["vol_bytes"]:
            errs.append("same-size volume changed size")
        if info["primary"]["fu"] != self.base["primary"]["fu"] or \
           info["primary"]["elba"] != self.base["primary"]["elba"] or \
           info["root"]["end"] != self.base_root_end:
            errs.append("same-size GPT changed")
        if info["mbr_ee"] != self.base["mbr_ee"]:
            errs.append("same-size MBR changed")
        gd_ok, gd_text = gdisk_check(
            img, self.base["primary"]["fu"], self.base["primary"]["elba"])
        if not gd_ok:
            errs.append("gdisk -l: " + gd_text[-400:])
        fs_ok, fs_text = fsck_hfs(img)
        if not fs_ok:
            errs.append("fsck_hfs -n -f failed: " + fs_text[-400:])
        self.ev("same-size-gdisk.log", gd_text)
        self.ev("same-size-fsck.log", fs_text)
        os.unlink(img)
        return {"errs": errs, "logs": boot["logs"], "journaled": info["journaled"],
                "fu": info["primary"]["fu"], "vol_bytes": info["vol_bytes"]}

    def run_large_journal(self):
        img = os.path.join(self.work, "large.img")
        total = (120 * GIB) // 512
        copy_extend(self.base_img, img, 120 * GIB)
        lay = target_layout(self.base, total)
        jmib = journal_size_mib(lay["bytes"], self.base["bs"])
        grown_mib = lay["bytes"] >> 20
        boot = self.boot_login("large-journal", img)
        want = (f"eden-rootgrow: journal=on {jmib} MiB "
                f"gpt=grew {self.base_mib}->{grown_mib} MiB "
                f"hfs=grew {self.base_mib}->{grown_mib} MiB mbr=fixed")
        errs = []
        if boot["logs"] != [want]:
            errs.append(f"log {boot['logs']!r} != [{want!r}]")
        if not boot["shutdown_clean"]:
            errs.append("clean shutdown timed out")
        if jmib <= 8:
            errs.append(f"expected journal > 8 MiB, got {jmib}")
        verrs, info, gd_text, fs_text = verify_full(img, jmib)
        errs += verrs
        if boot["df_1k"] != lay["bytes"] // 1024:
            errs.append(f"df 1K blocks {boot['df_1k']} != {lay['bytes'] // 1024}")
        self.ev("large-journal-gdisk.log", gd_text)
        self.ev("large-journal-fsck.log", fs_text)
        os.unlink(img)
        return {"errs": errs, "logs": boot["logs"], "journal_mib": jmib,
                "jib_size": info["jib_size"], "grown_mib": info["vol_bytes"] >> 20,
                "fu": info["primary"]["fu"]}

    def run_no_rootgrow(self):
        img = os.path.join(self.work, "no-rootgrow.img")
        copy_extend(self.base_img, img, 3 * GIB)
        set_bootargs(img, "-no_rootgrow\n")
        boot = self.boot_login("no-rootgrow", img)
        want = "eden-rootgrow: stopped: no_rootgrow boot-arg"
        errs = []
        if boot["logs"] != [want]:
            errs.append(f"log {boot['logs']!r} != [{want!r}]")
        if not boot["shutdown_clean"]:
            errs.append("clean shutdown timed out")
        snap = raw_snapshot(img)
        if not snap.get("p_sig_ok") or not snap.get("p_crc_ok") or \
           not snap.get("p_entries_crc_ok"):
            errs.append("primary GPT invalid after -no_rootgrow")
        if snap.get("p_fu") != self.base["primary"]["fu"] or \
           snap.get("p_elba") != self.base["primary"]["elba"] or \
           snap.get("p_root_end") != self.base_root_end or \
           snap.get("p_lu") != self.base_last_usable:
            errs.append("-no_rootgrow changed GPT")
        if snap.get("mbr_size") != self.base_mbr:
            errs.append("-no_rootgrow changed MBR")
        if snap.get("journaled") or snap.get("jib") != 0:
            errs.append("-no_rootgrow enabled journaling")
        if snap.get("vol_bytes") != self.base["vol_bytes"]:
            errs.append("-no_rootgrow resized HFS")
        os.unlink(img)
        return {"errs": errs, "logs": boot["logs"], "fu": snap.get("p_fu"),
                "mbr_size": snap.get("mbr_size"), "journaled": snap.get("journaled")}

    def run_readonly_root(self):
        img = os.path.join(self.work, "readonly.img")
        copy_extend(self.base_img, img, 3 * GIB)
        set_bootargs(img, "-s\n")
        g = Guest(os.path.join(self.work, "boot-readonly"), img, self.mem)
        try:
            g.wait_for("Cannot read termcap", timeout=300)
            pos_prompt = len(g.text())
            g.wait_for("# ", timeout=60, since=pos_prompt)
            time.sleep(0.5)
            serial = g.text()
            m = re.search(r"BSD root: (disk\d+s\d+)", serial)
            if not m:
                raise RuntimeError("no BSD root name in single-user serial")
            rootdev = m.group(1)
            before_logs = rootgrow_lines(serial)
            pos = len(serial)
            g.send(f"/sbin/mount_hfs -o update,rdonly /dev/{rootdev} /; "
                   "echo M1-RC=$?\n")
            g.wait_for("M1-RC=", timeout=90, since=pos)
            pos = len(g.text())
            g.send("/usr/libexec/eden-rootgrow; echo RG-RC=$?\n")
            g.wait_for("RG-RC=", timeout=90, since=pos)
            pos = len(g.text())
            g.send("echo RO-DONE-42\n")
            g.wait_for("RO-DONE-42", timeout=90, since=pos)
            time.sleep(0.4)
            serial_after = g.text()
        finally:
            g.kill()
        self.ev("readonly-root-serial.log", serial_after)
        logs = rootgrow_lines(serial_after)
        want = "eden-rootgrow: stopped: root is read-only"
        errs = []
        if before_logs:
            errs.append("daemon ran at boot in single-user mode")
        if logs != [want]:
            errs.append(f"logs {logs!r} != [{want!r}]")
        if "M1-RC=0" not in serial_after:
            errs.append("remount read-only failed")
        snap = raw_snapshot(img)
        if not snap.get("p_sig_ok") or not snap.get("p_crc_ok") or \
           not snap.get("p_entries_crc_ok"):
            errs.append("primary GPT invalid after read-only run")
        if snap.get("p_fu") != self.base["primary"]["fu"] or \
           snap.get("p_elba") != self.base["primary"]["elba"] or \
           snap.get("p_root_end") != self.base_root_end or \
           snap.get("p_lu") != self.base_last_usable:
            errs.append("read-only run changed GPT")
        if snap.get("mbr_size") != self.base_mbr:
            errs.append("read-only run changed MBR")
        if snap.get("journaled") or snap.get("jib") != 0:
            errs.append("read-only run enabled journaling")
        if snap.get("vol_bytes") != self.base["vol_bytes"]:
            errs.append("read-only run resized HFS")
        os.unlink(img)
        return {"errs": errs, "logs": logs, "rootdev": rootdev}

    def run_powercut(self, step):
        base = os.path.join(self.work, "pc-" + step)
        os.makedirs(base, exist_ok=True)
        img = os.path.join(base, "disk.img")
        total = (3 * GIB) // 512
        copy_extend(self.base_img, img, 3 * GIB)
        set_bootargs(img, f"-rootgrow_powercut={step}\n")
        g = Guest(os.path.join(base, "cut"), img, self.mem)
        try:
            t0 = time.monotonic()
            g.wait_for(f"powercut={step} (test hook)", timeout=300)
            cut_s = time.monotonic() - t0
            cut_serial = g.text()
        finally:
            g.kill()
        self.ev(f"powercut-{step}-cut-serial.log", cut_serial)
        errs = []
        cut_logs = rootgrow_lines(cut_serial)
        if not cut_logs or f"powercut={step} (test hook)" not in cut_logs[-1]:
            errs.append(f"cut marker missing in logs {cut_logs!r}")
        snap = raw_snapshot(img)
        lay = self.grow
        jbytes = self.jmib3 * MIB
        if not snap.get("journaled") or snap.get("jib_size") != jbytes:
            errs.append("journal not persisted before cut")
        if snap.get("mbr_size") != self.base_mbr:
            errs.append("MBR unexpectedly fixed before cut")
        if step == "journal":
            if snap.get("p_fu") != self.base["primary"]["fu"] or \
               snap.get("p_elba") != self.base["primary"]["elba"] or \
               snap.get("p_root_end") != self.base_root_end:
                errs.append("GPT changed before journal cut")
            if snap.get("b_sig_ok"):
                errs.append("backup GPT written before journal cut")
        elif step in ("backup", "primary"):
            if snap.get("p_fu") != self.base["primary"]["fu"] or \
               snap.get("p_elba") != self.base["primary"]["elba"] or \
               snap.get("p_root_end") != self.base_root_end or \
               not snap.get("p_crc_ok") or not snap.get("p_entries_crc_ok"):
                errs.append("primary GPT was not left at the old header")
            if not snap.get("b_sig_ok") or not snap.get("b_crc_ok") or \
               snap.get("b_my") != lay["last_lba"] or \
               snap.get("b_alt") != 1 or snap.get("b_fu") != 66 or \
               snap.get("b_lu") != lay["last_usable"] or \
               snap.get("b_elba") != lay["backup_elba"] or \
               snap.get("b_root_end") != lay["end"]:
                errs.append("backup GPT not written at new end")
            if step == "backup":
                if snap.get("array34_crc_ok_b") or \
                   snap.get("array34_root_end") == lay["end"]:
                    errs.append("primary array written before backup cut")
            else:
                if snap.get("array34_root_end") != lay["end"] or \
                   not snap.get("array34_crc_ok_b"):
                    errs.append("primary array at LBA 34 missing after primary cut")
        elif step == "header":
            if not snap.get("p_crc_ok") or snap.get("p_fu") != 66 or \
               snap.get("p_elba") != 34 or snap.get("p_lu") != lay["last_usable"] or \
               snap.get("p_root_end") != lay["end"] or \
               not snap.get("p_entries_crc_ok") or not snap.get("array34_crc_ok_b"):
                errs.append("primary GPT not complete after header cut")
            if not snap.get("b_sig_ok") or not snap.get("b_crc_ok") or \
               snap.get("b_root_end") != lay["end"] or \
               snap.get("p_ecrc") != snap.get("b_ecrc"):
                errs.append("backup GPT mismatch after header cut")
            if snap.get("vol_bytes") != self.base["vol_bytes"]:
                errs.append("HFS resized before header cut")
        clear_bootargs(img)
        if os.path.exists(img):
            r = subprocess.run([MTYPE, "-i", f"{img}@@{ESP_OFF}", "::/boot-args"],
                               env=MTOOLS_ENV, capture_output=True)
            if r.returncode == 0:
                errs.append("boot-args still present before recovery")
        rec = self.boot_login("powercut-" + step + "-recover", img)
        if step == "header":
            want = (f"eden-rootgrow: journal=already "
                    f"hfs=grew {self.base_mib}->{self.grown_mib} MiB mbr=fixed")
        else:
            want = (f"eden-rootgrow: journal=already "
                    f"gpt=grew {self.base_mib}->{self.grown_mib} MiB "
                    f"hfs=grew {self.base_mib}->{self.grown_mib} MiB mbr=fixed")
        if rec["logs"] != [want]:
            errs.append(f"recovery log {rec['logs']!r} != [{want!r}]")
        if not rec["shutdown_clean"]:
            errs.append("recovery clean shutdown timed out")
        verrs, info, gd_text, fs_text = verify_full(img, self.jmib3)
        errs += verrs
        self.ev(f"powercut-{step}-recover-gdisk.log", gd_text)
        self.ev(f"powercut-{step}-recover-fsck.log", fs_text)
        mid = {k: snap.get(k) for k in (
            "p_fu", "p_elba", "p_root_end", "b_sig_ok", "b_elba", "b_root_end",
            "mbr_size", "journaled", "jib_size", "vol_bytes")}
        os.unlink(img)
        return {"errs": errs, "step": step, "cut_s": round(cut_s, 1),
                "cut_logs": cut_logs, "mid": mid, "recovery_logs": rec["logs"],
                "fu": info["primary"]["fu"], "mbr": info["mbr_ee"]}

    def run(self):
        os.makedirs(self.evidence, exist_ok=True)
        t0 = time.monotonic()
        results = {}
        main_done = threading.Event()

        def main_job():
            try:
                return self.run_main()
            finally:
                main_done.set()

        def after_main(fn):
            main_done.wait()
            return fn()

        tasks = {
            "main_grow": main_job,
            "same_size": self.run_same_size,
            "large_journal": self.run_large_journal,
            "no_rootgrow": self.run_no_rootgrow,
            "readonly_root": self.run_readonly_root,
        }
        for step in ("journal", "backup", "primary", "header"):
            tasks["powercut_" + step] = (
                lambda s=step: self.run_powercut(s))
        tasks["rerun_noop"] = lambda: after_main(self.run_rerun_noop)
        tasks["mbr_only_fix"] = lambda: after_main(self.run_mbr_only_fix)
        with concurrent.futures.ThreadPoolExecutor(max_workers=self.args.jobs) as ex:
            futs = {ex.submit(fn): name for name, fn in tasks.items()}
            for fut in concurrent.futures.as_completed(futs):
                name = futs[fut]
                try:
                    results[name] = fut.result()
                except Exception as exc:  # noqa: BLE001
                    results[name] = {"errs": [f"{type(exc).__name__}: {exc}"]}
        elapsed = round(time.monotonic() - t0, 1)
        failed = [k for k, v in results.items() if v.get("errs")]
        summary = {
            "base_image": self.base_img,
            "base": {
                "total_mib": self.base["total_mib"],
                "fu": self.base["primary"]["fu"],
                "elba": self.base["primary"]["elba"],
                "root_mib": self.base_mib,
                "vol_bytes": self.base["vol_bytes"],
                "journaled": self.base["journaled"],
                "jib": self.base["jib"],
                "mbr_size": self.base_mbr,
            },
            "grown_target_mib": self.grown_mib,
            "journal_mib_3g": self.jmib3,
            "gdisk": GDISK or "missing",
            "jobs": self.args.jobs,
            "elapsed_s": elapsed,
            "failed": failed,
            "results": results,
        }
        with open(os.path.join(self.evidence, "rootgrow-proof.json"), "w") as fh:
            json.dump(summary, fh, indent=2)
        print(json.dumps({k: v for k, v in summary.items() if k != "results"}, indent=2))
        for name, res in sorted(results.items()):
            print(f"[{ 'PASS' if not res.get('errs') else 'FAIL' }] {name}: "
                  f"{res.get('logs', res.get('recovery_logs', ''))}")
            for e in res.get("errs", []):
                print(f"    - {e}")
        print(f"ROOTGROW PROOF {'PASS' if not failed else 'FAIL'}: "
              f"{len(results) - len(failed)}/{len(results)} scenarios in {elapsed}s")
        return 0 if not failed else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--base-img", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--evidence", required=True)
    ap.add_argument("--jobs", type=int, default=int(os.environ.get("ROOTGROW_JOBS", "3")))
    ap.add_argument("--mem", default=os.environ.get("ROOTGROW_MEM", "4G"))
    args = ap.parse_args()
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    global QEMU_BIN, FW, FW_VARS
    QEMU_BIN, FW, FW_VARS = _eden_qemu(root)
    if not FW_VARS or not os.path.isfile(FW_VARS):
        raise SystemExit(f"OVMF variable store not found for {FW}")
    os.makedirs(args.work, exist_ok=True)
    os.makedirs(args.evidence, exist_ok=True)
    if not os.path.isfile(args.base_img):
        raise SystemExit(f"no base image: {args.base_img}")
    try:
        return Proof(args).run()
    except Exception as exc:  # noqa: BLE001
        with open(os.path.join(args.evidence, "rootgrow-proof.json"), "w") as fh:
            json.dump({"fatal": f"{type(exc).__name__}: {exc}"}, fh, indent=2)
        print(f"FAIL: {type(exc).__name__}: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
