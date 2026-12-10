#!/usr/bin/env python3
"""Unit tests for tools/bootlog.py (serial.log classifier and boot verdict).

Each case writes a small synthetic serial.log into a temp dir and checks the
verdict, the exit status and the layer/level classification, so the tool can
be trusted without a QEMU run.  Run with:

    python3 -I -m unittest tools/tests/test_bootlog.py
    python3 -I tools/tests/test_bootlog.py
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
BOOTLOG = os.path.join(TOOLS, "bootlog.py")
sys.path.insert(0, TOOLS)

import bootlog  # noqa: E402  (tools/bootlog.py)

UP_TO_LAUNCHD = [
    "BdsDxe: loading Boot0001 UEFI QEMU HARDDISK",
    "[loader] INFO: staged 30 kexts (4313088 bytes)",
    "Darwin Kernel Version 20.0.0",
    "kernel_bootstrap done",
    "bsd_init: rootvp",
    "load_init_program: attempting to load /sbin/launchd",
    "com.apple.launchd[1] has started up",
]


def run_cli(lines, *flags):
    """Write `lines` to a temp serial.log and run bootlog.py on the directory."""
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "serial.log"), "w", encoding="utf-8") as f:
            f.write("\r\n".join(lines) + "\r\n")
        p = subprocess.run([sys.executable, "-I", BOOTLOG, "--no-color", *flags, d],
                           capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


class TagParsing(unittest.TestCase):
    def test_tagged_line_overrides_layer_and_level(self):
        # Heuristics would call this a kernel FATAL ("panic"); the tag wins.
        layer, sev = bootlog.classify("[launchd] WARN: panic handler armed")
        self.assertEqual((layer, sev), ("launchd", "WARN"))

    def test_all_layers_and_levels(self):
        for layer in ("host", "firmware", "loader", "kernel", "launchd",
                      "daemon", "getty", "shell", "app"):
            for level in ("DEBUG", "INFO", "NOTE", "WARN", "ERROR", "FATAL"):
                self.assertEqual(bootlog.classify(f"[{layer}] {level}: x"), (layer, level))

    def test_untagged_falls_back_to_heuristics(self):
        self.assertEqual(bootlog.classify("panic(cpu 0 caller 0x1): oops"), ("kernel", "FATAL"))
        self.assertEqual(bootlog.classify("vm_swap_create_file failed"), ("kernel", "ERROR"))

    def test_malformed_tag_is_not_a_tag(self):
        for bad in ("[bogus] INFO: x", "[kernel] info: x", "[kernel] INFO x",
                    " [kernel] INFO: x"):
            self.assertIsNone(bootlog.parse_tag(bad), bad)


class Verdicts(unittest.TestCase):
    def test_panic_is_failed_at_kernel(self):
        rc, out, _ = run_cli(["Darwin Kernel Version 20.0.0",
                              "panic(cpu 0 caller 0xffffff80): Kernel trap at 0x1234"])
        self.assertEqual(rc, 1)
        self.assertIn("BOOT FAILED at kernel", out.splitlines()[-1])

    def test_tagged_fatal_names_its_layer(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["[launchd] FATAL: cannot exec /usr/libexec/getty"])
        self.assertEqual(rc, 1)
        self.assertIn("BOOT FAILED at launchd", out.splitlines()[-1])

    def test_stalled_after_launchd_is_failed(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD)
        self.assertEqual(rc, 1)
        last = out.splitlines()[-1]
        self.assertIn("BOOT FAILED: stalled after launchd", last)
        self.assertIn("login", last)

    def test_expectations_met_is_stopped_not_stalled(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD, "--expectations-met")
        self.assertEqual(rc, 1)  # exit status is unchanged by the new mode
        last = out.splitlines()[-1]
        self.assertIn("BOOT STOPPED: expectations met", last)
        self.assertIn("last milestone reached: launchd", last)
        self.assertNotIn("BOOT FAILED", last)

    def test_expectations_met_does_not_override_a_reached_goal(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["login: "], "--expectations-met")
        self.assertEqual(rc, 0)
        self.assertTrue(out.splitlines()[-1].startswith("BOOT OK"), out)

    def test_empty_log_is_failed(self):
        rc, out, _ = run_cli(["", ""])
        self.assertEqual(rc, 1)
        self.assertIn("stalled after nothing", out.splitlines()[-1])

    def test_login_reached_is_ok(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["[getty] NOTE: login prompt on /dev/console",
                                              "login: "])
        self.assertEqual(rc, 0)
        self.assertTrue(out.splitlines()[-1].startswith("BOOT OK: reached login"), out)

    def test_untagged_login_prompt_is_ok(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["login: "])
        self.assertEqual(rc, 0)
        self.assertIn("BOOT OK", out.splitlines()[-1])

    def test_login_with_errors_is_degraded(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["[kernel] ERROR: vm_swap_create_file failed",
                                              "login: "])
        self.assertEqual(rc, 0)
        self.assertTrue(out.splitlines()[-1].startswith("BOOT DEGRADED"), out)

    def test_tagged_info_demotes_heuristic_error(self):
        # "failed" would be ERROR by heuristic; the tag says INFO, so no degrade.
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["[kernel] INFO: swap create failed, retrying",
                                              "login: "])
        self.assertEqual(rc, 0)
        self.assertTrue(out.splitlines()[-1].startswith("BOOT OK"), out)

    def test_goal_shell_requires_a_shell(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["login: "], "--goal", "shell")
        self.assertEqual(rc, 1)
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["login: ", "# "], "--goal", "shell")
        self.assertEqual(rc, 0)

    def test_missing_log_is_usage_error(self):
        with tempfile.TemporaryDirectory() as d:
            p = subprocess.run([sys.executable, "-I", BOOTLOG, d],
                               capture_output=True, text=True)
        self.assertEqual(p.returncode, 2)


class JsonOutput(unittest.TestCase):
    def test_json_lines_and_verdict(self):
        rc, out, _ = run_cli(UP_TO_LAUNCHD + ["[getty] WARN: slow tty",
                                              "[shell] ERROR: no tty", "login: "], "--json")
        self.assertEqual(rc, 0)
        objs = [json.loads(l) for l in out.splitlines()]
        verdict = objs[-1]
        self.assertEqual(verdict["type"], "verdict")
        self.assertEqual(verdict["status"], 0)
        self.assertTrue(verdict["verdict"].startswith("BOOT DEGRADED"))
        self.assertIn("login", verdict["reached"])
        lines = objs[:-1]
        self.assertTrue(lines and all(o["type"] == "line" for o in lines))
        tagged = {o["text"]: o for o in lines}
        w = tagged["[getty] WARN: slow tty"]
        self.assertEqual((w["layer"], w["level"], w["tagged"]), ("getty", "WARN", True))
        self.assertFalse(tagged["Darwin Kernel Version 20.0.0"]["tagged"])

    def test_json_exit_status_on_failure(self):
        rc, out, _ = run_cli(["panic(cpu 0 caller 0x1): x"], "--json")
        self.assertEqual(rc, 1)
        self.assertEqual(json.loads(out.splitlines()[-1])["status"], 1)


if __name__ == "__main__":
    unittest.main()
