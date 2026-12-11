#!/usr/bin/env python3
"""Parity tests for the protolang kcgen (tools/image/kcgen) against kcgen.py.

The fixtures are the ones from test_kcgen.py; each case runs both
implementations through their CLI on the same inputs and requires equal
exit status, stdout/stderr and byte-identical output files.

Run: python3 tools/tests/test_kcgen_proto.py
Host only: it builds the protolang binary with `proto build` first.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "image"))
import kcgen  # noqa: E402
import test_kcgen as fixtures  # noqa: E402

PY = sys.executable
PY_KCGEN = os.path.join(ROOT, "image", "kcgen.py")
PROTO_PKG = os.path.join(ROOT, "image", "kcgen")


def _proto_bin():
    exe = os.environ.get("PROTO")
    if exe:
        return exe
    found = shutil.which("proto")
    if found:
        return found
    cand = os.path.expanduser("~/.local/bin/proto")
    if os.path.exists(cand):
        return cand
    raise unittest.SkipTest("proto compiler not found (set PROTO)")


class KcgenProtoParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        root = cls.tmp.name
        cls.bin = os.path.join(root, "kcgen-proto")
        subprocess.run([_proto_bin(), "build", PROTO_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        cls.dep = fixtures.make_kext(root, "com.example.dep", "dep",
                                     with_refs=False)
        cls.main = fixtures.make_kext(root, "com.example.main", "main")
        cls.kernel = fixtures.make_kernel(os.path.join(root, "kernel"))
        cls.pseudo = fixtures.make_pseudo(root)

    def _run(self, exe, args):
        p = subprocess.run([exe] + args, capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr

    def _parity(self, args, out_index=None):
        """Run both CLIs; same rc/stdout/stderr and (if out) same bytes."""
        out_py = out_proto = None
        args_py = list(args)
        args_proto = list(args)
        if out_index is not None:
            path = args[out_index]
            rc, so, se = self._run(PY, [PY_KCGEN] + args_py)
            if rc == 0 and os.path.exists(path):
                with open(path, "rb") as f:
                    out_py = f.read()
                os.unlink(path)
            rc2, so2, se2 = self._run(self.bin, args_proto)
            if rc2 == 0 and os.path.exists(path):
                with open(path, "rb") as f:
                    out_proto = f.read()
        else:
            rc, so, se = self._run(PY, [PY_KCGEN] + args_py)
            rc2, so2, se2 = self._run(self.bin, args_proto)
        self.assertEqual(rc, rc2)
        self.assertEqual(so, so2)
        self.assertEqual(se, se2)
        if out_index is not None:
            self.assertIsNotNone(out_py)
            self.assertEqual(out_py, out_proto)
        return rc, so, se

    def _kext_args(self, *extra):
        return ["--kext", self.dep, "--kext", self.main,
                "--library-kext", self.pseudo] + list(extra)

    def test_check_mode_alias_and_unresolved(self):
        exp = os.path.join(self.tmp.name, "exp.txt")
        with open(exp, "w") as f:
            f.write("_kern_data:_kern_data_internal\n")
        rc, so, _ = self._parity(
            ["--check", "--format", "coalesced",
             "--kext", self.dep, "--kext", self.main,
             "--library-kext", self.pseudo, "--kernel-exports", exp])
        self.assertEqual(rc, 0)
        self.assertIn("CHECK PASS: 2 kexts", so)
        rc, so, se = self._parity(
            ["--check", "--format", "coalesced",
             "--kext", self.dep, "--kext", self.main,
             "--library-kext", self.pseudo])
        self.assertEqual(rc, 1)
        self.assertIn("UNRESOLVED com.example.main: _kern_data", so)
        self.assertIn("CHECK FAIL", se)

    def test_coalesced_build(self):
        out = os.path.join(self.tmp.name, "kc-coalesced")
        args = self._kext_args("--format", "coalesced",
                               "--kernel", self.kernel, "--out", out)
        rc, so, _ = self._parity(args, out_index=args.index(out))
        self.assertEqual(rc, 0)
        self.assertIn("coalesced, 2 kexts, 1 library kexts", so)

    def test_old_build_and_fileoff(self):
        root = os.path.join(self.tmp.name, "old")
        os.makedirs(root)
        dep = fixtures.make_kext(root, "com.example.dep", "dep",
                                 with_refs=False, data_vmaddr=0x4000)
        main = fixtures.make_kext(root, "com.example.main", "main",
                                  data_vmaddr=0x4000)
        out = os.path.join(self.tmp.name, "kc-old")
        args = ["--kext", dep, "--kext", main, "--library-kext", self.pseudo,
                "--format", "old", "--kernel", self.kernel, "--out", out]
        rc, so, _ = self._parity(args, out_index=args.index(out))
        self.assertEqual(rc, 0)
        self.assertIn("old, 2 kexts", so)

    def test_pc_relative_rewrite_and_emit(self):
        root = os.path.join(self.tmp.name, "pcr")
        os.makedirs(root)
        dep = fixtures.make_kext(root, "com.example.dep", "dep",
                                 with_refs=False)
        main = fixtures.make_kext(root, "com.example.main", "main",
                                  pc_adrp=True)
        out = os.path.join(self.tmp.name, "kc-pcr")
        args = ["--kext", dep, "--kext", main, "--library-kext", self.pseudo,
                "--format", "coalesced", "--kernel", self.kernel,
                "--out", out]
        rc, _so, _ = self._parity(args, out_index=args.index(out))
        self.assertEqual(rc, 0)
        parsed = kcgen.MachO(out)
        for name in kcgen.KC_SEGMENTS:
            self.assertIn(name, parsed.seg_by_name)
        texec = parsed.seg_by_name["__PLK_TEXT_EXEC"]
        self.assertEqual((texec.maxprot, texec.initprot), (5, 5))

    def test_pc_relative_overflow_fails(self):
        root = os.path.join(self.tmp.name, "pcrovf")
        os.makedirs(root)
        dep = fixtures.make_kext(root, "com.example.dep", "dep",
                                 with_refs=False)
        main = fixtures.make_kext(root, "com.example.main", "main",
                                  adr_overflow=True)
        out = os.path.join(self.tmp.name, "kc-bad")
        rc, _so, se = self._parity(
            ["--kext", dep, "--kext", main, "--library-kext", self.pseudo,
             "--kernel", self.kernel, "--out", out])
        self.assertEqual(rc, 1)
        self.assertIn("PC-relative ADR", se)

    def test_library_version_incompatible(self):
        root = os.path.join(self.tmp.name, "lowver")
        os.makedirs(root)
        low = fixtures.make_pseudo(root, version="0.5", compat="0.1")
        out = os.path.join(self.tmp.name, "kc-low")
        rc, _so, se = self._parity(
            ["--kext", self.dep, "--kext", self.main,
             "--library-kext", low, "--kernel", self.kernel, "--out", out])
        self.assertEqual(rc, 1)
        self.assertIn("not compatible", se)
        root2 = os.path.join(self.tmp.name, "badcompat")
        os.makedirs(root2)
        bad = fixtures.make_pseudo(root2, version="19.6.0", compat="20.0")
        rc, _so, se = self._parity(
            ["--kext", self.dep, "--kext", self.main,
             "--library-kext", bad, "--kernel", self.kernel, "--out", out])
        self.assertEqual(rc, 1)
        self.assertIn("not compatible", se)

    def test_library_discovery_no_bundles(self):
        empty = os.path.join(self.tmp.name, "empty-extensions")
        os.makedirs(empty)
        rc, _so, se = self._parity(["--check", "--kext-dir", empty])
        self.assertEqual(rc, 1)
        self.assertIn("no .kext bundles found", se)


if __name__ == "__main__":
    unittest.main(verbosity=2)
