"""Host-only parity cases for tools/image/pe against pe.py."""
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
PY_PE = os.path.join(ROOT, "image", "pe.py")
PROTO_PKG = os.path.join(ROOT, "image", "pe")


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


def section(name=b".text", vsize=0x100, vaddr=0x1000, rawsize=0x200,
            rawptr=0x200, chars=0x20000000):
    nm = name[:8].ljust(8, b"\0")
    return nm + struct.pack("<IIIIIIHHI", vsize, vaddr, rawsize, rawptr,
                            0, 0, 0, 0, chars)


def pe_bytes(machine=0xAA64, subsystem=10, entry=0x1000, magic=0x20B,
             characteristics=0x0002, opt_size=240, nsec=None, sections=None,
             file_align=0x200, section_align=0x1000, size_image=0x3000,
             size_headers=0x200, image_base=0x400000, num_dirs=16,
             dirs=None, e_lfanew=0x80, total=0x400, mz=True, pesig=True):
    if sections is None:
        sections = [
            section(),
            section(b".data", vsize=0x80, vaddr=0x2000, rawsize=0x200,
                    rawptr=0x200, chars=0x40000040),
        ]
    if nsec is None:
        nsec = len(sections)
    dos = bytearray(b"\0" * 0x80)
    dos[0:2] = b"MZ" if mz else b"XX"
    struct.pack_into("<I", dos, 0x3C, e_lfanew)
    data = bytearray(dos[:e_lfanew]) if e_lfanew <= 0x80 else bytearray(dos)
    coff = struct.pack("<HHIIIHH", machine, nsec, 0, 0, 0, opt_size,
                       characteristics)
    opt = bytearray(b"\0" * max(opt_size, 0))
    if opt_size >= 2:
        struct.pack_into("<H", opt, 0, magic)
    if opt_size >= 20:
        struct.pack_into("<I", opt, 16, entry)
    if opt_size >= 32:
        struct.pack_into("<Q", opt, 24, image_base)
    if opt_size >= 36:
        struct.pack_into("<I", opt, 32, section_align)
    if opt_size >= 40:
        struct.pack_into("<I", opt, 36, file_align)
    if opt_size >= 60:
        struct.pack_into("<I", opt, 56, size_image)
    if opt_size >= 64:
        struct.pack_into("<I", opt, 60, size_headers)
    if opt_size >= 70:
        struct.pack_into("<H", opt, 68, subsystem)
    if opt_size >= 112:
        struct.pack_into("<I", opt, 108, num_dirs)
    if dirs:
        for i, (rva, sz) in enumerate(dirs):
            off = 112 + i * 8
            if off + 8 <= opt_size:
                struct.pack_into("<II", opt, off, rva, sz)
    sig = b"PE\0\0" if pesig else b"PX\0\0"
    data += sig + coff + bytes(opt)
    for s in sections:
        data += s
    if len(data) < total:
        data += b"\0" * (total - len(data))
    return bytes(data[:total]) if total >= 0 else bytes(data)


def _ascii_json(data):
    """Python writes non-ASCII JSON text as \\uXXXX, Denim as UTF-8: same value."""
    return "".join(c if ord(c) < 128 else "\\u%04x" % ord(c)
                   for c in data.decode("utf-8")).encode()


def _heading(text):
    """Python before 3.10 titled this help section "optional arguments:"."""
    return text.replace("optional arguments:", "options:")


class PeProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "pe-denim")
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

    def _run_both(self, args):
        a = subprocess.run([PY, PY_PE] + args, capture_output=True, text=True,
                           cwd=self.tmp.name)
        b = subprocess.run([self.bin] + args, capture_output=True, text=True,
                           cwd=self.tmp.name)
        self.assertEqual((a.returncode, _heading(a.stdout), a.stderr),
                         (b.returncode, _heading(b.stdout), b.stderr), args)
        return a

    def _file_case(self, data, extra=()):
        self.counter += 1
        path = self._write("f%d.efi" % self.counter, data)
        return self._run_both([path] + list(extra))

    def test_help_and_usage(self):
        for args in (["--help"], ["-h"], ["--h"], ["-hq"], ["-qh"], [],
                     ["--bogus"], ["--bogus=1", "x"], ["-x"], ["-qx"],
                     ["--quiet=x"], ["--help=x"], ["-q=x"], ["-h=x"],
                     ["-="], ["--json"], ["--require-subsystem"],
                     ["--require-subsystem", "-q"],
                     ["--require-subsystem", "--"],
                     ["--require-subsystem=abc"],
                     ["--require-subsystem", "0x10"],
                     ["--require-subsystem", "_1"],
                     ["--require-subsystem", "1__0"],
                     ["--require-subsystem", "1_"],
                     ["--require-subsystem", ""],
                     ["--"], ["x", "y"], ["--", "x", "y"], ["x", "--"],
                     ["--j"], ["--r"], ["--q"], ["-qq"], ["-"],
                     ["--require-subsystem", "10 "] ):
            self._run_both(list(args))

    def test_valid_files(self):
        self._file_case(pe_bytes())
        self._file_case(pe_bytes(machine=0x8664))
        self._file_case(pe_bytes(subsystem=11))
        self._file_case(pe_bytes(subsystem=12))
        self._file_case(pe_bytes(subsystem=13))
        self._file_case(pe_bytes(characteristics=0x2002))
        self._file_case(pe_bytes(), ["-q"])
        self._file_case(pe_bytes(), ["--quiet"])
        self._file_case(pe_bytes(), ["--require-subsystem", "10"])
        self._file_case(pe_bytes(), ["--require-subsystem=10"])
        self._file_case(pe_bytes(), ["--req", "10"])
        self._file_case(pe_bytes(), ["--require-subsystem", "012"])
        self._file_case(pe_bytes(), ["--require-subsystem", "+10"])
        self._file_case(pe_bytes(), ["--require-subsystem", "1_0"])
        self._file_case(pe_bytes(dirs=[(0x3000, 0x40), (0, 0), (0x2000, 8)]))
        self._file_case(pe_bytes(num_dirs=0))
        self._file_case(pe_bytes(num_dirs=99, dirs=[(1, 2)] * 16))
        self._file_case(pe_bytes(opt_size=112, num_dirs=16, dirs=[(1, 2)]))
        self._file_case(pe_bytes(
            sections=[section(b"\xff\x80bad", chars=0x20000000)]))
        self._file_case(pe_bytes(
            sections=[section(b"", chars=0x20000000)]))
        secs = [section(b".text", vsize=4, vaddr=0x1000, rawsize=0x200,
                        rawptr=0x200, chars=0x20000000),
                section(b".data", vsize=0x80, vaddr=0x2000, rawsize=0x200,
                        rawptr=0x200, chars=0x40000040)]
        self._file_case(pe_bytes(sections=secs, entry=0x1100))
        self._file_case(pe_bytes(
            sections=[section(rawsize=0, rawptr=0, chars=0x20000000),
                      section(b".data", vsize=0x80, vaddr=0x2000,
                              rawsize=0x200, rawptr=0x200, chars=0x40000040)]))

    def test_require_subsystem_mismatch(self):
        for req in ("11", "13", "99", "0", "-5", "-10"):
            self._file_case(pe_bytes(), ["--require-subsystem", req])
        self._file_case(pe_bytes(subsystem=11),
                        ["--require-subsystem", "10"])

    def test_parse_errors(self):
        self._file_case(b"")
        self._file_case(b"MZ" + b"\0" * 10)
        self._file_case(pe_bytes(mz=False))
        self._file_case(pe_bytes(e_lfanew=0x20))
        self._file_case(pe_bytes(e_lfanew=0x7FF0))
        self._file_case(pe_bytes(pesig=False))
        self._file_case(pe_bytes()[:0x8C])
        self._file_case(pe_bytes()[:0x84])
        self._file_case(pe_bytes(nsec=0))
        self._file_case(pe_bytes(nsec=97))
        self._file_case(pe_bytes(opt_size=100))
        self._file_case(pe_bytes(magic=0x10B))
        self._file_case(pe_bytes(magic=0x107))
        self._file_case(pe_bytes(file_align=0x300))
        self._file_case(pe_bytes(file_align=0x100))
        self._file_case(pe_bytes(file_align=0x20000))
        self._file_case(pe_bytes(section_align=0))
        self._file_case(pe_bytes(section_align=3))
        self._file_case(pe_bytes(size_image=0))
        self._file_case(pe_bytes(size_image=0x3001))
        self._file_case(pe_bytes(size_headers=0))
        self._file_case(pe_bytes(size_headers=0x5000))
        self._file_case(pe_bytes(size_headers=0x2500, size_image=0x2000))
        self._file_case(pe_bytes(machine=0x9999))
        self._file_case(pe_bytes(machine=0x1C0))

    def test_section_and_entry_errors(self):
        self._file_case(pe_bytes(total=0x180))
        secs = [section(rawptr=0), section(b".data", vaddr=0x2000)]
        self._file_case(pe_bytes(sections=secs))
        secs = [section(rawsize=0x400, rawptr=0x200)]
        self._file_case(pe_bytes(sections=secs))
        secs = [section(rawptr=0x100)]
        self._file_case(pe_bytes(sections=secs))
        secs = [section(chars=0x40000040),
                section(b".data", vaddr=0x2000, chars=0x40000040)]
        self._file_case(pe_bytes(sections=secs))
        self._file_case(pe_bytes(entry=0))
        self._file_case(pe_bytes(entry=0x3000))
        self._file_case(pe_bytes(entry=0x2000))
        self._file_case(pe_bytes(entry=0x1800))
        secs = [section(b"", chars=0x40000040),
                section(b".text", vaddr=0x2000, chars=0x20000000)]
        self._file_case(pe_bytes(sections=secs, entry=0x1000))
        secs = [section(b"\xffbad", chars=0x40000040),
                section(b".text", vaddr=0x2000, chars=0x20000000)]
        self._file_case(pe_bytes(sections=secs, entry=0x1000))

    def test_validate_errors(self):
        self._file_case(pe_bytes(machine=0x014C))
        self._file_case(pe_bytes(machine=0x01C4))
        self._file_case(pe_bytes(machine=0x5064))
        self._file_case(pe_bytes(machine=0x6264))
        self._file_case(pe_bytes(subsystem=3))
        self._file_case(pe_bytes(subsystem=0))
        self._file_case(pe_bytes(characteristics=0))
        self._file_case(pe_bytes(characteristics=0x2000))

    def test_io_errors(self):
        missing = os.path.join(self.tmp.name, "nope.efi")
        self._run_both([missing])
        self._run_both([self.tmp.name])
        long_name = os.path.join(self.tmp.name, "a" * 300)
        self._run_both([long_name])
        p = self._write("noperm.efi", pe_bytes())
        os.chmod(p, 0)
        try:
            self._run_both([p])
        finally:
            os.chmod(p, 0o644)

    def test_json_byte_compare(self):
        for i, kw in enumerate([
                {}, {"dirs": [(0x3000, 0x40), (0x2000, 8)]},
                {"machine": 0x8664, "characteristics": 0x2002},
                {"sections": [section(b"\xff\x80bad", chars=0x20000000)]},
                {"num_dirs": 0},
        ]):
            self.counter += 1
            path = self._write("j%d.efi" % self.counter, pe_bytes(**kw))
            ja = os.path.join(self.tmp.name, "a%d.json" % i)
            jb = os.path.join(self.tmp.name, "b%d.json" % i)
            a = subprocess.run([PY, PY_PE, path, "--json", ja],
                               capture_output=True, text=True)
            b = subprocess.run([self.bin, path, "--json", jb],
                               capture_output=True, text=True)
            self.assertEqual((a.returncode, a.stdout, a.stderr),
                             (b.returncode, b.stdout, b.stderr))
            with open(ja, "rb") as fh:
                da = fh.read()
            with open(jb, "rb") as fh:
                db = fh.read()
            self.assertEqual(da, _ascii_json(db))

    def test_json_write_error(self):
        path = self._write("jw.efi", pe_bytes())
        self._run_both([path, "--json", self.tmp.name])
        self._run_both([path, "--json",
                        os.path.join(self.tmp.name, "no/dir/x.json")])

    def test_invalid_utf8_name(self):
        raw = os.path.join(os.fsencode(self.tmp.name), b"no\xffpe.efi")
        a = subprocess.run([os.fsencode(PY), os.fsencode(PY_PE), raw],
                           capture_output=True)
        b = subprocess.run([os.fsencode(self.bin), raw],
                           capture_output=True)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))


if __name__ == "__main__":
    unittest.main()
