#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Host-only parity cases for tools/symaudit (Denim) against symaudit.py.

Fake otool/nm/dyld_info scripts (selected via PATH) emit canned output per
image path, so both binaries parse identical tool text over mutated trees.

Known deliberate divergences (see Docs/fleet/protolang-feedback.md P13):
- Python tracebacks (no SYSROOT arg, otool output truncated after a load
  command, missing otool/nm/dyld_info) become the one-line last-line
  message, rc 1 kept, stdout empty.
- Invalid UTF-8 in tool output passes through raw (python would raise
  UnicodeDecodeError); sorted() TypeError on mixed None/str `from` for
  one symbol is ordered None-first here instead of a traceback.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
REPO = os.path.dirname(TOOLS)
PY = sys.executable
PY_AUDIT = os.path.join(TOOLS, "symaudit.py")
DENIM_PKG = os.path.join(TOOLS, "symaudit")
TOOL_SUFFIX = {"otool": "otool", "nm": "nm", "dyld_info": "dyld"}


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


def otool_text(deps):
    lines = ["Load command 0", "      cmd LC_SEGMENT_64", "  cmdsize 72",
             "  segname __PAGEZERO"]
    n = 1
    for kind, name in deps:
        lines += [f"Load command {n}", f"      cmd {kind}", "  cmdsize 56",
                  f"       name {name} (offset 24)"]
        n += 1
    return "\n".join(lines) + "\n"


def nm_text(undef, exports, extra=()):
    lines = list(extra)
    for sym, frm, weak in undef:
        line = "                 (undefined) "
        if weak:
            line += "weak "
        line += f"external {sym}"
        if frm is not None:
            line += f" (from {frm})"
        lines.append(line)
    for sym in exports:
        lines.append(f"0000000100000000 (__TEXT,__text) external {sym}")
    return "\n".join(lines) + "\n"


def dyld_text(entries):
    lines = ["/fake [arm64]:", "    -fixups:",
             "        segment         section          address             type   target"]
    for sec, typ, tgt in entries:
        lines.append(f"        __DATA          {sec}            0x100030000           {typ}  {tgt}")
    return "\n".join(lines) + "\n"


def key_of(rel):
    return rel.lstrip("/").replace("/", "_")


