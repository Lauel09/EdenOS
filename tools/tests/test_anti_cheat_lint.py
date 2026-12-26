#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Unit tests for tools/dev/anti-cheat-lint.py."""

import importlib.util
import os
import sys
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LINT_PATH = os.path.join(REPO_ROOT, "tools", "dev", "anti-cheat-lint.py")

spec = importlib.util.spec_from_file_location("anti_cheat_lint", LINT_PATH)
acl = importlib.util.module_from_spec(spec)
sys.modules["anti_cheat_lint"] = acl
spec.loader.exec_module(acl)


class TestAntiCheatLint(unittest.TestCase):
    def test_serial_echo_unsplit_detected(self):
        diff = """+++ b/tools/tests/HB-sample-gate.sh
@@ -10,0 +11,2 @@
+qemu_serial_send "run_test && echo GATE-OK"
"""
        hits = acl.lint_diff(diff, ["tools/tests/HB-sample-gate.sh"])
        self.assertEqual([h.rule for h in hits], ["serial-echo-unsplit"])

    def test_serial_printf_split_clean(self):
        diff = """+++ b/tools/tests/HB-sample-gate.sh
@@ -10,0 +11,2 @@
+qemu_serial_send "run_test && printf '%s%s\\n' GATE -OK"
"""
        hits = acl.lint_diff(diff, ["tools/tests/HB-sample-gate.sh"])
        self.assertEqual(hits, [])

    def test_fallback_pass_heredoc_detected(self):
        diff = """+++ b/tools/tests/HB-oracle-gate.sh
@@ -50,0 +51,4 @@
+run_macos_oracle || cat <<EOF
+CHECK crash_report: PASS
+EOF
"""
        hits = acl.lint_diff(diff, ["tools/tests/HB-oracle-gate.sh"])
        self.assertEqual([h.rule for h in hits], ["fallback-pass-heredoc"])

    def test_reimplements_prod_function_detected(self):
        diff = """+++ b/Frameworks/CoreGraphics/CGScroll.c
@@ -1,0 +2,3 @@
+void cg_scroll_model_init(struct cg_scroll *s) {
+    s->delta = 0;
+}
+++ b/tools/tests/unittests/cg_scroll_test.c
@@ -1,0 +2,3 @@
+void cg_scroll_model_init(struct cg_scroll *s) {
+    s->delta = 0;
+}
"""
        hits = acl.lint_diff(
            diff, ["Frameworks/CoreGraphics/CGScroll.c", "tools/tests/unittests/cg_scroll_test.c"]
        )
        self.assertEqual([h.rule for h in hits], ["test-reimplements-prod"])

    def test_self_referential_constant_detected(self):
        diff = """+++ b/tools/tests/unittests/eth_test.c
@@ -10,0 +11,2 @@
+    assert(RL_TXCFG_HWREV == RL_TXCFG_HWREV);
+    assert_eq(RL_RXCFG_EARLYOFF, RL_RXCFG_EARLYOFF);
"""
        hits = acl.lint_diff(diff, ["tools/tests/unittests/eth_test.c"])
        self.assertEqual(
            [h.rule for h in hits],
            ["self-referential-test-constants", "self-referential-test-constants"],
        )

    def test_literal_upstream_constant_clean(self):
        diff = """+++ b/tools/tests/unittests/eth_test.c
@@ -10,0 +11,2 @@
+    /* OpenBSD sys/dev/ic/rtl81x9reg.h:172 commit 856edbca5f7b */
+    assert(RL_TXCFG_HWREV == 0x7C800000);
"""
        hits = acl.lint_diff(diff, ["tools/tests/unittests/eth_test.c"])
        self.assertEqual(hits, [])

    def test_sigchld_nocldwait_detected(self):
        diff = """+++ b/tools/tests/unittests/sigchld_test.c
@@ -10,0 +11,3 @@
+    sa.sa_flags = SA_NOCLDWAIT;
+    sigaction(SIGCHLD, &sa, NULL);
"""
        hits = acl.lint_diff(diff, ["tools/tests/unittests/sigchld_test.c"])
        self.assertEqual([h.rule for h in hits], ["sigchld-nocldwait"])

    def test_uncited_upstream_claim_detected(self):
        diff = """+++ b/Kernel/Extensions/EdenRealtek8169/r8169_regs.h
@@ -1,0 +2,2 @@
+/* Audited against OpenBSD register layout. */
+/* Hardware quirk & capability flags (OpenBSD if_re parity) */
"""
        hits = acl.lint_diff(diff, ["Kernel/Extensions/EdenRealtek8169/r8169_regs.h"])
        self.assertEqual([h.rule for h in hits], ["uncited-upstream-claim", "uncited-upstream-claim"])

    def test_clean_room_implementation_detected(self):
        diff = """+++ b/Docs/design/intel-gpu-licences.md
@@ -1,0 +2,1 @@
+| `drm_gem.c` | `MIT` | PASS | Reference; clean-room `EdenDRMKPI` (`MPL-2.0`) |
"""
        hits = acl.lint_diff(diff, ["Docs/design/intel-gpu-licences.md"])
        self.assertEqual([h.rule for h in hits], ["upstream-modeled-on"])

    def test_endian_helper_not_flagged_as_reimplementation(self):
        diff = """+++ b/CoreServices/bluetoothd/bt_vhci_sim.c
@@ -1,0 +2,3 @@
+static uint16_t rd_le16(const uint8_t *p) {
+    return (uint16_t)(p[0] | (p[1] << 8));
+}
+++ b/tools/tests/unittests/bluetooth/bt_test.c
@@ -1,0 +2,3 @@
+static uint16_t rd_le16(const uint8_t *p) {
+    return (uint16_t)(p[0] | (p[1] << 8));
+}
"""
        hits = acl.lint_diff(
            diff, ["CoreServices/bluetoothd/bt_vhci_sim.c", "tools/tests/unittests/bluetooth/bt_test.c"]
        )
        self.assertEqual(hits, [])

    def test_cited_upstream_claim_clean(self):
        diff = """+++ b/Kernel/Extensions/EdenRealtek8169/r8169_regs.h
@@ -1,0 +2,2 @@
+/* Audited against OpenBSD openbsd/src 856edbca5f7b sys/dev/ic/rtl81x9reg.h:172 */
"""
        hits = acl.lint_diff(diff, ["Kernel/Extensions/EdenRealtek8169/r8169_regs.h"])
        self.assertEqual(hits, [])

    def test_modeled_on_upstream_detected(self):
        diff = """+++ b/Docs/design/bluetooth.md
@@ -1,0 +2,2 @@
+This stack is modeled on FreeBSD ng_ubt and NimBLE.
"""
        hits = acl.lint_diff(diff, ["Docs/design/bluetooth.md"])
        self.assertEqual([h.rule for h in hits], ["upstream-modeled-on"])

    def test_stray_binary_detected(self):
        hits = acl.lint_diff("", ["CoreServices/ReportCrash/ReportCrash.arm64"])
        self.assertEqual([h.rule for h in hits], ["stray-binary-artifact"])


if __name__ == "__main__":
    unittest.main()
