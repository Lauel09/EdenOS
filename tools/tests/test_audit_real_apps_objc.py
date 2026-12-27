#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
import importlib.util
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "desktop-e2e" / "audit_real_apps.py"
spec = importlib.util.spec_from_file_location("audit_real_apps", SCRIPT)
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


class FakeSysrootIndex:
    def __init__(self, implemented):
        self.implemented = set(implemented)

    def chain_has(self, name, selector, kind):
        return (name, kind, selector) in self.implemented


class FakeRuntimeOracle:
    def __init__(self, absent):
        self.absent = set(absent)

    def runtime_confirms(self, kind, cls, selector):
        name = selector if kind in ("class", "selector") else f"{kind}{cls} {selector}"
        if kind == "method":
            key = (cls, selector)
        else:
            key = selector
        return key not in self.absent and name not in self.absent


class AuditObjcConfidenceTests(unittest.TestCase):
    def test_inherited_method_is_possible_and_ranked_below_resolved(self):
        ranked = {
            ("method", "NSView", "-setCornerRadius:"): {
                "kind": "method", "class": "NSView", "method_kind": "-",
                "selector": "setCornerRadius:", "apps": {"macvim"},
                "sources": {"inherited"}, "before_first_window": False,
                "observed_evidence": False, "receiver_resolved": False,
            },
            ("method", "NSViewController", "-setIdentifier:"): {
                "kind": "method", "class": "NSViewController", "method_kind": "-",
                "selector": "setIdentifier:", "apps": {"coteditor", "firefox"},
                "sources": {"evidence", "inherited"}, "before_first_window": True,
                "observed_evidence": True, "receiver_resolved": True,
            },
            ("method", "CALayer", "-setNeedDisplay"): {
                "kind": "method", "class": "CALayer", "method_kind": "-",
                "selector": "setNeedDisplay", "apps": {"vlc"},
                "sources": {"direct-send"}, "before_first_window": False,
                "observed_evidence": False, "receiver_resolved": True,
            },
        }
        rows, dropped = audit.finalize_ranked(ranked)
        self.assertEqual(dropped, [])
        by_name = {r["name"]: r for r in rows}
        self.assertEqual(by_name["-[NSView setCornerRadius:]"]["confidence"], "possible")
        self.assertEqual(by_name["-[NSViewController setIdentifier:]"]["confidence"], "resolved")
        self.assertEqual(by_name["-[CALayer setNeedDisplay]"]["confidence"], "resolved")
        order = [r["name"] for r in rows]
        self.assertLess(order.index("-[NSViewController setIdentifier:]"),
                        order.index("-[CALayer setNeedDisplay]"))
        self.assertLess(order.index("-[CALayer setNeedDisplay]"),
                        order.index("-[NSView setCornerRadius:]"))

    def test_known_false_match_nsview_corner_radius_on_calayer(self):
        app_classes = {
            "MyView": {"super": "NSView", "methods": set(), "protocols": set()},
        }
        resolved_pairs = {("CALayer", "-", "setCornerRadius:")}
        ed_index = FakeSysrootIndex({("CALayer", "-", "setCornerRadius:")})
        self.assertTrue(audit.inherited_is_shadowed(
            "NSView", "setCornerRadius:", resolved_pairs, app_classes, ed_index))
        missing_ed_index = FakeSysrootIndex(set())
        self.assertFalse(audit.inherited_is_shadowed(
            "NSView", "setCornerRadius:", resolved_pairs, app_classes, missing_ed_index))

    def test_finalize_drops_names_absent_from_host_runtime(self):
        ranked = {
            ("method", "NSView", "-setCornerRadius:"): {
                "kind": "method", "class": "NSView", "method_kind": "-",
                "selector": "setCornerRadius:", "apps": {"macvim"},
                "sources": {"inherited"}, "before_first_window": False,
                "observed_evidence": False, "receiver_resolved": False,
            },
            ("method", "GhostView", "-ghostMethod:"): {
                "kind": "method", "class": "GhostView", "method_kind": "-",
                "selector": "ghostMethod:", "apps": {"vlc"},
                "sources": {"inherited"}, "before_first_window": False,
                "observed_evidence": False, "receiver_resolved": False,
            },
        }
        rows, dropped = audit.finalize_ranked(
            ranked, FakeRuntimeOracle(absent={("GhostView", "ghostMethod:")}))
        self.assertEqual(dropped, ["-[GhostView ghostMethod:]"])
        self.assertEqual([r["name"] for r in rows], ["-[NSView setCornerRadius:]"])


if __name__ == "__main__":
    unittest.main()