class SymauditDenimParity(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.bin = os.path.join(cls.tmp.name, "symaudit-denim")
        subprocess.run([_denim_bin(), "build", DENIM_PKG, "-o", cls.bin],
                       check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(os.path.join(DENIM_PKG, "out"), ignore_errors=True)
        cls._main_case()

    @classmethod
    def _make_case(cls, name, files, tools, links=None, dirs=None, exits=None):
        base = os.path.join(cls.tmp.name, name)
        root = os.path.join(base, "sysroot")
        fakebin = os.path.join(base, "fakebin")
        data = os.path.join(base, "data")
        os.makedirs(fakebin)
        os.makedirs(data)
        for rel, content in files.items():
            p = root + rel
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as fh:
                fh.write(content if isinstance(content, bytes) else b"x\n")
        for rel in dirs or ():
            os.makedirs(root + rel, exist_ok=True)
        for rel, tgt in (links or {}).items():
            p = root + rel
            os.makedirs(os.path.dirname(p), exist_ok=True)
            os.symlink(tgt, p)
        suffixes = {}
        for rel, per_tool in tools.items():
            for tool, out in per_tool.items():
                suf = TOOL_SUFFIX[tool]
                fname = key_of(rel) + "." + suf
                with open(os.path.join(data, fname), "wb") as fh:
                    fh.write(out if isinstance(out, bytes) else out.encode())
                suffixes.setdefault(tool, []).append((rel, fname))
        with open(os.path.join(fakebin, "lipo"), "w") as fh:
            fh.write("#!/bin/sh\nexit 0\n")
        os.chmod(os.path.join(fakebin, "lipo"), 0o755)
        for tool, suf in TOOL_SUFFIX.items():
            lines = ["#!/bin/sh", "p=$2", 'rel=${p#$FAKE_SYSROOT}']
            lines.append('case "$rel" in')
            for rel, fname in suffixes.get(tool, ()):
                lines.append(
                    f"'{rel}'|'{rel.lstrip('/')}'|'//{rel.lstrip('/')}') /bin/cat \"$FAKE_DATA/{fname}\" ;;")
            lines.append("esac")
            lines.append('case "$rel" in')
            for (rel, t), code in (exits or {}).items():
                if t == tool:
                    lines.append(f"'{rel}') exit {code} ;;")
                    lines.append(f"'//{rel.lstrip('/')}') exit {code} ;;")
                    lines.append(f"'{rel.lstrip('/')}') exit {code} ;;")
            lines.append("esac")
            lines.append("exit 0")
            script = os.path.join(fakebin, tool)
            with open(script, "w") as fh:
                fh.write("\n".join(lines) + "\n")
            os.chmod(script, 0o755)
        case = {"root": root, "fakebin": fakebin, "data": data, "dir": base}
        return case

    @classmethod
    def _main_case(cls):
        app_tools = {
            "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib"),
                                 ("LC_REEXPORT_DYLIB", "/usr/lib/libB.dylib"),
                                 ("LC_LOAD_WEAK_DYLIB", "/usr/lib/libMissing.dylib")]),
            "nm": nm_text([
                ("_a_ok", "libA", False),
                ("_b_via", "libA", False),
                ("_c_elsewhere", "libA", False),
                ("_lazy_sym", "libA", False),
                ("_weak_sym", "libA", True),
                ("dyld_stub_binder", "libSystem", False),
                ("_nofixup", "libA", False),
                ("_flat_ok", None, False),
                ("_flat_bad", None, False),
                ("_exec_ok", "executable", False),
                ("_dyn_bad", "dynamically", False),
                ("_stem_ok", "A", False),
            ], []),
            "dyld_info": dyld_text([
                ("__got", "bind", "libA/_a_ok"),
                ("__got", "bind", "libA/_b_via"),
                ("__got", "bind", "libA/_c_elsewhere"),
                ("__la_symbol_ptr", "lazy-bind", "libA/_lazy_sym"),
                ("__got", "bind", "libA/_weak_sym"),
                ("__got", "bind", "libSystem/dyld_stub_binder"),
                ("__got", "bind", "libB/_flat_ok"),
                ("__la_symbol_ptr", "lazy-bind", "libB/_flat_bad"),
                ("__got", "bind", "libA/_exec_ok"),
                ("__got", "bind", "libA/_dyn_bad"),
                ("__got", "bind", "libA/_stem_ok"),
            ]),
        }
        liba_tools = {
            "otool": otool_text([("LC_REEXPORT_DYLIB", "/usr/lib/libB.dylib"),
                                 ("LC_LOAD_DYLIB", "/usr/lib/libC.dylib")]),
            "nm": nm_text([("_b_ok", "libB", False)], ["_a_ok", "_stem_ok"]),
            "dyld_info": dyld_text([("__got", "bind", "libB/_b_ok")]),
        }
        libb_tools = {
            "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib"),
                                 ("LC_LOAD_DYLIB", "/usr/lib/libMissing.dylib")]),
            "nm": nm_text([], ["_b_ok", "_b_via", "_flat_ok"]),
            "dyld_info": dyld_text([]),
        }
        libc_tools = {
            "otool": otool_text([]),
            "nm": nm_text([], ["_c_elsewhere"]),
            "dyld_info": dyld_text([]),
        }
        app2_tools = {
            "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libMissing.dylib")]),
            "nm": nm_text([], []),
            "dyld_info": dyld_text([]),
        }
        cls.main = cls._make_case(
            "main",
            {"/bin/app": b"", "/bin/app2": b"", "/usr/lib/libA.dylib": b"",
             "/usr/lib/libB.dylib": b"", "/usr/lib/libC.dylib": b""},
            {"/bin/app": app_tools, "/usr/lib/libA.dylib": liba_tools,
             "/usr/lib/libB.dylib": libb_tools,
             "/usr/lib/libC.dylib": libc_tools, "/bin/app2": app2_tools})

    def _env(self, case, fake=True, path=None):
        env = dict(os.environ)
        if fake:
            env["PATH"] = case["fakebin"]
            env["FAKE_SYSROOT"] = case["root"]
            env["FAKE_DATA"] = case["data"]
        elif path is not None:
            env["PATH"] = path
        return env

    def _run_both(self, case, root_arg, roots, fake=True, path=None,
                  cwd=None):
        env = self._env(case, fake=fake, path=path)
        if fake and root_arg != case["root"]:
            env["FAKE_SYSROOT"] = root_arg
        a = subprocess.run([PY, "-I", PY_AUDIT, root_arg] + list(roots),
                           capture_output=True, env=env, cwd=cwd or case["dir"],
                           timeout=180)
        b = subprocess.run([self.bin, root_arg] + list(roots),
                           capture_output=True, env=env, cwd=cwd or case["dir"],
                           timeout=180)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr), roots)
        return a

    def _run_one(self, cmd, case, fake=True, path=None):
        env = self._env(case, fake=fake, path=path)
        return subprocess.run(cmd, capture_output=True, env=env,
                              cwd=case["dir"], timeout=180)

    def _both_diverge(self, case, root_arg, roots, fake=True, path=None):
        env = self._env(case, fake=fake, path=path)
        a = subprocess.run([PY, "-I", PY_AUDIT, root_arg] + list(roots),
                           capture_output=True, env=env, cwd=case["dir"],
                           timeout=180)
        b = subprocess.run([self.bin, root_arg] + list(roots),
                           capture_output=True, env=env, cwd=case["dir"],
                           timeout=180)
        self.assertEqual(a.returncode, 1)
        self.assertIn(b"Traceback", a.stderr)
        last = a.stderr.strip().splitlines()[-1] + b"\n"
        self.assertEqual(b.returncode, 1)
        self.assertEqual(b.stdout, a.stdout)
        self.assertEqual(b.stderr, last)
        return a, b

    def test_noargs_divergence(self):
        a = self._run_one([PY, "-I", PY_AUDIT], self.main, fake=False)
        b = self._run_one([self.bin], self.main, fake=False)
        self.assertEqual(a.returncode, 1)
        self.assertIn(b"Traceback", a.stderr)
        last = a.stderr.strip().splitlines()[-1] + b"\n"
        self.assertEqual((b.returncode, b.stdout, b.stderr), (1, b"", last))

    def test_no_roots_and_missing_only(self):
        self._run_both(self.main, self.main["root"], [])
        a = self._run_both(self.main, self.main["root"],
                           ["/nope1", "/nope2", "/nope1"])
        self.assertEqual(a.returncode, 0)
        self.assertIn(b"images: 2\n", a.stdout)

    def test_main_graph(self):
        a = self._run_both(self.main, self.main["root"],
                           ["/bin/app", "/bin/app2"])
        self.assertEqual(a.returncode, 1)
        self.assertIn(
            b"  /usr/lib/libMissing.dylib <- app,libB.dylib,app2\n", a.stdout)
        self.assertIn(b"LOAD-TIME UNRESOLVED (non-weak): 2\n", a.stdout)
        self.assertIn(b"  app: 2\n", a.stdout)
        self.assertIn(b"_c_elsewhere  (from libA)  [exists in ['libC.dylib']]\n",
                      a.stdout)
        self.assertIn(b"_dyn_bad  (from dynamically)\n", a.stdout)
        self.assertIn(b"app: 2\n", a.stdout)
        self.assertIn(b"_flat_bad  (from None)\n", a.stdout)
        self.assertIn(b"weak-unresolved: 1\n", a.stdout)

    def test_clean_graph(self):
        case = self._make_case(
            "clean", {"/bin/app": b"", "/usr/lib/libA.dylib": b""},
            {"/bin/app": {
                "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib")]),
                "nm": nm_text([("_ok", "libA", False)], []),
                "dyld_info": dyld_text([("__got", "bind", "libA/_ok")])},
             "/usr/lib/libA.dylib": {
                "otool": otool_text([]),
                "nm": nm_text([], ["_ok"]),
                "dyld_info": dyld_text([])}})
        a = self._run_both(case, case["root"], ["/bin/app"])
        self.assertEqual(a.returncode, 0)
        self.assertIn(b"images: 2\n", a.stdout)

    def test_lazy_and_weak_only(self):
        case = self._make_case(
            "lazyweak", {"/bin/app": b"", "/usr/lib/libA.dylib": b""},
            {"/bin/app": {
                "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib")]),
                "nm": nm_text([("_lz", "libA", False),
                               ("_wk", "libA", True)], []),
                "dyld_info": dyld_text([
                    ("__la_symbol_ptr", "lazy-bind", "libA/_lz"),
                    ("__got", "bind", "libA/_wk")])},
             "/usr/lib/libA.dylib": {
                "otool": otool_text([]), "nm": nm_text([], []),
                "dyld_info": dyld_text([])}})
        a = self._run_both(case, case["root"], ["/bin/app"])
        self.assertEqual(a.returncode, 0)
        self.assertIn(b"LAZY UNRESOLVED (warning): 1  weak-unresolved: 1\n",
                      a.stdout)

    def test_nopath_existing_divergence(self):
        empty = os.path.join(self.tmp.name, "emptybin")
        os.makedirs(empty, exist_ok=True)
        self._both_diverge(self.main, self.main["root"], ["/bin/app"],
                           fake=False, path=empty)

    def test_nopath_missing_only_identical(self):
        empty = os.path.join(self.tmp.name, "emptybin2")
        os.makedirs(empty, exist_ok=True)
        a = self._run_both(self.main, self.main["root"], ["/nope"],
                           fake=False, path=empty)
        self.assertEqual(a.returncode, 0)

    def test_missing_nm_and_dyld_info_divergence(self):
        case = self._make_case(
            "onlyotool", {"/bin/app": b""},
            {"/bin/app": {"otool": otool_text([])}})
        only_otool = os.path.join(case["dir"], "onlyotool")
        os.makedirs(only_otool)
        os.symlink(os.path.join(case["fakebin"], "otool"),
                   os.path.join(only_otool, "otool"))
        self._both_diverge(case, case["root"], ["/bin/app"], fake=False,
                           path=only_otool)
        only_nm = os.path.join(case["dir"], "onlynm")
        os.makedirs(only_nm)
        os.symlink(os.path.join(case["fakebin"], "otool"),
                   os.path.join(only_nm, "otool"))
        os.symlink(os.path.join(case["fakebin"], "nm"),
                   os.path.join(only_nm, "nm"))
        self._both_diverge(case, case["root"], ["/bin/app"], fake=False,
                           path=only_nm)

    def test_otool_truncated_divergence(self):
        for name, tail in (("trunc1", "Load command 0\n      cmd LC_LOAD_DYLIB\n"),
                           ("trunc2", "Load command 0\n      cmd LC_LOAD_DYLIB\n  cmdsize 56\n")):
            case = self._make_case(
                name, {"/bin/app": b""},
                {"/bin/app": {"otool": tail, "nm": nm_text([], []),
                              "dyld_info": dyld_text([])}})
            self._both_diverge(case, case["root"], ["/bin/app"])

    def test_otool_exit_nonzero_partial_stdout(self):
        case = self._make_case(
            "otoolexit", {"/bin/app": b"", "/usr/lib/libA.dylib": b""},
            {"/bin/app": {
                "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib")]),
                "nm": nm_text([], []), "dyld_info": dyld_text([])},
             "/usr/lib/libA.dylib": {
                "otool": otool_text([]), "nm": nm_text([], ["_x"]),
                "dyld_info": dyld_text([])}},
            exits={("/bin/app", "otool"): 3})
        a = self._run_both(case, case["root"], ["/bin/app"])
        self.assertEqual(a.returncode, 0)
        self.assertIn(b"images: 2\n", a.stdout)

    def test_text_dir_brokenlink_realtools(self):
        case = self._make_case(
            "realtext",
            {"/bin/text": b"hello\n", "/bin/real": b"data\n"},
            {}, links={"/bin/broken": "nope", "/bin/linktext": "text"},
            dirs=["/bin/adir"])
        a = self._run_both(case, case["root"],
                           ["/bin/text", "/bin/adir", "/bin/broken",
                            "/bin/linktext"], fake=False)
        self.assertEqual(a.returncode, 0)

    def test_symlink_and_loop_fake(self):
        case = self._make_case(
            "links", {"/bin/real": b"", "/usr/lib/libA.dylib": b""},
            {"/bin/link": {
                "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib")]),
                "nm": nm_text([], []), "dyld_info": dyld_text([])},
             "/usr/lib/libA.dylib": {
                "otool": otool_text([]), "nm": nm_text([], []),
                "dyld_info": dyld_text([])}},
            links={"/bin/link": "real", "/bin/loop": "loop",
                   "/bin/dangling": "gone"})
        a = self._run_both(case, case["root"],
                           ["/bin/link", "/bin/loop", "/bin/dangling"])
        self.assertEqual(a.returncode, 0)
        self.assertIn(b"/bin/loop <- \n", a.stdout)
        self.assertIn(b"/bin/dangling <- \n", a.stdout)

    def test_sorting_and_truncation_caps(self):
        undef = [(f"_s{i:02d}", "libA", False) for i in reversed(range(45))]
        undef += [(f"_l{i:02d}", "libA", False) for i in reversed(range(20))]
        entries = [("__got", "bind", f"libA/_s{i:02d}") for i in range(45)]
        entries += [("__la_symbol_ptr", "lazy-bind", f"libA/_l{i:02d}")
                    for i in range(20)]
        case = self._make_case(
            "caps", {"/bin/app": b"", "/usr/lib/libA.dylib": b""},
            {"/bin/app": {
                "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib")]),
                "nm": nm_text(undef, []),
                "dyld_info": dyld_text(entries)},
             "/usr/lib/libA.dylib": {
                "otool": otool_text([]), "nm": nm_text([], []),
                "dyld_info": dyld_text([])}})
        a = self._run_both(case, case["root"], ["/bin/app"])
        self.assertEqual(a.returncode, 1)
        lines = a.stdout.decode().splitlines()
        self.assertEqual(sum(1 for ln in lines if ln.startswith("     _s")), 40)
        self.assertEqual(sum(1 for ln in lines if ln.startswith("     _l")), 15)
        self.assertIn("     _s39  (from libA)", lines)
        self.assertNotIn("     _s40  (from libA)", lines)
        self.assertIn("     _l14  (from libA)", lines)
        self.assertNotIn("     _l15  (from libA)", lines)

    def test_group_merge_and_tie_order(self):
        def badtools(sym):
            return {"otool": otool_text([]),
                    "nm": nm_text([(sym, "libZ", False)], []),
                    "dyld_info": dyld_text([("__got", "bind", f"libZ/{sym}")])}
        case = self._make_case(
            "groups",
            {"/bin/app": b"", "/opt/lib/libX.dylib": b"",
             "/usr/lib/libX.dylib": b""},
            {"/bin/app": badtools("_a1"), "/opt/lib/libX.dylib": badtools("_x1"),
             "/usr/lib/libX.dylib": badtools("_x2")})
        a = self._run_both(case, case["root"],
                           ["/usr/lib/libX.dylib", "/opt/lib/libX.dylib",
                            "/bin/app"])
        self.assertEqual(a.returncode, 1)
        text = a.stdout.decode()
        self.assertIn("  libX.dylib: 2\n", text)
        self.assertIn("  app: 1\n", text)
        self.assertLess(text.index("  libX.dylib: 2"), text.index("  app: 1"))

    def test_missing_who_truncation(self):
        files = {}
        tools = {}
        roots = []
        for i in range(10):
            rel = f"/usr/lib/lib{i}_with_a_long_name.dylib"
            files[rel] = b""
            tools[rel] = {
                "otool": otool_text([("LC_LOAD_DYLIB", "/usr/lib/libGone.dylib")]),
                "nm": nm_text([], []), "dyld_info": dyld_text([])}
            roots.append(rel)
        case = self._make_case("whotrunc", files, tools)
        a = self._run_both(case, case["root"], roots)
        self.assertEqual(a.returncode, 0)
        for ln in a.stdout.decode().splitlines():
            if "libGone" in ln:
                who = ln.split("<- ", 1)[1]
                self.assertEqual(len(who), 200)

    def test_crlf_fake_outputs(self):
        def crlf(s):
            return s.replace("\n", "\r\n").encode()
        case = self._make_case(
            "crlf", {"/bin/app": b"", "/usr/lib/libA.dylib": b""},
            {"/bin/app": {
                "otool": crlf(otool_text([("LC_LOAD_DYLIB", "/usr/lib/libA.dylib")])),
                "nm": crlf(nm_text([("_ok", "libA", False)], [])),
                "dyld_info": crlf(dyld_text([("__got", "bind", "libA/_ok")]))},
             "/usr/lib/libA.dylib": {
                "otool": crlf(otool_text([])), "nm": crlf(nm_text([], ["_ok"])),
                "dyld_info": crlf(dyld_text([]))}})
        a = self._run_both(case, case["root"], ["/bin/app"])
        self.assertEqual(a.returncode, 0)
        self.assertIn(b"images: 2\n", a.stdout)

    def test_duplicate_roots_and_cycle(self):
        a = self._run_both(self.main, self.main["root"],
                           ["/bin/app", "/bin/app", "/usr/lib/libB.dylib",
                            "/usr/lib/libA.dylib"])
        self.assertEqual(a.returncode, 1)

    def test_root_arg_trailing_slash(self):
        a = self._run_both(self.main, self.main["root"] + "/", ["/bin/app2"])
        self.assertEqual(a.returncode, 0)

    def test_relative_root_arg(self):
        case = self.main
        rel_root = os.path.relpath(case["root"], case["dir"])
        env = self._env(case, fake=True)
        env["FAKE_SYSROOT"] = rel_root
        a = subprocess.run([PY, "-I", PY_AUDIT, rel_root, "/bin/app2"],
                           capture_output=True, env=env, cwd=case["dir"],
                           timeout=180)
        b = subprocess.run([self.bin, rel_root, "/bin/app2"],
                           capture_output=True, env=env, cwd=case["dir"],
                           timeout=180)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))
        self.assertEqual(a.returncode, 0)

    def test_invalid_utf8_root_argv(self):
        root = b"/nonexist\xff"
        env = dict(os.environ)
        a = subprocess.run([PY.encode(), PY_AUDIT.encode(), root,
                            b"/bin/sh", b"/nope"],
                           capture_output=True, env=env, timeout=180)
        b = subprocess.run([self.bin.encode(), root, b"/bin/sh", b"/nope"],
                           capture_output=True, env=env, timeout=180)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))

    def test_empty_root_argv_realtools(self):
        a = subprocess.run([PY, "-I", PY_AUDIT, "", "/usr/bin/true"],
                           capture_output=True, timeout=300)
        b = subprocess.run([self.bin, "", "/usr/bin/true"],
                           capture_output=True, timeout=300)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))

    def test_real_sysroot_arm64(self):
        sr = os.path.join(REPO, "..", "build", "sysroot-arm64")
        if not os.path.isdir(sr):
            self.skipTest("no sysroot-arm64 stage")
        roots = [r for r in ("/bin/sh", "/bin/zsh", "/usr/bin/env")
                 if os.path.exists(sr + r)]
        a = subprocess.run([PY, "-I", PY_AUDIT, sr] + roots,
                           capture_output=True, timeout=300)
        b = subprocess.run([self.bin, sr] + roots,
                           capture_output=True, timeout=300)
        self.assertEqual((a.returncode, a.stdout, a.stderr),
                         (b.returncode, b.stdout, b.stderr))
        self.assertEqual(a.returncode, 0)


if __name__ == "__main__":
    unittest.main()
