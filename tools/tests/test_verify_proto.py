#!/usr/bin/env python3
"""Host-only parity cases for tools/image/verify against verify.py.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P10):
- Python uncaught IndexError in the FAT subdirectory chain (cluster out
  of range) becomes a one-line VERIFY FAIL in the proto port.
- Errno text for exotic IO errors falls back as in the pe/elf ports.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PY = sys.executable
PY_VERIFY = os.path.join(ROOT, "image", "verify.py")
PY_FAT = os.path.join(ROOT, "image", "fat.py")
PY_ISO = os.path.join(ROOT, "image", "iso9660.py")
PROTO_PKG = os.path.join(ROOT, "image", "verify")


def _slurp(path):
    with open(path, "rb") as fh:
        return fh.read()


def _denim_bin():
    exe = os.environ.get("DENIM")
    if exe:
        return exe
    found = shutil.which("denim")
    if found:
        return found
    cand = os.path.expanduser("~/.local/bin/denim")
    if os.path.exists(cand):
        return cand
    raise unittest.SkipTest("denim compiler not found (set DENIM)")


def pe_bytes(machine=0xAA64, subsystem=10, entry=0x1000):
    def section(name=b".text", vsize=0x100, vaddr=0x1000, rawsize=0x200,
                rawptr=0x200, chars=0x20000000):
        return name[:8].ljust(8, b"\0") + struct.pack(
            "<IIIIIIHHI", vsize, vaddr, rawsize, rawptr, 0, 0, 0, 0, chars)
    sections = [section(),
                section(b".data", vsize=0x80, vaddr=0x2000, rawsize=0x200,
                        rawptr=0x200, chars=0x40000040)]
    dos = bytearray(b"\0" * 0x80)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 0x80)
    coff = struct.pack("<HHIIIHH", machine, 2, 0, 0, 0, 240, 0x0002)
    opt = bytearray(b"\0" * 240)
    struct.pack_into("<H", opt, 0, 0x20B)
    struct.pack_into("<I", opt, 16, entry)
    struct.pack_into("<Q", opt, 24, 0x400000)
    struct.pack_into("<I", opt, 32, 0x1000)
    struct.pack_into("<I", opt, 36, 0x200)
    struct.pack_into("<I", opt, 56, 0x3000)
    struct.pack_into("<I", opt, 60, 0x200)
    struct.pack_into("<H", opt, 68, subsystem)
    struct.pack_into("<I", opt, 108, 16)
    data = bytes(dos[:0x80]) + b"PE\0\0" + coff + bytes(opt) + b"".join(sections)
    return data + b"\0" * (0x400 - len(data))


def elf_bytes(entry=0x100000, vaddr=0x100000, memsz=0x1000, filesz=0x100,
              etype=2, machine=0x3E, extra_ph=None, ptype=1, offset=0):
    e = bytearray(64)
    e[0:4] = b"\x7fELF"
    e[4] = 2
    e[5] = 1
    e[6] = 1
    phnum = 1 + (len(extra_ph) if extra_ph else 0)
    struct.pack_into("<HHIQQQIHHHHHH", e, 16, etype, machine, 1, entry, 64,
                     0, 0, 64, 56, phnum, 64, 0, 0)
    ph = struct.pack("<IIQQQQQQ", ptype, 5, offset, vaddr, vaddr, filesz,
                     memsz, 0x1000)
    data = bytes(e) + ph
    if extra_ph:
        data += b"".join(extra_ph)
    return data + b"\0" * max(0, 0x400 - len(data))


def crc_gpt(d, off):
    hs = struct.unpack_from("<I", d, off + 12)[0]
    body = bytearray(d[off:off + hs])
    body[16:20] = b"\0\0\0\0"
    struct.pack_into("<I", d, off + 16, zlib.crc32(bytes(body)) & 0xFFFFFFFF)


def fix_gpt_both(d):
    elo = struct.unpack_from("<Q", d, 512 + 72)[0] * 512
    ent = bytes(d[elo:elo + 128 * 128])
    crc = zlib.crc32(ent) & 0xFFFFFFFF
    struct.pack_into("<I", d, 512 + 88, crc)
    bo = (len(d) // 512 - 1) * 512
    blo = struct.unpack_from("<Q", d, bo + 72)[0] * 512
    d[blo:blo + 128 * 128] = ent
    struct.pack_into("<I", d, bo + 88, crc)
    crc_gpt(d, 512)
    crc_gpt(d, bo)


USAGE_CASES = [
    [], ["-h"], ["--help"], ["--h"], ["--he"], ["-hx"], ["-xh"], ["-h=x"],
    ["--help=foo"], ["--help="], ["--bogus"], ["--bogus", "-h"], ["-x"],
    ["--jso"], ["--json"], ["--js"], ["--json=1"], ["--json="], ["-q"],
    ["-hq"], ["-qh"], ["--quiet"], ["--qui"], ["--quiet=1"], ["iso"],
    ["img"], ["auto"], ["efiboot"], ["ISO", "a.iso"], ["Iso", "a.iso"],
    ["i"], ["im"], ["is"], ["e"], ["efiboo"], ["aut"], [""], ["-"],
    ["iso", ""], ["img", ""], ["auto", ""], ["efiboot", ""], ["iso", "-"],
    ["iso", "a.iso", "extra"], ["iso", "a.iso", "--bogus"],
    ["--bogus", "iso", "a.iso"], ["iso", "a.iso", "--json", "--json"],
    ["iso", "a.iso", "-q", "-q"], ["iso", "a.iso", "-qq"],
    ["--json", "--json", "iso", "a.iso"], ["iso=", "a.iso"],
    ["--json=x", "iso", "a.iso"], ["iso", "a.iso", "-h"],
    ["iso", "a.iso", "--help"], ["-h", "iso", "a.iso"], ["bogus"],
    ["bogus", "-h"], ["-h", "bogus"], ["bogus", "x", "-h"], ["-1"],
    ["iso", "a.iso", "-1"], ["iso", "-1"], ["-1", "a.iso"], ["-1.5"],
    ["iso", "-1.5"], ["-.5"], ["iso", "-.5"], ["-12a"], ["-1x"],
    ["-."], ["iso", "-."], ["--1"], ["-="], ["--="], ["--=x"], ["---"],
    ["--j"], ["--j", "iso", "a.iso"], ["--q", "iso", "a.iso"],
    ["--quiet=x", "iso", "a"], ["--bogus=1", "iso", "a.iso"],
    ["--bogus=1"], ["iso", "a.iso", "--bogus=1"],
    ["iso", "--json", "--", "a.iso"], ["iso", "-q", "--", "a.iso"],
    ["--json", "--", "iso", "a.iso"], ["iso", "a.iso", "--", "--json"],
    ["--", "--", "a"], ["iso", "a.iso", "--", "--"], ["--he=x"],
    ["--h=x"], ["--jso=x", "iso", "a"], ["--js=x", "iso", "a"],
    ["--qui=x", "iso", "a"], ["-q=x", "iso", "a"], ["-hq=x"], ["-qh=x"],
    ["-hxq"], ["--", "iso", "a.iso"], ["iso", "--", "a.iso"],
    ["iso", "a.iso", "--"], ["iso", "a.iso", "--", "x"], ["--", "-h"],
    ["--", "iso", "-h"], ["iso", "--", "-h"], ["iso", "--", "--help"],
    ["efiboot", "-q"], ["--help", "bogus"], ["bogus", "--help"],
    ["ISO"], ["isoo"], ["imgg"], ["autoo"], ["efibootx"], ["eflboot"],
    ["auo"], ["imgo"], ["iso1"], ["xiso"], ["IS"], ["AUTO"], ["auto1"],
    ["ef"], ["AUTO", "a.iso"], ["iso", "a.iso", "-qx"],
    ["iso", "-q", "a.iso"], ["iso", "--json", "a.iso"],
    ["--json", "iso", "a.iso"], ["-q", "iso", "a.iso"],
    ["iso", "a.iso", "--json"], ["iso", "a.iso", "-q"],
    ["iso", "a.iso", "--quiet"], ["--json", "iso"],
    ["iso", "a.iso", "extra1", "extra2"],
    ["iso", "a.iso", "--bogus", "--bogus2"], ["-qq", "iso", "a"],
    ["-qqq", "iso", "a"], ["auto", "x.IMG"], ["auto", "x.Img"],
    ["auto", "x.imgx"], ["auto", ".img"], ["iso", "--", "--"],
    ["img", "a.img", "extra1"],
]


def _ascii_json(data):
    """Python writes non-ASCII JSON text as \\uXXXX, Denim as UTF-8: same value."""
    return "".join(c if ord(c) < 128 else "\\u%04x" % ord(c)
                   for c in data.decode("utf-8")).encode()


def _heading(text):
    """Python before 3.10 titled this help section "optional arguments:"."""
    return text.replace(b"optional arguments:", b"options:")


class VerifyProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "verify-proto")
        subprocess.run([_denim_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(os.path.join(PROTO_PKG, "out"), ignore_errors=True)
        cls.fix = os.path.join(cls.tmp.name, "fix")
        os.makedirs(cls.fix)
        cls.counter = 0

        def w(rel, data):
            p = os.path.join(cls.fix, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as fh:
                fh.write(data)
            return p

        stub = os.path.join(cls.fix, "stubroot")
        w("stubroot/BOOT/BOOTSTUB.BIN", b"\xfa\xf4" + b"\0" * 2046)
        w("stubroot/README.TXT", b"hello\n")
        w("bigroot/BIG.BIN", b"B" * 9000)
        w("bigroot/README.TXT", b"hello\n")
        w("efiroot/EFI/BOOT/BOOTX64.EFI", pe_bytes())
        w("efiroot/EFI/BOOT/BOOTAA64.EFI", pe_bytes(machine=0x8664))
        w("x64root/EFI/BOOT/BOOTX64.EFI", pe_bytes())
        w("x64root/README.TXT", b"x\n")
        w("kroot/EFI/BOOT/BOOTX64.EFI", pe_bytes())
        w("kroot/EFI/KERNEL.ELF", elf_bytes())
        w("efikroot/EFI/BOOT/BOOTX64.EFI", pe_bytes())
        w("efikroot/EFI/KERNEL.ELF", elf_bytes())
        w("nobootroot/README.TXT", b"hi\n")
        w("badroot/EFI/BOOT/BOOTX64.EFI", pe_bytes(subsystem=11))
        w("junkroot/EFI/BOOT/BOOTX64.EFI", pe_bytes())
        w("junkroot/EFI/OTHER/EFI/JUNK.EFI", b"not a pe")
        w("junkroot/EFI/NOTES.TXT", b"notes\n")

        def build(args, out_name):
            out = os.path.join(cls.fix, out_name)
            subprocess.run(args + ["-o", out], check=True,
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
            return out

        cls.plain_iso = build([PY, PY_ISO, "build", "--timestamp", "0", stub],
                              "plain.iso")
        cls.bios_iso = build([PY, PY_ISO, "build", "--boot-image",
                              "BOOT/BOOTSTUB.BIN", "--timestamp", "0", stub],
                             "bios.iso")
        cls.stub_img = build([PY, PY_FAT, "build", "--timestamp", "0", stub],
                             "stub.img")
        cls.big_img = build([PY, PY_FAT, "build", "--timestamp", "0",
                             os.path.join(cls.fix, "bigroot")], "big.img")
        cls.kern_img = build([PY, PY_FAT, "build", "--timestamp", "0",
                              os.path.join(cls.fix, "kroot")], "kern.img")
        cls.efiboot_img = build([PY, PY_FAT, "build", "--no-gpt",
                                 "--timestamp", "0",
                                 os.path.join(cls.fix, "efiroot")],
                                "efiboot.img")
        cls.x64_img = build([PY, PY_FAT, "build", "--no-gpt",
                             "--timestamp", "0",
                             os.path.join(cls.fix, "x64root")], "x64.img")
        cls.efikern_img = build([PY, PY_FAT, "build", "--no-gpt",
                                 "--timestamp", "0",
                                 os.path.join(cls.fix, "efikroot")],
                                "efikern.img")
        cls.noboot_img = build([PY, PY_FAT, "build", "--no-gpt",
                                "--timestamp", "0",
                                os.path.join(cls.fix, "nobootroot")],
                               "noboot.img")
        cls.badsub_img = build([PY, PY_FAT, "build", "--no-gpt",
                                "--timestamp", "0",
                                os.path.join(cls.fix, "badroot")],
                               "badsub.img")
        cls.junk_img = build([PY, PY_FAT, "build", "--no-gpt",
                              "--timestamp", "0",
                              os.path.join(cls.fix, "junkroot")],
                             "junk.img")
        stage = os.path.join(cls.fix, "efistage")
        shutil.copytree(stub, stage)
        shutil.copy(cls.efiboot_img, os.path.join(stage, "EFIIMAGE.IMG"))
        cls.uefi_iso = build([PY, PY_ISO, "build", "--efi-image",
                              "EFIIMAGE.IMG", "--timestamp", "0", stage],
                             "uefi.iso")
        cls.both_iso = build([PY, PY_ISO, "build", "--boot-image",
                              "BOOT/BOOTSTUB.BIN", "--efi-image",
                              "EFIIMAGE.IMG", "--timestamp", "0", stage],
                             "both.iso")
        bare_stage = os.path.join(cls.fix, "barestage")
        os.makedirs(os.path.join(bare_stage, "BOOT"), exist_ok=True)
        shutil.copy(os.path.join(cls.fix, "efiroot/EFI/BOOT/BOOTX64.EFI"),
                    os.path.join(bare_stage, "BOOTX64.EFI"))
        with open(os.path.join(bare_stage, "BOOT/BOOTSTUB.BIN"), "wb") as fh:
            fh.write(b"\xfa\xf4" + b"\0" * 2046)
        cls.bare_iso = build([PY, PY_ISO, "build", "--efi-image",
                              "BOOTX64.EFI", "--timestamp", "0", bare_stage],
                             "bare.iso")
        ek_stage = os.path.join(cls.fix, "ekstage")
        shutil.copytree(stub, ek_stage)
        shutil.copy(cls.efikern_img, os.path.join(ek_stage, "EFIIMAGE.IMG"))
        cls.efikern_iso = build([PY, PY_ISO, "build", "--efi-image",
                                 "EFIIMAGE.IMG", "--timestamp", "0", ek_stage],
                                "efikern.iso")
        nb_stage = os.path.join(cls.fix, "nbstage")
        shutil.copytree(stub, nb_stage)
        shutil.copy(cls.noboot_img, os.path.join(nb_stage, "EFIIMAGE.IMG"))
        cls.noboot_iso = build([PY, PY_ISO, "build", "--efi-image",
                                "EFIIMAGE.IMG", "--timestamp", "0", nb_stage],
                               "noboot.iso")

    def _write(self, name, data):
        self.counter += 1
        path = os.path.join(self.tmp.name, "mut%d_%s" % (self.counter, name))
        with open(path, "wb") as fh:
            fh.write(bytes(data))
        return path

    def _run_both(self, args):
        a = subprocess.run([PY, PY_VERIFY] + args, capture_output=True,
                           cwd=self.tmp.name)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           cwd=self.tmp.name)
        out = _ascii_json(b.stdout) if "--json" in args else b.stdout
        self.assertEqual((a.returncode, _heading(a.stdout), a.stderr),
                         (b.returncode, _heading(out), b.stderr), args)
        return a

    def _mut(self, base_path, name, fn, kind):
        data = bytearray(_slurp(base_path))
        fn(data)
        p = self._write(name, data)
        self._run_both([kind, p])
        self._run_both([kind, p, "--json"])
        return p

    def _catalog(self, data):
        for s in range(16, len(data) // 2048):
            if data[s * 2048] == 0:
                return struct.unpack_from("<I", data, s * 2048 + 71)[0]
        raise AssertionError("no boot record")

    def test_usage_sweep(self):
        for c in USAGE_CASES:
            self._run_both(c)

    def test_valid_iso(self):
        for p in (self.plain_iso, self.bios_iso):
            self._run_both(["iso", p])
            self._run_both(["iso", p, "--json"])
            self._run_both(["iso", p, "-q"])
            self._run_both(["auto", p])
        self._run_both(["iso", self.plain_iso, "--quiet"])

    def test_valid_uefi_iso_and_efiboot(self):
        for p in (self.uefi_iso, self.both_iso, self.efikern_iso):
            self._run_both(["iso", p])
            self._run_both(["iso", p, "--json"])
        for p in (self.efiboot_img, self.x64_img, self.efikern_img,
                  self.junk_img):
            self._run_both(["efiboot", p])
            self._run_both(["efiboot", p, "--json"])
            self._run_both(["efiboot", p, "-q"])

    def test_valid_img(self):
        for p in (self.stub_img, self.kern_img):
            self._run_both(["img", p])
            self._run_both(["img", p, "--json"])
            self._run_both(["img", p, "-q"])
            self._run_both(["auto", p])
        upper = self._write("UPPER.IMG", _slurp(self.stub_img))
        self._run_both(["auto", upper])

    def test_iso_mutations(self):
        iso = self.plain_iso

        def m_volbe(d):
            struct.pack_into(">I", d, 16 * 2048 + 84, 998)

        def m_blockbe(d):
            struct.pack_into(">H", d, 16 * 2048 + 130, 999)

        def m_vdlost(d):
            d[17 * 2048 + 1] = ord("Z")

        def m_volid(d):
            d[16 * 2048 + 40:16 * 2048 + 72] = b"A\x80\xff\"B C" + b" " * 25

        cases = [
            ("t.iso", lambda d: d.__delitem__(slice(100, None))),
            ("e.iso", lambda d: d.__delitem__(slice(None))),
            ("nm.iso", lambda d: d.extend(b"x")),
            ("pt.iso", lambda d: d.__setitem__(16 * 2048, 2)),
            ("pid.iso", lambda d: d.__setitem__(16 * 2048 + 1, ord("X"))),
            ("pid2.iso", lambda d: d.__setitem__(
                slice(16 * 2048 + 1, 16 * 2048 + 6), b"XX\x80\xff\x01")),
            ("pv.iso", lambda d: d.__setitem__(16 * 2048 + 6, 2)),
            ("vs.iso", lambda d: (struct.pack_into("<I", d, 16 * 2048 + 80, 999),
                                  struct.pack_into(">I", d, 16 * 2048 + 84, 999))),
            ("vsbe.iso", m_volbe),
            ("bs.iso", lambda d: (struct.pack_into("<H", d, 16 * 2048 + 128, 1024),
                                  struct.pack_into(">H", d, 16 * 2048 + 130, 1024))),
            ("bsbe.iso", m_blockbe),
            ("p0.iso", lambda d: (struct.pack_into("<I", d, 16 * 2048 + 132, 0),
                                  struct.pack_into(">I", d, 16 * 2048 + 136, 0))),
            ("pl.iso", lambda d: struct.pack_into("<I", d, 16 * 2048 + 140, 99999)),
            ("pm.iso", lambda d: struct.pack_into(">I", d, 16 * 2048 + 148, 99999)),
            ("rd.iso", lambda d: d.__setitem__(16 * 2048 + 156 + 25, 0)),
            ("rl.iso", lambda d: d.__setitem__(16 * 2048 + 156, 20)),
            ("vd.iso", m_vdlost),
            ("volid.iso", m_volid),
        ]
        for name, fn in cases:
            self._mut(iso, name, fn, "iso")

    def test_eltorito_mutations(self):
        bios = self.bios_iso

        def cat_fn(mut):
            def go(d):
                mut(d, self._catalog(d))
            return go

        def m_catid(d, c):
            d[c * 2048] = 0x02

        def m_catkey(d, c):
            d[c * 2048 + 30] = 0

        def m_catcrc(d, c):
            d[c * 2048 + 2] ^= 0xFF

        def m_catout(d, c):
            for s in range(16, len(d) // 2048):
                if d[s * 2048] == 0:
                    struct.pack_into("<I", d, s * 2048 + 71, 99999)

        def m_load0(d, c):
            struct.pack_into("<H", d, c * 2048 + 32 + 6, 0)

        def m_loadpast(d, c):
            struct.pack_into("<I", d, c * 2048 + 32 + 8, 99999)

        def m_media(d, c):
            d[c * 2048 + 33] = 2

        def m_seg(d, c):
            struct.pack_into("<H", d, c * 2048 + 32 + 2, 0x1234)

        def m_noentries(d, c):
            for i in range(32, 64):
                d[c * 2048 + i] = 0

        def m_bootrec(d, c):
            for s in range(16, len(d) // 2048):
                if d[s * 2048] == 0:
                    d[s * 2048 + 7:s * 2048 + 39] = b"BAD" + b"\0" * 29

        for name, fn in [("ci.iso", m_catid), ("ck.iso", m_catkey),
                         ("cc.iso", m_catcrc), ("co.iso", m_catout),
                         ("l0.iso", m_load0), ("lp.iso", m_loadpast),
                         ("md.iso", m_media), ("sg.iso", m_seg),
                         ("ne.iso", m_noentries), ("br.iso", m_bootrec)]:
            self._mut(bios, name, cat_fn(fn), "iso")
        self._run_both(["iso", self.bare_iso])
        self._run_both(["iso", self.bare_iso, "--json"])
        self._run_both(["iso", self.noboot_iso])

        def m_uefi_small(d):
            c = self._catalog(d)
            pos = 64
            while pos + 32 <= 2048:
                hdr = d[c * 2048 + pos:c * 2048 + pos + 32]
                if not any(hdr) or hdr[0] not in (0x90, 0x91):
                    break
                cnt = struct.unpack_from("<H", hdr, 2)[0]
                pos += 32
                for _ in range(cnt):
                    struct.pack_into("<H", d, c * 2048 + pos + 6, 1)
                    pos += 32
                if hdr[0] == 0x91:
                    break

        def m_uefi_wrong(d):
            c = self._catalog(d)
            pos = 64
            while pos + 32 <= 2048:
                hdr = d[c * 2048 + pos:c * 2048 + pos + 32]
                if not any(hdr) or hdr[0] not in (0x90, 0x91):
                    break
                cnt = struct.unpack_from("<H", hdr, 2)[0]
                pos += 32
                for _ in range(cnt):
                    struct.pack_into("<I", d, c * 2048 + pos + 8, 8216)
                    pos += 32
                if hdr[0] == 0x91:
                    break

        self._mut(self.uefi_iso, "us.iso", m_uefi_small, "iso")
        self._mut(self.uefi_iso, "uw.iso", m_uefi_wrong, "iso")

    def test_gpt_mutations(self):
        img = self.stub_img

        def m_rev(d):
            struct.pack_into("<I", d, 512 + 8, 0x20000)
            crc_gpt(d, 512)

        def m_size(d):
            struct.pack_into("<I", d, 512 + 12, 50)
            crc_gpt(d, 512)

        def m_entrysize(d):
            struct.pack_into("<I", d, 512 + 84, 64)
            crc_gpt(d, 512)

        def m_entrycount(d):
            struct.pack_into("<I", d, 512 + 80, 64)
            crc_gpt(d, 512)

        def m_first(d):
            struct.pack_into("<Q", d, 512 + 40, 2)
            crc_gpt(d, 512)

        def m_curr(d):
            struct.pack_into("<Q", d, 512 + 24, 9)
            crc_gpt(d, 512)

        def m_back(d):
            struct.pack_into("<Q", d, 512 + 32, 9)
            crc_gpt(d, 512)

        def m_entrunc(d):
            struct.pack_into("<Q", d, 512 + 72, 99999)
            crc_gpt(d, 512)

        def m_backupcurr(d):
            bo = (len(d) // 512 - 1) * 512
            struct.pack_into("<Q", d, bo + 24, 9)
            crc_gpt(d, bo)

        def m_backupback(d):
            bo = (len(d) // 512 - 1) * 512
            struct.pack_into("<Q", d, bo + 32, 9)
            crc_gpt(d, bo)

        def m_backupcrc(d):
            bo = (len(d) // 512 - 1) * 512
            struct.pack_into("<I", d, bo + 88, 123)
            crc_gpt(d, bo)

        def m_backupentcrc(d):
            bo = (len(d) // 512 - 1) * 512
            blo = struct.unpack_from("<Q", d, bo + 72)[0] * 512
            d[blo] ^= 1

        def part_mut(fn):
            def go(d):
                elo = struct.unpack_from("<Q", d, 512 + 72)[0] * 512
                fn(d, elo)
                fix_gpt_both(d)
            return go

        def m_partrange(d, elo):
            struct.pack_into("<Q", d, elo + 32, 1)

        def m_partend(d, elo):
            s = struct.unpack_from("<Q", d, elo + 32)[0]
            struct.pack_into("<Q", d, elo + 40, s - 1)

        def m_partpast(d, elo):
            struct.pack_into("<Q", d, elo + 40, 999999)

        def m_nopart(d, elo):
            for i in range(16):
                d[elo + i] = 0

        def m_noesp(d, elo):
            d[elo] = 0xFF

        cases = [
            ("gt.img", lambda d: d.__delitem__(slice(1000, None))),
            ("ge.img", lambda d: d.__delitem__(slice(None))),
            ("gnm.img", lambda d: d.extend(b"x")),
            ("gms.img", lambda d: d.__setitem__(510, 0)),
            ("gnp.img", lambda d: d.__setitem__(446 + 4, 0x83)),
            ("gps.img", lambda d: struct.pack_into("<I", d, 446 + 8, 2)),
            ("gpc.img", lambda d: struct.pack_into("<I", d, 446 + 12, 12345)),
            ("ggs.img", lambda d: d.__setitem__(512, ord("X"))),
            ("grv.img", m_rev), ("gsz.img", m_size),
            ("gcrc.img", lambda d: d.__setitem__(512 + 20, d[512 + 20] ^ 1)),
            ("ges.img", m_entrysize), ("gec.img", m_entrycount),
            ("gfi.img", m_first), ("gcu.img", m_curr), ("gba.img", m_back),
            ("gtr.img", m_entrunc),
            ("gbc.img", m_backupcurr), ("gbb.img", m_backupback),
            ("gbd.img", m_backupcrc),
            ("gpr.img", part_mut(m_partrange)),
            ("gpe.img", part_mut(m_partend)),
            ("gpp.img", part_mut(m_partpast)),
            ("gnpt.img", part_mut(m_nopart)),
            ("gnesp.img", part_mut(m_noesp)),
            ("gbec.img", m_backupentcrc),
        ]
        for name, fn in cases:
            self._mut(img, name, fn, "img")

        def m_entriescrc(d):
            elo = struct.unpack_from("<Q", d, 512 + 72)[0] * 512
            d[elo] ^= 1

        self._mut(img, "gecrc.img", m_entriescrc, "img")

    def test_fat_mutations(self):
        efi = self.x64_img

        def m_bps(d):
            struct.pack_into("<H", d, 11, 1024)

        def m_totalbig(d):
            struct.pack_into("<H", d, 19, 0)
            struct.pack_into("<I", d, 32, 999999999)

        def m_clusters(d):
            struct.pack_into("<H", d, 19, 0)
            struct.pack_into("<I", d, 32, 2000)

        cases = [
            ("fe.img", lambda d: d.__delitem__(slice(None))),
            ("ft.img", lambda d: d.__delitem__(slice(100, None))),
            ("fs.img", lambda d: d.__setitem__(510, 0)),
            ("fb.img", m_bps),
            ("fsp.img", lambda d: d.__setitem__(13, 3)),
            ("fsp0.img", lambda d: d.__setitem__(13, 0)),
            ("ft0.img", lambda d: (struct.pack_into("<H", d, 19, 0),
                                   struct.pack_into("<I", d, 32, 0))),
            ("ftb.img", m_totalbig),
            ("fr0.img", lambda d: struct.pack_into("<H", d, 14, 0)),
            ("fn0.img", lambda d: d.__setitem__(16, 0)),
            ("ff0.img", lambda d: struct.pack_into("<H", d, 22, 0)),
            ("fc.img", m_clusters),
        ]
        for name, fn in cases:
            self._mut(efi, name, fn, "efiboot")
        # ESP label wording via GPT image: flip ESP boot-sector signature.
        def m_espsig(d):
            elo = struct.unpack_from("<Q", d, 512 + 72)[0] * 512
            start = struct.unpack_from("<Q", d, elo + 32)[0] * 512
            d[start + 510] = 0

        self._mut(self.stub_img, "espsig.img", m_espsig, "img")

    def test_payload_mutations(self):
        self._run_both(["efiboot", self.noboot_img])
        self._run_both(["efiboot", self.badsub_img])
        self._run_both(["efiboot", self.badsub_img, "--json"])

        def m_mz(d):
            i = bytes(d).find(b"MZ")
            d[i] = 0

        def m_subsys11(d):
            i = bytes(d).find(b"PE\0\0")
            struct.pack_into("<H", d, i + 4 + 20 + 68, 11)

        def m_subsys3(d):
            i = bytes(d).find(b"PE\0\0")
            struct.pack_into("<H", d, i + 4 + 20 + 68, 3)

        def m_machine_i386(d):
            i = bytes(d).find(b"PE\0\0")
            struct.pack_into("<H", d, i + 4, 0x014C)

        self._mut(self.x64_img, "pmz.img", m_mz, "efiboot")
        self._mut(self.x64_img, "ps11.img", m_subsys11, "efiboot")
        self._mut(self.x64_img, "ps3.img", m_subsys3, "efiboot")
        self._mut(self.x64_img, "pmi.img", m_machine_i386, "efiboot")

    def test_kernel_mutations(self):
        kern = self.kern_img

        def elf_off(d):
            i = bytes(d).find(b"\x7fELF")
            assert i > 0
            return i

        def m_class(d):
            d[elf_off(d) + 4] = 1

        def m_magic(d):
            d[elf_off(d)] = 0

        def m_vaddr(d):
            struct.pack_into("<Q", d, elf_off(d) + 64 + 16, 0x1000)

        def m_etype(d):
            struct.pack_into("<H", d, elf_off(d) + 16, 3)

        def m_machine(d):
            struct.pack_into("<H", d, elf_off(d) + 18, 0x28)

        def m_entry(d):
            struct.pack_into("<Q", d, elf_off(d) + 24, 0x200000)

        def m_memlt(d):
            struct.pack_into("<Q", d, elf_off(d) + 64 + 40, 0x10)

        def m_fileszpast(d):
            struct.pack_into("<Q", d, elf_off(d) + 64 + 32, 0x80000000)

        def m_maxend(d):
            struct.pack_into("<Q", d, elf_off(d) + 64 + 40, 0x100000000)

        def m_noload(d):
            struct.pack_into("<I", d, elf_off(d) + 64, 4)

        def m_dyn(d):
            struct.pack_into("<I", d, elf_off(d) + 64, 6)

        def m_overlap(d):
            i = elf_off(d)
            struct.pack_into("<H", d, i + 56, 2)
            struct.pack_into("<IIQQQQQQ", d, i + 64 + 56, 1, 5, 0, 0x100800,
                             0x100800, 0x100, 0x1000, 0x1000)

        def m_phoff(d):
            struct.pack_into("<Q", d, elf_off(d) + 32, 0x80000000)

        def m_phentsize(d):
            struct.pack_into("<H", d, elf_off(d) + 54, 40)

        for name, fn in [("kc.img", m_class), ("km.img", m_magic),
                         ("kv.img", m_vaddr), ("ke.img", m_etype),
                         ("kma.img", m_machine), ("ken.img", m_entry),
                         ("kml.img", m_memlt), ("kfp.img", m_fileszpast),
                         ("kmx.img", m_maxend), ("knl.img", m_noload),
                         ("kdy.img", m_dyn), ("kov.img", m_overlap),
                         ("kpo.img", m_phoff), ("kpe.img", m_phentsize)]:
            self._mut(kern, name, fn, "img")

    def test_io_errors(self):
        self._run_both(["iso", "/nonexistent/x.iso"])
        self._run_both(["iso", "/nonexistent/x.iso", "--json"])
        self._run_both(["img", "/nonexistent/x.img"])
        self._run_both(["efiboot", "/nonexistent/x.img"])
        self._run_both(["auto", "/nonexistent/x.IMG"])
        self._run_both(["iso", self.fix])
        self._run_both(["img", self.fix])
        self._run_both(["iso", ""])
        self._run_both(["iso", "x" * 300])
        self._run_both(["iso", "/tmp/" + "y" * 300 + "/z.iso"])
        p = self._write("noperm.iso", b"data")
        os.chmod(p, 0o000)
        try:
            self._run_both(["iso", p])
            self._run_both(["iso", p, "--json"])
        finally:
            os.chmod(p, 0o644)
        self._run_both(["iso", "/tmp/a'b\"c\\d\x7f\x80.iso"])

    def test_wrong_kind_and_auto(self):
        self._run_both(["iso", self.stub_img])
        self._run_both(["img", self.plain_iso])
        self._run_both(["efiboot", self.stub_img])
        self._run_both(["iso", self.efiboot_img])
        self._run_both(["img", self.efiboot_img])
        self._run_both(["auto", self.stub_img])
        self._run_both(["auto", self.plain_iso])
        upper = self._write("A.IMG", _slurp(self.stub_img))
        self._run_both(["auto", upper])
        mixed = self._write("B.Img", _slurp(self.stub_img))
        self._run_both(["auto", mixed])
        noext = self._write("noext", _slurp(self.plain_iso))
        self._run_both(["auto", noext])

    def _esp_offset(self, d):
        elo = struct.unpack_from("<Q", d, 512 + 72)[0] * 512
        return struct.unpack_from("<Q", d, elo + 32)[0] * 512

    def _fat_root_entry(self, d, base, short11):
        bps = struct.unpack_from("<H", d, base + 11)[0]
        res = struct.unpack_from("<H", d, base + 14)[0]
        nf = d[base + 16]
        fsec = struct.unpack_from("<H", d, base + 22)[0]
        rent = struct.unpack_from("<H", d, base + 17)[0]
        root_off = base + (res + nf * fsec) * bps
        rootsec = (rent * 32 + 511) // 512
        for pos in range(root_off, root_off + rootsec * bps, 32):
            if d[pos] == 0:
                break
            if bytes(d[pos:pos + 11]) == short11:
                return pos, res * bps + base
        raise AssertionError("entry not found")

    def test_fat_chain_mutations(self):
        def m_free(d):
            base = self._esp_offset(d)
            pos, fat_off = self._fat_root_entry(d, base, b"README  TXT")
            cl = struct.unpack_from("<H", d, pos + 26)[0]
            struct.pack_into("<H", d, fat_off + cl * 2, 0)

        def m_loop(d):
            base = self._esp_offset(d)
            pos, fat_off = self._fat_root_entry(d, base, b"BIG     BIN")
            cl = struct.unpack_from("<H", d, pos + 26)[0]
            struct.pack_into("<H", d, fat_off + cl * 2, cl)

        def m_outside(d):
            base = self._esp_offset(d)
            pos, fat_off = self._fat_root_entry(d, base, b"BIG     BIN")
            cl = struct.unpack_from("<H", d, pos + 26)[0]
            struct.pack_into("<H", d, fat_off + cl * 2, 99999 & 0xFFFF)

        self._mut(self.big_img, "cf.img", m_free, "img")
        self._mut(self.big_img, "cl.img", m_loop, "img")
        self._mut(self.big_img, "co.img", m_outside, "img")

    def test_iso_walk_mutations(self):
        def root_child(d, ident):
            pvd = 16 * 2048
            extent = struct.unpack_from("<I", d, pvd + 156 + 2)[0]
            size = struct.unpack_from("<I", d, pvd + 156 + 10)[0]
            base = extent * 2048
            pos = 0
            while pos < size:
                ln = d[base + pos]
                if ln == 0:
                    pos = (pos // 2048 + 1) * 2048
                    continue
                idlen = d[base + pos + 32]
                name = bytes(d[base + pos + 33:base + pos + 33 + idlen])
                if name == ident:
                    return base + pos
                pos += ln
            raise AssertionError("child not found")

        def m_childflags(d):
            off = root_child(d, b"README.TXT;1")
            d[off + 25] |= 0x10

        def m_childextent(d):
            off = root_child(d, b"BOOT")
            struct.pack_into("<I", d, off + 2, 99999)
            struct.pack_into(">I", d, off + 6, 99999)

        self._mut(self.plain_iso, "wf.iso", m_childflags, "iso")
        self._mut(self.plain_iso, "we.iso", m_childextent, "iso")

    def test_invalid_utf8_argv(self):
        a = subprocess.run([PY, PY_VERIFY, b"iso", b"out/inv/bad\xff.iso"],
                           capture_output=True, cwd=self.tmp.name)
        b = subprocess.run([self.bin, b"iso", b"out/inv/bad\xff.iso"],
                           capture_output=True, cwd=self.tmp.name)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))

    def test_fat_dir_oob_divergence(self):
        # Python raises an uncaught IndexError (traceback, rc 1) for a
        # subdirectory cluster outside the FAT; the proto port prints a
        # one-line VERIFY FAIL (documented divergence, feedback P10).
        data = bytearray(_slurp(self.junk_img))
        # Locate the EFI directory entry cluster in the root directory:
        # root dir follows reserved+FATs; walk entries for attr 0x10.
        bps = struct.unpack_from("<H", data, 11)[0]
        res = struct.unpack_from("<H", data, 14)[0]
        nf = data[16]
        fsec = struct.unpack_from("<H", data, 22)[0]
        rent = struct.unpack_from("<H", data, 17)[0]
        root_off = (res + nf * fsec) * bps
        rootsec = (rent * 32 + 511) // 512
        found = None
        for pos in range(root_off, root_off + rootsec * bps, 32):
            if data[pos] == 0:
                break
            if data[pos + 11] & 0x10:
                found = pos
                break
        self.assertIsNotNone(found)
        efi_cluster = struct.unpack_from("<H", data, found + 26)[0]
        fat_off = res * bps
        struct.pack_into("<H", data, fat_off + efi_cluster * 2, 9999)
        p = self._write("diroob.img", data)
        a = subprocess.run([PY, PY_VERIFY, "efiboot", p],
                           capture_output=True, cwd=self.tmp.name)
        b = subprocess.run([self.bin, "efiboot", p],
                           capture_output=True, cwd=self.tmp.name)
        self.assertEqual(a.returncode, 1)
        self.assertIn(b"Traceback", a.stderr)
        self.assertEqual(b.returncode, 1)
        self.assertTrue(b.stdout.startswith(b"VERIFY FAIL: "))
        self.assertEqual(b.stderr, b"")


if __name__ == "__main__":
    unittest.main()
