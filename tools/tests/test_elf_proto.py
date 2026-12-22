"""Host-only parity cases for tools/image/elf against elf.py."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PY = sys.executable
PY_ELF = os.path.join(ROOT, "image", "elf.py")
PROTO_PKG = os.path.join(ROOT, "image", "elf")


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


def phdr(t=1, f=5, off=0x1000, va=0x100000, pa=0, fs=0x100, mz=0x200, al=0x1000):
    return struct.pack("<IIQQQQQQ", t, f, off, va, pa, fs, mz, al)


def elf_bytes(phdrs=(), etype=2, mach=0x3E, entry=0x100080, phoff=64,
              phentsize=56, phnum=None, size=0x2000, ident_class=2,
              ident_data=1, magic=b"\x7fELF"):
    if phnum is None:
        phnum = len(phdrs)
    h = magic + bytes([ident_class, ident_data, 1, 0]) + b"\0" * 8
    h += struct.pack("<HHIQQQIHHHHHH", etype, mach, 1, entry, phoff, 0, 0, 64,
                     phentsize, phnum, 64, 0, 0)
    data = bytearray(h)
    need = phoff + phnum * phentsize
    if len(data) < need:
        data += b"\0" * (need - len(data))
    for i, p in enumerate(phdrs):
        base = phoff + i * phentsize
        data[base:base + 56] = p[:56]
    if len(data) < size:
        data += b"\0" * (size - len(data))
    return bytes(data[:size]) if size >= 0 else bytes(data)


STD = ["--require-load", "--min-vaddr", "0x100000", "--max-end", "0x100000000"]


def _ascii_json(data):
    """Python writes non-ASCII JSON text as \\uXXXX, Denim as UTF-8: same value."""
    return "".join(c if ord(c) < 128 else "\\u%04x" % ord(c)
                   for c in data.decode("utf-8")).encode()


class ElfProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "elf-denim")
        subprocess.run([_denim_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(os.path.join(PROTO_PKG, "out"), ignore_errors=True)
        cls.counter = 0

    def _write(self, name, data):
        path = os.path.join(self.tmp.name, name)
        parent = os.path.dirname(path)
        if parent:
            os.makedirs(parent, exist_ok=True)
        with open(path, "wb") as fh:
            fh.write(data)
        return path

    def _run(self, cmd, args):
        p = subprocess.run(cmd + args, capture_output=True, text=True,
                           cwd=self.tmp.name)
        return p.returncode, p.stdout, p.stderr

    def _parity_args(self, args, json_name=None):
        args_py = list(args)
        args_pr = list(args)
        jpy = jpr = None
        if json_name is not None:
            args_py = [a.replace("{J}", json_name + ".py") for a in args_py]
            args_pr = [a.replace("{J}", json_name + ".proto") for a in args_pr]
        rc, so, se = self._run([PY, PY_ELF], args_py)
        rc2, so2, se2 = self._run([self.bin], args_pr)
        self.assertEqual(rc, rc2, args)
        self.assertEqual(so, so2, args)
        self.assertEqual(se, se2, args)
        if json_name is not None:
            p_py = os.path.join(self.tmp.name, json_name + ".py")
            p_pr = os.path.join(self.tmp.name, json_name + ".proto")
            if rc == 0 or rc == 1:
                with open(p_py, "rb") as fh:
                    jpy = fh.read()
                with open(p_pr, "rb") as fh:
                    jpr = fh.read()
                self.assertEqual(jpy, _ascii_json(jpr), args)
        return rc, so, se

    def _parity_file(self, name, data, extra=(), json_name=None):
        self._write(name, data)
        args = [name] + list(extra)
        if json_name is not None:
            args += ["--json", "{J}"]
        return self._parity_args(args, json_name=json_name)

    def test_help(self):
        for flag in (["-h"], ["--help"], ["--hel"], ["-qh"], ["x", "-h"],
                     ["--bogus", "-h"]):
            rc, so, se = self._parity_args(flag)
            self.assertEqual(rc, 0, flag)
            self.assertTrue(so.startswith("usage: elf.py"), flag)
            self.assertEqual(se, "", flag)

    def test_usage_errors(self):
        cases = [
            [], ["--bogus", "x"], ["x", "--bogus"], ["a", "b"],
            ["--min-vaddr"], ["--min-vaddr", "abc", "x"],
            ["--min-vaddr", "0xZZ", "x"], ["--min-vaddr", "1.5", "x"],
            ["--min-vaddr=", "x"], ["--require-load=yes", "x"],
            ["--require-load=", "x"], ["--json"],
            ["--json", "--quiet", "x"], ["--json", "-q", "x"],
            ["--json", "--", "x"], ["--json", "--bogus", "x"],
            ["--min-vaddr", "--quiet", "x"], ["--min-vaddr", "-q", "x"],
            ["--m", "x"], ["--m=5", "x"], ["--=x"], ["-z", "x"],
            ["-zq", "x"], ["-qx", "x"], ["-qxh", "x"], ["-h=x"], ["-hx"],
            ["--help=x"], ["--h=x"], ["-q=x", "x"],
            ["--quiet=x", "x"], ["--bogus=3", "x"], ["--bogus=3"],
            ["---help"], ["--min-vaddr", "abc", "-h"], ["--min"],
            ["--min", "5"], ["--", "x", "extra"], ["--j", "x"],
            ["--min-vaddr", "010", "x"], ["--min-vaddr", "09", "x"],
            ["--min-vaddr", "0_1", "x"], ["--min-vaddr", "00_1", "x"],
            ["--min-vaddr", "0b102", "x"], ["--min-vaddr", "0o8", "x"],
            ["--min-vaddr", "_1", "x"], ["--min-vaddr", "1_", "x"],
            ["--min-vaddr", "1__0", "x"], ["--min-vaddr", "0x", "x"],
            ["--min-vaddr", "0x_", "x"], ["--min-vaddr", "0_", "x"],
            ["--min-vaddr", "1e3", "x"], ["--min-vaddr", "-1x", "x"],
            ["--min-vaddr", "-.5", "x"], ["--max-end", "abc", "x"],
            ["--", "--help", "extra"], ["x", "y", "z"],
            ["x", "--", "y"], ["x", "y", "--", "z"], ["x", "-q", "--", "y"],
            ["-q", "x", "--", "y"], ["x", "y", "--"], ["x", "-q", "--"],
            ["--bogus", "x", "--", "y"], ["x", "--bogus", "--", "y"],
            ["--bogus", "--", "x"], ["--require-load", "-1x", "5", "--",
             "nope"], ["x", "-q", "y", "--", "z"], ["x", "--", "--", "y"], ["--bogus\udcff", "x"], ["x", "bad\udcff"],
        ]
        for args in cases:
            rc, _, _ = self._parity_args(args)
            self.assertEqual(rc, 2, args)

    def test_known_divergence_empty_short_arg(self):
        # argparse raises IndexError (traceback, rc 1); the port reports a
        # one-line usage error (rc 2). Documented in Docs/fleet/denim.md.
        p = subprocess.run([self.bin, "-q=", "x"], capture_output=True,
                           text=True)
        self.assertEqual(p.returncode, 2)
        self.assertIn("ignored explicit argument", p.stderr)

    def test_valid_int_forms(self):
        forms = ["0o17", "0b101", "1_000", "+5", " 5 ", "\t5", "00", "0_0",
                 "0_0_0", "0x_1f", "0X1F", "+0x10", "0", "-0"]
        for form in forms:
            rc, _, se = self._parity_args(
                ["--min-vaddr", form, "no-such-file.elf"])
            self.assertEqual(rc, 1, form)
            self.assertIn("cannot read no-such-file.elf", se)
        rc, _, _ = self._parity_args(["--max-end", "-1", "no-such-file.elf"])
        self.assertEqual(rc, 1)

    def test_cannot_read(self):
        for path in ("no-such-file.elf", "", "-", "-1", "-1.5", "-.5",
                     "no'quo\"te", "bad\nname", "dir/sub/missing.elf",
                     "bad\udcffname.elf", "over\udcc0\udcaf.elf",
                     "x\udce2\udc82.elf", "surr\udced\udca0\udc80.elf"):
            rc, _, _ = self._parity_args([path])
            self.assertEqual(rc, 1, path)
        os.makedirs(os.path.join(self.tmp.name, "somedir"), exist_ok=True)
        rc, _, _ = self._parity_args(["somedir"])
        self.assertEqual(rc, 1)
        target = self._write("noperm.elf", elf_bytes([phdr()]))
        os.chmod(target, 0)
        try:
            if hasattr(os, "geteuid") and os.geteuid() == 0:
                self.skipTest("root reads regardless of mode")
            rc, _, _ = self._parity_args(["noperm.elf"])
            self.assertEqual(rc, 1)
        finally:
            os.chmod(target, 0o644)

    def test_valid_corpus(self):
        files = {
            "valid.elf": elf_bytes([phdr()]),
            "valid2.elf": elf_bytes(
                [phdr(), phdr(f=2, off=0x1200, va=0x102000, fs=0x10, mz=0x10)]),
            "unsorted.elf": elf_bytes(
                [phdr(va=0x200000, off=0x1000),
                 phdr(va=0x100000, off=0x1200)], entry=0x100010),
            "adjacent.elf": elf_bytes(
                [phdr(va=0x100000, mz=0x1000),
                 phdr(va=0x101000, off=0x1200, mz=0x100)], entry=0x100010),
            "entrylast.elf": elf_bytes([phdr()], entry=0x1001FF),
            "entryfirst.elf": elf_bytes([phdr()], entry=0x100000),
            "stride.elf": elf_bytes(
                [phdr(), phdr(va=0x200000, off=0x1200)], phentsize=64,
                entry=0x100010),
            "flags0.elf": elf_bytes([phdr(f=0)]),
            "flags7.elf": elf_bytes([phdr(f=7)]),
            "flags4.elf": elf_bytes([phdr(f=4)]),
            "flags6.elf": elf_bytes([phdr(f=6)]),
            "gapentry.elf": elf_bytes(
                [phdr(va=0x100000, mz=0x100),
                 phdr(va=0x200000, off=0x1200, mz=0x100)], entry=0x150000),
            "zeroloadadj.elf": elf_bytes(
                [phdr(va=0x100000, fs=0, mz=0),
                 phdr(va=0x100000, off=0x1200, mz=0x100)], entry=0x100010),
            "overflow.elf": elf_bytes(
                [phdr(va=0xFFFFFFFFFFFFFFF0, off=0x1000, fs=0x10, mz=0x20)],
                entry=0xFFFFFFFFFFFFFFF5),
        }
        for name, data in files.items():
            self._parity_file(name, data, STD)
            self._parity_file(name, data, [])
            self._parity_file(name, data, ["-q"] + STD)

    def test_invalid_corpus(self):
        files = {
            "overlap.elf": elf_bytes(
                [phdr(va=0x100000, mz=0x3000),
                 phdr(va=0x102000, off=0x1200)], entry=0x100010),
            "overlapunsorted.elf": elf_bytes(
                [phdr(va=0x102000, off=0x1000, mz=0x100),
                 phdr(va=0x100000, off=0x1200, mz=0x3000)], entry=0x100010),
            "chainoverlap.elf": elf_bytes(
                [phdr(va=0x100000, mz=0x2500),
                 phdr(va=0x102000, off=0x1200, mz=0x2000),
                 phdr(va=0x103000, off=0x1400, mz=0x100)], entry=0x100010),
            "noentry.elf": elf_bytes([phdr()], entry=0x9999),
            "entryend.elf": elf_bytes([phdr()], entry=0x100200),
            "noload.elf": elf_bytes([phdr(t=4, va=0x1000, fs=0, mz=0)]),
            "dyn.elf": elf_bytes(
                [phdr(t=6), phdr(va=0x200000, off=0x1200)]),
            "dynafter.elf": elf_bytes(
                [phdr(), phdr(t=6, va=0x200000, off=0x1200)]),
            "interp.elf": elf_bytes(
                [phdr(t=3), phdr(va=0x200000, off=0x1200)], entry=0x200010),
            "type3.elf": elf_bytes([phdr()], etype=3),
            "mach.elf": elf_bytes([phdr()], mach=0xB7),
            "bothbad.elf": elf_bytes([phdr()], etype=1, mach=40),
            "pastend.elf": elf_bytes([phdr(off=0x1FF0, fs=0x100)]),
            "memltfile.elf": elf_bytes([phdr(fs=0x300, mz=0x100)]),
            "lowva.elf": elf_bytes([phdr(va=0x80000)], entry=0x80010),
            "highend.elf": elf_bytes(
                [phdr(va=0xFFFFF000, mz=0x2000)], entry=0xFFFFF100),
            "bigva.elf": elf_bytes(
                [phdr(va=0xFFFF800000000000, fs=0x100, mz=0x100)],
                entry=0xFFFF800000000080),
            "zeroload.elf": elf_bytes([phdr(fs=0, mz=0)], entry=0x100000),
            "combo.elf": elf_bytes(
                [phdr(t=3),
                 phdr(off=0x1FF0, fs=0x100, mz=0x10, va=0x500000)],
                etype=3, mach=3, entry=0x1234),
            "smallent.elf": elf_bytes([phdr()], phentsize=40),
            "zeroent.elf": elf_bytes([phdr()], phentsize=0),
            "phoffpast.elf": elf_bytes([phdr()], phoff=0x10000, size=0x1000),
            "phnumextra.elf": elf_bytes([phdr()], phnum=30, size=0x1000),
            "short.elf": elf_bytes([phdr()], size=63),
            "empty.elf": b"",
            "badmagic.elf": elf_bytes([phdr()], magic=b"\x7fELX"),
            "class32.elf": elf_bytes([phdr()], ident_class=1),
            "class0.elf": elf_bytes([phdr()], ident_class=0),
            "bigend.elf": elf_bytes([phdr()], ident_data=2),
            "exact64.elf": elf_bytes([], phnum=0, size=64),
        }
        for name, data in files.items():
            rc, _, _ = self._parity_file(name, data, STD)
            self._parity_file(name, data, [])
            self._parity_file(name, data, ["-q"] + STD)
        self.assertEqual(rc, 1)

    def test_no_phdr(self):
        data = elf_bytes([], phnum=0)
        self._parity_file("nophdr.elf", data, STD)
        self._parity_file("nophdr.elf", data, [])

    def test_min_max_bounds(self):
        self._write("valid.elf", elf_bytes([phdr()]))
        cases = [
            ["--min-vaddr", "0"], ["--min-vaddr", "0x100001"],
            ["--min-vaddr", "-1"], ["--min-vaddr", "0x100000"],
            ["--min-vaddr", "0xffffffffffffffff"],
            ["--max-end", "-1"], ["--max-end", "-0x10"],
            ["--max-end", "0"], ["--max-end", "0x100200"],
            ["--max-end", "0x1001ff"], ["--max-end", "0xffffffffffffffff"],
            ["--min-vaddr", "18446744073709551615"],
        ]
        for extra in cases:
            self._parity_args(["valid.elf", "--require-load"] + extra)

    def test_json(self):
        self._parity_file("valid.elf", elf_bytes([phdr()]), STD,
                          json_name="jvalid")
        self._parity_args(["valid.elf", "--json", "{J}", "-q"],
                          json_name="jquiet")
        self._parity_file("noload.elf",
                          elf_bytes([phdr(t=4, va=0x1000, fs=0, mz=0)]),
                          [], json_name="jnoload")
        self._parity_file("combo.elf",
                          elf_bytes([phdr(t=3),
                                     phdr(off=0x1FF0, fs=0x100, mz=0x10,
                                          va=0x500000)],
                                    etype=3, mach=3, entry=0x1234),
                          STD, json_name="jcombo")
        self._parity_file("nophdr.elf", elf_bytes([], phnum=0), [],
                          json_name="jnophdr")
        # repeated --json: last wins; first path must not be created
        for cmd in ([PY, PY_ELF], [self.bin]):
            for stale in ("first.json", "second.json"):
                fp = os.path.join(self.tmp.name, stale)
                if os.path.exists(fp):
                    os.unlink(fp)
            p = subprocess.run(
                cmd + ["valid.elf", "--json", "first.json",
                       "--json", "second.json", "-q"],
                capture_output=True, text=True, cwd=self.tmp.name)
            self.assertEqual(p.returncode, 0, cmd)
            self.assertFalse(os.path.exists(
                os.path.join(self.tmp.name, "first.json")), cmd)
            self.assertTrue(os.path.exists(
                os.path.join(self.tmp.name, "second.json")), cmd)
        self._parity_args(["valid.elf", "--json", "{J}", "--json", "{J}",
                           "-q"], json_name="jrepeat")
        # abbreviated --json with separate value
        self._parity_args(["valid.elf", "--j", "{J}", "-q"],
                          json_name="jabbrev")
        # empty --json value: no file written by either
        rc, so, se = self._parity_args(["valid.elf", "--json="])
        self.assertEqual(rc, 0)

    def test_json_special_filenames(self):
        for name in ("café \"q\".elf", "a\nb.elf", "back\\slash.elf",
                     "tab\tname.elf"):
            rc, so, se = self._parity_file(name, elf_bytes([phdr()]), STD,
                                           json_name="jsp")
            self.assertEqual(rc, 0, name)

    def test_json_write_failure_divergence(self):
        # Python dies with a traceback (rc 1); the port prints a one-line
        # error instead (rc 1).  See Docs/fleet/protolang-feedback.md.
        self._write("valid.elf", elf_bytes([phdr()]))
        for cmd in ([PY, PY_ELF], [self.bin]):
            p = subprocess.run(cmd + ["valid.elf", "--json", "no/dir/out.json"],
                               capture_output=True, text=True, cwd=self.tmp.name)
            self.assertEqual(p.returncode, 1, cmd)
            if cmd[0] == PY:
                self.assertIn("Traceback", p.stderr)
            else:
                self.assertNotIn("Traceback", p.stderr)
                self.assertEqual(
                    p.stderr,
                    "elf: cannot write no/dir/out.json: [Errno 2] "
                    "No such file or directory: 'no/dir/out.json'\n")
                self.assertIn("elf: layout OK", p.stdout)
        # --json pointing at a directory
        os.makedirs(os.path.join(self.tmp.name, "jsondir"), exist_ok=True)
        p = subprocess.run([self.bin, "valid.elf", "--json", "jsondir"],
                           capture_output=True, text=True, cwd=self.tmp.name)
        self.assertEqual(p.returncode, 1)
        self.assertEqual(
            p.stderr,
            "elf: cannot write jsondir: [Errno 21] Is a directory: "
            "'jsondir'\n")


if __name__ == "__main__":
    unittest.main(verbosity=2)
