#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Tests lib/eden_vm.py without a VM: /bin/sh stands in for the guest console."""
import contextlib
import io
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib"))
from eden_vm import EdenVM, VMError  # noqa: E402


class EdenVMTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        # -v echoes each command, as the real console does.
        self.vm = EdenVM("", self.dir.name, command=["/bin/sh", "-c", "exec /bin/sh -v 2>&1"], desktop=False)

    def finish(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = self.vm.finish()
        return code, out.getvalue()

    def check(self, key, ok):
        with contextlib.redirect_stdout(io.StringIO()):
            return self.vm.check(key, ok)

    def test_run(self):
        with self.vm as vm:
            self.assertEqual(vm.run("echo one; echo two"), (0, "one\ntwo"))
            self.assertEqual(vm.run("echo bad; exit 7"), (7, "bad"))
            self.assertEqual(vm.run("true"), (0, ""))

    def test_timeout_and_dead_vm_raise(self):
        with self.vm as vm:
            with self.assertRaises(VMError):
                vm.run("sleep 2", timeout=0.3)
        with self.assertRaises(VMError):
            vm.run("true")

    def test_background_program(self):
        with self.vm as vm:
            pid = vm.start("sh -c 'echo hi $(sleep 0.5)'", f"{self.dir.name}/log")
            self.assertFalse(vm.wait_exit(pid, 0))
            self.assertTrue(vm.wait_exit(pid, 5))
            self.assertEqual(vm.read(f"{self.dir.name}/log"), "hi")
            with self.assertRaises(ValueError):
                vm.start("true; true", "/dev/null")
            self.assertFalse(vm.wait_file(f"{self.dir.name}/none", 0.2))

    def test_results(self):
        with self.vm:
            self.check("a", True)
        self.assertEqual(self.finish()[0], 0)
        self.check("b", False)
        code, text = self.finish()
        self.assertEqual(code, 1)
        self.assertIn("FAILS=1", text)

    def test_no_checks_fails(self):
        with self.vm:
            pass
        self.assertEqual(self.finish()[0], 1)

    def test_crash_on_console_fails(self):
        with self.vm as vm:
            self.check("a", True)
            vm.run("echo 'panic(cpu 0): test'")
        code, text = self.finish()
        self.assertEqual(code, 1)
        self.assertIn("CHECK serial_clean: FAIL", text)


if __name__ == "__main__":
    unittest.main()
