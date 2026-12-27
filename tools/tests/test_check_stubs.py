#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Tests tools/dev/check-stubs.py in a throwaway git repository."""
import os
import subprocess
import sys
import tempfile

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "dev", "check-stubs.py")
CASES = [
    ("Swift modifier drops its arguments", "Frameworks/X/a.swift", 1,
     "extension View {\n  public func tabItem<V: View>(\n    @ViewBuilder _ l: () -> V\n  ) -> some View {\n    _ = l()\n    return self\n  }\n}\n"),
    ("ObjC method drops its argument", "Frameworks/X/a.m", 1,
     "@implementation X\n- (void)renameDocument:(id)sender {\n    (void)sender;\n}\n@end\n"),
    ("temporary stub marker", "CoreServices/X/a.c", 1, "int f(void) {\n    /* EDEN_TEMP_STUB */\n    return 0;\n}\n"),
    ("not implemented message", "Frameworks/X/b.m", 1, 'void f(void) {\n    NSLog(@"not implemented");\n}\n'),
    ("reason given", "Frameworks/X/c.m", 0,
     "@implementation X\n- (void)willOpenMenu:(id)m {\n    // MACOS-NOOP: NSView does nothing, checked on macOS 26.0\n    (void)m;\n}\n@end\n"),
    ("empty reason", "Frameworks/X/d.m", 1,
     "@implementation X\n- (void)willOpenMenu:(id)m {\n    // MACOS-NOOP:\n    (void)m;\n}\n@end\n"),
    ("real code", "Frameworks/X/e.m", 0,
     "@implementation X\n- (void)setName:(id)n {\n    _name = n;\n}\n- (BOOL)isFlipped {\n    return YES;\n}\n"
     "- (id)f:(id)a {\n    (void)a;\n    return [self g];\n}\n@end\n"),
    ("app override", "Applications/X/a.m", 0,
     "@implementation X\n- (BOOL)acceptsFirstMouse:(id)e {\n    (void)e;\n    return YES;\n}\n@end\n"),
    ("imported driver wording", "Kernel/Extensions/X/a.c", 0, "/* ISC licence */\n/* stub ring for old chips */\n"),
    ("tests are skipped", "Frameworks/X/tests/a.m", 0, "/* EDEN_TEMP_STUB */\n"),
]


def git(repo, *args):
    subprocess.run(["git", "-C", repo, "-c", "user.name=t", "-c", "user.email=t@example.invalid",
                    "-c", "commit.gpgsign=false", "-c", "core.hooksPath=/dev/null", *args],
                   check=True, capture_output=True)


failed = 0
for name, path, want, text in CASES:
    with tempfile.TemporaryDirectory() as repo:
        git(repo, "init", "-q")
        git(repo, "commit", "-q", "--allow-empty", "-m", "base")
        git(repo, "tag", "base")
        os.makedirs(os.path.join(repo, os.path.dirname(path)))
        with open(os.path.join(repo, path), "w") as f:
            f.write(text)
        git(repo, "add", ".")
        git(repo, "commit", "-q", "-m", "change")
        got = subprocess.run([sys.executable, "-I", os.path.abspath(TOOL), "--base", "base"], cwd=repo,
                             capture_output=True, text=True)
        ok = got.returncode == want
        failed += not ok
        print(f"{'PASS' if ok else 'FAIL'}: {name}" + ("" if ok else f"\n{got.stdout}{got.stderr}"))
sys.exit(1 if failed else 0)
