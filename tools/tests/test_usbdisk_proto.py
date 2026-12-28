#!/usr/bin/env python3
"""Host-only parity cases for tools/image/usbdisk against usbdisk.py.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P11):
- Python uncaught tracebacks (struct.error, OverflowError) become one-line
  `usbdisk: ...` rc 1 messages (last line text preserved where applicable).
- Sequential zero-writing instead of sparse truncate: file contents are
  identical, disk usage/time differ on huge images.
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
PY_USB = os.path.join(ROOT, "image", "usbdisk.py")
PROTO_PKG = os.path.join(ROOT, "image", "usbdisk")
ENV = dict(os.environ, COLUMNS="80", SOURCE_DATE_EPOCH="0", TZ="UTC")

USAGE_CASES = [
    [], ["-h"], ["--help"], ["--h"], ["--he"], ["-hx"], ["-xh"], ["-h=x"],
    ["--help=foo"], ["--help="], ["--bogus"], ["--bogus", "-h"], ["-x"],
    ["bogus"], ["buil"], ["verif"], ["readx"], ["BUILD"], ["-1"], ["-"],
    [""], ["--"], ["--", "build"], ["--", "-h"], ["--", "--"], ["-hh"],
    ["build", "-h"], ["build", "--help"], ["build", "--h"], ["build", "-hh"],
    ["build"], ["build", "--bogus"], ["build", "-x"], ["build", "-="],
    ["build", "--="], ["build", "--esp-dir", "x"],
    ["build", "--esp-dir", "x", "--root-img", "y"],
    ["build", "--esp-dir="], ["build", "--esp", "x"],
    ["build", "--e", "x"], ["build", "--out", "z"],
    ["build", "positional"],
    ["build", "--loader"], ["build", "--loader", "-h"],
    ["build", "--loader="], ["build", "--ramdisk", "-h"],
    ["build", "--ramdisk=x"], ["build", "--r", "x"],
    ["build", "--l", "x"], ["build", "--lo", "x"],
    ["build", "--extra-mb", "abc", "--esp-dir", "x", "--root-img", "y", "-o", "z"],
    ["build", "--extra-mb=1.5", "--esp-dir", "x", "--root-img", "y", "-o", "z"],
    ["build", "--extra-mb"],
    ["build", "--esp-dir", "x", "--root-img", "y", "-o", "z", "extra"],
    ["verify", "-h"], ["verify", "--help"], ["verify"], ["verify", "a", "b"],
    ["verify", "-x"], ["verify", "-="], ["verify", "--="], ["verify", "-h=x"],
    ["verify", "--bogus"], ["verify", "--ver"], ["verify", "--image", "x"],
    ["verify", "img", "--bogus"], ["verify", "--", "-x"],
    ["verify", "img", "--", "extra"], ["verify", "-help"],
    ["read", "-h"], ["read"], ["read", "onlyone"], ["read", "a", "b", "c"],
    ["read", "--", "--", "-x"], ["read", "-hx"],
    ["data", "-h"], ["data"], ["data", "-="], ["data", "--="],
    ["data", "--mb", "abc", "-o", "z"], ["data", "--mb=" , "-o", "z"],
    ["data", "--mb"], ["data", "-o"], ["data", "--file"],
    ["data", "--o", "z"], ["data", "positional", "-o", "z"],
    ["data", "--mb", "-o", "z"],
    ["read-data", "-h"], ["read-data"], ["read-data", "x"],
    ["help"], ["ver"], ["dat"], ["rea"], ["read-dat"],
]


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


def _slurp(path):
    with open(path, "rb") as fh:
        return fh.read()


def _heading(text):
    """Python before 3.10 titled this help section "optional arguments:"."""
    return text.replace(b"optional arguments:", b"options:")


class UsbDiskProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "usbdisk-proto")
        subprocess.run([_denim_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL, env=ENV)
        shutil.rmtree(os.path.join(PROTO_PKG, "out"), ignore_errors=True)
        cls.fix = os.path.join(cls.tmp.name, "fix")
        os.makedirs(cls.fix)
        cls.counter = 0

        def w(rel, data):
            p = os.path.join(cls.fix, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            mode = "wb"
            with open(p, mode) as fh:
                fh.write(data)
            return p

        # ESP trees
        w("esp/EFI/BOOT/BOOTX64.EFI", b"MZBOOT" + b"\0" * 4090)
        w("esp/System/Library/Kernels/kernel", b"KERN" * 1024)
        w("esp/System/Library/Extensions/kext.kext/Contents/Info.plist",
          b"<plist/>\n")
        w("esp/boot-args", b"-v quiet\n")
        w("esp-ram/EFI/BOOT/BOOTX64.EFI", b"MZBOOT" + b"\0" * 4090)
        w("esp-ram/System/Library/Kernels/kernel", b"KERN" * 1024)
        w("esp-ram/boot-args", b"-v rd=md0 quiet\n")
        w("esp2/EFI/BOOT/BOOTX64.EFI", b"MZBOOT" + b"\0" * 100)
        w("esp3/EFI/BOOT/BOOTX64.EFI", b"MZBOOT" + b"\0" * 100)
        w("esp3/boot-args", b"-v quiet\n")
        # bare H+ root (sig at 1024), 4096 bytes
        bare = bytearray(4096)
        bare[1024:1026] = b"H+"
        cls.root_bare = w("root.img", bytes(bare))
        # 0xAF MBR disk wrapping a bare HX volume at sector 2048
        disk = bytearray(512 * (2048 + 8))
        disk[450] = 0xAF
        disk[510:512] = b"\x55\xaa"
        struct.pack_into("<II", disk, 454, 2048, 8)
        disk[2048 * 512 + 1024:2048 * 512 + 1026] = b"HX"
        cls.root_disk = w("disk.img", bytes(disk))
        diskbad = bytearray(disk)
        diskbad[2048 * 512 + 1024:2048 * 512 + 1026] = b"ZZ"
        cls.root_diskbad = w("diskbad.img", bytes(diskbad))
        diskshort = bytearray(disk)
        struct.pack_into("<II", diskshort, 454, 2048, 2048)
        cls.root_diskshort = w("diskshort.img", bytes(diskshort[:512 * 2056]))
        cls.host_txt = w("host.txt", b"hello-data\n")

    def _esp(self, name="esp"):
        return os.path.join(self.fix, name)

    def _run_both(self, args, env=None):
        e = dict(ENV)
        if env:
            e.update(env)
        a = subprocess.run([PY, PY_USB] + args, capture_output=True,
                           cwd=self.tmp.name, env=e)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           cwd=self.tmp.name, env=e)
        self.assertEqual((a.returncode, _heading(a.stdout), a.stderr),
                         (b.returncode, _heading(b.stdout), b.stderr), args)
        return a

    def _run_traceback_both(self, args):
        """Python traceback -> proto one-line: rc/stdout equal, proto stderr
        is one line equal to python's last stderr line (minus prefix)."""
        a = subprocess.run([PY, PY_USB] + args, capture_output=True,
                           cwd=self.tmp.name, env=ENV)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           cwd=self.tmp.name, env=ENV)
        self.assertEqual(a.returncode, b.returncode, args)
        self.assertEqual(a.stdout, b.stdout, args)
        last = a.stderr.decode("utf-8", "replace").strip().splitlines()
        self.assertTrue(last, args)
        want = "usbdisk: " + last[-1] + "\n"
        self.assertEqual(b.stderr.decode("utf-8", "replace"), want, args)
        return a

    def _build_both(self, esp_name, root, out_name, extra=None):
        """Build with python then proto into the same relative out path;
        assert stdout equal and file bytes identical (when rc=0)."""
        args = ["build", "--esp-dir", self._esp(esp_name),
                "--root-img", root, "-o", out_name]
        if extra:
            args[1:1] = extra
        a = subprocess.run([PY, PY_USB] + args, capture_output=True,
                           cwd=self.tmp.name, env=ENV)
        pa = os.path.join(self.tmp.name, out_name)
        abytes = _slurp(pa) if os.path.exists(pa) else None
        if abytes is not None:
            os.unlink(pa)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           cwd=self.tmp.name, env=ENV)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        if a.returncode == 0:
            self.assertEqual(abytes, _slurp(pa), args)
            return pa
        self.assertIsNone(abytes, args)
        return None

    def test_usage_sweep(self):
        for c in USAGE_CASES:
            self._run_both(c)

    def test_build_and_verify_bare(self):
        out = self._build_both("esp", self.root_bare, "usb.img",
                               ["--extra-mb=-60"])
        self.assertIsNotNone(out)
        self._run_both(["verify", out])
        self._run_both(["read", out, "EFI/BOOT/BOOTX64.EFI"])
        self._run_both(["read", out, "/boot-args"])
        self._run_both(["read", out, "System/Library/Kernels/kernel"])
        self._run_both(["read", out, "nope.txt"])

    def test_build_ramdisk_and_verify(self):
        out = self._build_both("esp-ram", self.root_bare, "usb-ram.img",
                               ["--ramdisk", "--extra-mb=-60"])
        self.assertIsNotNone(out)
        self._run_both(["verify", out])
        self._run_both(["read", out, "ravyn/root.img"])
        # --ramdisk is required for the old layout; default rejects its
        # rd=md0 boot-args unless root.img exists (here it does not exist
        # in the partition-root layout).
        out2 = self._build_both("esp-ram", self.root_bare, "usb-ram2.img",
                                ["--extra-mb=-60"])
        self.assertIsNotNone(out2)
        self._run_both(["verify", out2])

    def test_build_loader_override(self):
        esp4 = os.path.join(self.fix, "esp4")
        os.makedirs(os.path.join(esp4, "EFI/BOOT"), exist_ok=True)
        with open(os.path.join(esp4, "EFI/BOOT/BOOTX64.EFI"), "wb") as fh:
            fh.write(b"OLD" + b"\0" * 100)
        os.makedirs(os.path.join(esp4, "System/Library/Kernels"), exist_ok=True)
        with open(os.path.join(esp4, "System/Library/Kernels/kernel"), "wb") as fh:
            fh.write(b"KERN" * 1024)
        loader = os.path.join(self.fix, "loader.efi")
        with open(loader, "wb") as fh:
            fh.write(b"NEWLOADER" + b"\0" * 200)
        out = self._build_both("esp4", self.root_bare, "usb-loader.img",
                               ["--loader", loader, "--extra-mb=-60"])
        self.assertIsNotNone(out)
        self._run_both(["verify", out])
        self._run_both(["read", out, "EFI/BOOT/BOOTX64.EFI"])

    def test_build_default_extra_mb(self):
        out = self._build_both("esp", self.root_bare, "usb-default.img")
        self.assertIsNotNone(out)
        self._run_both(["verify", out])

    def test_build_af_disk_extracts(self):
        out = self._build_both("esp", self.root_disk, "usb2.img",
                               ["--extra-mb=-60"])
        self.assertIsNotNone(out)
        self.assertFalse(os.path.exists(os.path.join(self.tmp.name,
                                                     "root.hfs")))
        self._run_both(["verify", out])

    def test_build_errors(self):
        missing_esp = os.path.join(self.fix, "noesp")
        missing_root = os.path.join(self.fix, "noroot.img")
        self._run_both(["build", "--esp-dir", missing_esp,
                        "--root-img", missing_root, "-o", "o1.img"])
        self._run_both(["build", "--esp-dir", missing_esp,
                        "--root-img", self.root_bare, "-o", "o2.img"])
        # esp dir exists but no BOOTX64
        os.makedirs(os.path.join(self.fix, "emptyesp"), exist_ok=True)
        self._run_both(["build", "--esp-dir", self._esp("emptyesp"),
                        "--root-img", self.root_bare, "-o", "o3.img"])
        # root neither bare nor 0xAF
        junk = os.path.join(self.fix, "junk.img")
        with open(junk, "wb") as fh:
            fh.write(b"\0" * 4096)
        self._run_both(["build", "--esp-dir", self._esp(),
                        "--root-img", junk, "-o", "o4.img"])
        # bare but size not multiple of 4096
        odd = bytearray(4095)
        odd[1024:1026] = b"H+"
        oddp = os.path.join(self.fix, "odd.img")
        with open(oddp, "wb") as fh:
            fh.write(bytes(odd))
        self._run_both(["build", "--esp-dir", self._esp(),
                        "--root-img", oddp, "-o", "o5.img"])
        # 0xAF disk, partition has no HFS header
        self._run_both(["build", "--esp-dir", self._esp(),
                        "--root-img", self.root_diskbad, "-o", "o6.img"])
        self.assertTrue(os.path.exists(os.path.join(self.tmp.name,
                                                    "root.hfs")))
        os.unlink(os.path.join(self.tmp.name, "root.hfs"))
        # 0xAF disk, partition runs past EOF
        self._run_both(["build", "--esp-dir", self._esp(),
                        "--root-img", self.root_diskshort, "-o", "o7.img"])
        self.assertTrue(os.path.exists(os.path.join(self.tmp.name,
                                                    "root.hfs")))
        os.unlink(os.path.join(self.tmp.name, "root.hfs"))
        # esp-dir is a file
        self._run_both(["build", "--esp-dir", self.root_bare,
                        "--root-img", self.root_bare, "-o", "o8.img"])
        # --ramdisk still requires a 4096-byte aligned root
        self._run_both(["build", "--ramdisk", "--esp-dir", self._esp("esp-ram"),
                        "--root-img", oddp, "-o", "o8b.img"])
        # explicit loader missing / no EFI/BOOT dir
        self._run_both(["build", "--loader", missing_root,
                        "--esp-dir", self._esp(), "--root-img", self.root_bare,
                        "-o", "o8c.img"])
        noefi = os.path.join(self.fix, "noefi")
        os.makedirs(noefi, exist_ok=True)
        self._run_both(["build", "--esp-dir", noefi,
                        "--root-img", self.root_bare, "-o", "o8d.img"])
        # output into missing directory
        self._run_both(["build", "--esp-dir", self._esp(),
                        "--root-img", self.root_bare,
                        "-o", "nodir/o9.img"])
        # extracted root + esp check fails: root.hfs NOT cleaned (python)
        self._run_both(["build", "--esp-dir", self._esp("emptyesp"),
                        "--root-img", self.root_disk, "-o", "o10.img"])
        self.assertTrue(os.path.exists(os.path.join(self.tmp.name,
                                                    "root.hfs")))
        os.unlink(os.path.join(self.tmp.name, "root.hfs"))

    def test_verify_lacks_and_bootargs(self):
        # minimal esp: only BOOTX64 -> build ok, verify lacks the rest
        out = self._build_both("esp2", self.root_bare, "usb-lacks.img",
                               ["--extra-mb=-60"])
        self.assertIsNotNone(out)
        self._run_both(["verify", out])
        # boot-args without rd=md0
        out3 = self._build_both("esp3", self.root_bare, "usb-ba.img",
                                ["--extra-mb=-60"])
        self.assertIsNotNone(out3)
        self._run_both(["verify", out3])

    def test_verify_root_not_hfs(self):
        out = self._build_both("esp-ram", self.root_bare, "usb-junkroot.img",
                               ["--ramdisk", "--extra-mb=-60"])
        self.assertIsNotNone(out)
        junk = os.path.join(self.fix, "junkroot.bin")
        with open(junk, "wb") as fh:
            fh.write(b"JUNK" * 2048)
        dev = out + "@@1048576"
        subprocess.run(["mcopy", "-o", "-i", dev, junk,
                        "::/ravyn/root.img"], check=True, env=ENV,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self._run_both(["verify", out])

    def test_verify_root_partition_mutations(self):
        out = self._build_both("esp", self.root_bare, "usb-rootmut.img",
                               ["--extra-mb=-60"])
        self.assertIsNotNone(out)
        orig = _slurp(out)
        total = len(orig) // 512

        def fixcrc(d, off):
            raw = bytearray(d[off:off + 92])
            raw[16:20] = b"\0\0\0\0"
            struct.pack_into("<I", d, off + 16,
                             zlib.crc32(bytes(raw)) & 0xFFFFFFFF)

        def sync_entries(d, ent):
            crc = zlib.crc32(bytes(ent)) & 0xFFFFFFFF
            d[1024:1024 + 16384] = ent
            struct.pack_into("<I", d, 512 + 88, crc)
            fixcrc(d, 512)
            be = total * 512 - 512 - 16384
            d[be:be + 16384] = ent
            struct.pack_into("<I", d, (total - 1) * 512 + 88, crc)
            fixcrc(d, (total - 1) * 512)

        def mut_ent(name, fn):
            d = bytearray(orig)
            ent = bytearray(d[1024:1024 + 16384])
            fn(ent)
            sync_entries(d, ent)
            p = os.path.join(self.tmp.name, name)
            with open(p, "wb") as fh:
                fh.write(bytes(d))
            self._run_both(["verify", p])

        # wrong type (swap Apple_HFS GUID byte)
        mut_ent("rm_type.img", lambda e: e.__setitem__(128, e[128] ^ 1))
        # zero unique GUID
        mut_ent("rm_guid0.img", lambda e: e.__setitem__(
            slice(144, 160), b"\0" * 16))
        # same GUID as ESP
        mut_ent("rm_guiddup.img", lambda e: e.__setitem__(
            slice(144, 160), bytes(e[16:32])))
        # wrong name
        mut_ent("rm_name.img", lambda e: e.__setitem__(
            slice(128 + 56, 128 + 68), "WRONGROOT".encode("utf-16-le")))
        # root overlaps ESP: start = 2048
        def m_overlap(e):
            struct.pack_into("<Q", e, 128 + 32, 2048)
        mut_ent("rm_overlap.img", m_overlap)
        # root end before start
        def m_backwards(e):
            struct.pack_into("<Q", e, 128 + 40, 1)
        mut_ent("rm_backwards.img", m_backwards)
        # root extends past last usable LBA
        def m_past(e):
            struct.pack_into("<Q", e, 128 + 40, total)
        mut_ent("rm_past.img", m_past)
        # root HFS header corrupted
        d = bytearray(orig)
        ent = bytes(d[1024:1024 + 16384])
        root_start = struct.unpack_from("<Q", ent, 128 + 32)[0]
        d[root_start * 512 + 1024:root_start * 512 + 1026] = b"ZZ"
        p = os.path.join(self.tmp.name, "rm_hfs.img")
        with open(p, "wb") as fh:
            fh.write(bytes(d))
        self._run_both(["verify", p])
        # partition 2 entirely absent
        d = bytearray(orig)
        ent = bytearray(d[1024:1024 + 16384])
        ent[128:256] = b"\0" * 128
        d[1024:1024 + 16384] = ent
        crc = zlib.crc32(bytes(ent)) & 0xFFFFFFFF
        struct.pack_into("<I", d, 512 + 88, crc)
        fixcrc(d, 512)
        be = total * 512 - 512 - 16384
        d[be:be + 16384] = ent
        struct.pack_into("<I", d, (total - 1) * 512 + 88, crc)
        fixcrc(d, (total - 1) * 512)
        p = os.path.join(self.tmp.name, "rm_absent.img")
        with open(p, "wb") as fh:
            fh.write(bytes(d))
        self._run_both(["verify", p])

    def test_verify_mutations(self):
        out = self._build_both("esp", self.root_bare, "usb-mut.img",
                               ["--extra-mb=-60"])
        self.assertIsNotNone(out)
        orig = _slurp(out)
        total = len(orig) // 512

        def fixcrc(d, off):
            raw = bytearray(d[off:off + 92])
            raw[16:20] = b"\0\0\0\0"
            struct.pack_into("<I", d, off + 16,
                             zlib.crc32(bytes(raw)) & 0xFFFFFFFF)

        def mut(name, fn):
            d = bytearray(orig)
            fn(d)
            p = os.path.join(self.tmp.name, name)
            with open(p, "wb") as fh:
                fh.write(bytes(d))
            self._run_both(["verify", p])

        mut("mm1.img", lambda d: d.__setitem__(slice(510, 512), b"\0\0"))
        mut("mm2.img", lambda d: d.__setitem__(450, 0x0B))
        mut("mm3.img", lambda d: d.__setitem__(512, 0x58))

        def m_prilba(d):
            struct.pack_into("<Q", d, 512 + 24, 9)
            fixcrc(d, 512)
        mut("mm4.img", m_prilba)
        mut("mm5.img", lambda d: d.__setitem__(512 + 20, d[512 + 20] ^ 0xFF))
        mut("mm6.img", lambda d: d.__setitem__((total - 1) * 512, 0x58))

        def m_baklba(d):
            struct.pack_into("<Q", d, (total - 1) * 512 + 24, 7)
            fixcrc(d, (total - 1) * 512)
        mut("mm7.img", m_baklba)

        def m_entcrc(d):
            struct.pack_into("<I", d, 512 + 88, 12345)
            fixcrc(d, 512)
        mut("mm8.img", m_entcrc)

        def m_guid(d):
            d[1024] ^= 0xFF
            ent = bytes(d[1024:1024 + 16384])
            crc = zlib.crc32(ent) & 0xFFFFFFFF
            struct.pack_into("<I", d, 512 + 88, crc)
            fixcrc(d, 512)
            be = total * 512 - 512 - 16384
            d[be:be + 16384] = ent
            struct.pack_into("<I", d, (total - 1) * 512 + 88, crc)
            fixcrc(d, (total - 1) * 512)
        mut("mm9.img", m_guid)

        def m_start(d):
            struct.pack_into("<Q", d, 1024 + 32, 4096)
            ent = bytes(d[1024:1024 + 16384])
            crc = zlib.crc32(ent) & 0xFFFFFFFF
            struct.pack_into("<I", d, 512 + 88, crc)
            fixcrc(d, 512)
            be = total * 512 - 512 - 16384
            d[be:be + 16384] = ent
            struct.pack_into("<I", d, (total - 1) * 512 + 88, crc)
            fixcrc(d, (total - 1) * 512)
        mut("mm10.img", m_start)

    def test_verify_truncated(self):
        out = self._build_both("esp", self.root_bare, "usb-tr.img",
                               ["--extra-mb=-60"])
        self.assertIsNotNone(out)
        orig = _slurp(out)

        def trunc(name, data, traceback=False):
            p = os.path.join(self.tmp.name, name)
            with open(p, "wb") as fh:
                fh.write(data)
            if traceback:
                self._run_traceback_both(["verify", p])
            else:
                self._run_both(["verify", p])

        trunc("t0.img", b"")
        trunc("t100.img", b"\0" * 100)
        trunc("t511.img", b"\0" * 511)
        trunc("t512.img", orig[:512])
        trunc("t1024.img", orig[:1024])
        trunc("tmin.img", orig[:1081343])
        trunc("tmin1.img", orig[:(2048 + 64) * 512])
        trunc("t17408.img", orig[:17408])
        trunc("thalf.img", orig[:len(orig) // 2])
        # crafted: header sig present but header truncated at 600 bytes
        d = bytearray(600)
        d[512:520] = b"EFI PART"
        trunc("t600.img", bytes(d))
        # crafted: header only 8 bytes
        d = bytearray(520)
        d[512:520] = b"EFI PART"
        trunc("t520.img", bytes(d))

    def test_verify_io_errors(self):
        self._run_both(["verify", "/nonexistent/x.img"])
        self._run_both(["verify", ""])
        self._run_both(["verify", self.fix])
        self._run_both(["verify", "./x.img"])
        self._run_both(["verify", "a//b.img"])
        self._run_both(["verify", "//x.img"])
        self._run_both(["verify", "///x.img"])
        self._run_both(["verify", "/"])
        self._run_both(["verify", "x" * 300])
        self._run_both(["read", "/nonexistent/x.img", "foo"])
        self._run_both(["read-data", "/nonexistent/x.img", "foo"])

    def test_data_build_and_read(self):
        def dbuild(args, name):
            a = subprocess.run([PY, PY_USB, "data"] + args, capture_output=True,
                               cwd=self.tmp.name, env=ENV)
            pa = os.path.join(self.tmp.name, name)
            abytes = _slurp(pa) if os.path.exists(pa) else None
            if abytes is not None:
                os.unlink(pa)
            b = subprocess.run([self.bin, "data"] + args, capture_output=True,
                               cwd=self.tmp.name, env=ENV)
            self.assertEqual((a.returncode, a.stdout, a.stderr),
                             (b.returncode, b.stdout, b.stderr), args)
            if a.returncode == 0:
                self.assertEqual(abytes, _slurp(pa), args)
                return pa
            return None

        out = dbuild(["--mb", "8", "--file", self.host_txt + ":kernel.log",
                      "-o", "data.img"], "data.img")
        self.assertIsNotNone(out)
        self._run_both(["read-data", out, "kernel.log"])
        self._run_both(["read-data", out, "/kernel.log"])
        self._run_both(["read-data", out, "missing.log"])
        self.assertIsNotNone(dbuild(["--mb", "0", "-o", "data0.img"],
                                    "data0.img"))
        self.assertIsNotNone(dbuild(["--mb", "8", "-o", "data8.img"],
                                    "data8.img"))
        # errors
        self._run_both(["data", "--mb", "8", "--file", "nocolon",
                        "-o", "derr1.img"])
        self._run_both(["data", "--mb", "8", "--file",
                        "/nonexistent-host:guest.txt", "-o", "derr2.img"])
        self._run_both(["data", "--mb", "8", "--file",
                        self.host_txt + ":logs/kernel.log",
                        "-o", "derr3.img"])
        self._run_both(["data", "--mb", "8", "-o", "nodir/derr4.img"])
        self._run_traceback_both(["data", "--mb", "-1", "-o", "derr5.img"])
        # absurd --mb: both rc1 (python OverflowError vs proto 'I' msg)
        a = subprocess.run([PY, PY_USB, "data", "--mb",
                            "999999999999999999999", "-o", "derr6.img"],
                           capture_output=True, cwd=self.tmp.name, env=ENV)
        b = subprocess.run([self.bin, "data", "--mb",
                            "999999999999999999999", "-o", "derr6.img"],
                           capture_output=True, cwd=self.tmp.name, env=ENV)
        self.assertEqual(1, a.returncode)
        self.assertEqual(1, b.returncode)

    def test_read_missing_and_binary(self):
        out = self._build_both("esp", self.root_bare, "usb-read.img",
                               ["--extra-mb=-60"])
        self.assertIsNotNone(out)
        self._run_both(["read", out, "EFI/BOOT/BOOTX64.EFI"])
        self._run_both(["read", out, "///boot-args"])
        self._run_both(["read", out, ""])
        self._run_both(["read-data", out, "boot-args"])

    def test_build_symlink_in_esp(self):
        # symlink inside esp: tree_bytes skips it; mcopy follows it.
        esp_link = os.path.join(self.fix, "esplink")
        shutil.copytree(self._esp(), esp_link)
        os.symlink("boot-args", os.path.join(esp_link, "link-args"))
        os.symlink("/nonexistent-target-xyz",
                   os.path.join(esp_link, "broken-link"))
        out = "usb-link.img"
        args = ["build", "--esp-dir", esp_link, "--root-img", self.root_bare,
                "-o", out, "--extra-mb=-60"]
        a = subprocess.run([PY, PY_USB] + args, capture_output=True,
                           cwd=self.tmp.name, env=ENV)
        if a.returncode != 0:
            # python tree walk / mcopy may reject broken link: compare rc only
            b = subprocess.run([self.bin] + args, capture_output=True,
                               cwd=self.tmp.name, env=ENV)
            self.assertEqual(a.returncode, b.returncode, args)
            return
        pa = os.path.join(self.tmp.name, out)
        abytes = _slurp(pa)
        os.unlink(pa)
        b = subprocess.run([self.bin] + args, capture_output=True,
                           cwd=self.tmp.name, env=ENV)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), args)
        self.assertEqual(abytes, _slurp(pa), args)


if __name__ == "__main__":
    unittest.main(verbosity=2)
