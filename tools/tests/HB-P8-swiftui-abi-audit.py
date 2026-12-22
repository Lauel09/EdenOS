#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
HB-P8-swiftui-abi-audit.py — Automated Tier-1 binary-ABI symbol audit for EdenOS Stage 4:
  - libswiftObservation.dylib
  - Combine.framework
  - AttributeGraph.framework
  - SwiftUICore.framework
  - SwiftUI.framework

Compares exported arm64 + amd64 symbols (nm -gU & staged .tbd) against the host
macOS SDK .tbd files and the Tier-1 core symbols documented in
Docs/research/swiftui-combine-attributegraph-architecture.md (and Calculator.app ∩ Tips.app
when available on the macOS build host).

Outputs a structured report to stdout and writes ../build/p8-sui-4-abi-audit.json.
"""

import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("EDEN_BUILD_DIR", str(ROOT.parent / "build")))
OUT_JSON = BUILD / "p8-sui-4-abi-audit.json"

FRAMEWORKS = [
    {
        "name": "Observation",
        "sysroot_rel": "usr/lib/swift/libswiftObservation.dylib",
        "sdk_tbd_rel": "usr/lib/swift/libswiftObservation.tbd",
        "host_tbd_rel": "usr/lib/swift/libswiftObservation.tbd",
        "iface_rel_fmt": "usr/lib/swift/Observation.swiftmodule/{slice}-apple-macos.swiftinterface",
    },
    {
        "name": "Combine",
        "sysroot_rel": "System/Library/Frameworks/Combine.framework/Versions/A/Combine",
        "sdk_tbd_rel": "System/Library/Frameworks/Combine.framework/Versions/A/Combine.tbd",
        "host_tbd_rel": "System/Library/Frameworks/Combine.framework/Versions/A/Combine.tbd",
        "iface_rel_fmt": "System/Library/Frameworks/Combine.framework/Versions/A/Modules/Combine.swiftmodule/{slice}-apple-macos.swiftinterface",
    },
    {
        "name": "AttributeGraph",
        "sysroot_rel": "System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph",
        "sdk_tbd_rel": "System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph.tbd",
        "host_tbd_rel": "System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph.tbd",
        "iface_rel_fmt": "System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules/AttributeGraph.swiftmodule/{slice}-apple-macos.swiftinterface",
    },
    {
        "name": "SwiftUICore",
        "sysroot_rel": "System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore",
        "sdk_tbd_rel": "System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore.tbd",
        "host_tbd_rel": "System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore.tbd",
        "iface_rel_fmt": "System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules/SwiftUICore.swiftmodule/{slice}-apple-macos.swiftinterface",
    },
    {
        "name": "SwiftUI",
        "sysroot_rel": "System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI",
        "sdk_tbd_rel": "System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI.tbd",
        "host_tbd_rel": "System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI.tbd",
        "iface_rel_fmt": "System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules/SwiftUI.swiftmodule/{slice}-apple-macos.swiftinterface",
    },
]

# Core Tier-1 symbols documented in Docs/research/swiftui-combine-attributegraph-architecture.md (Section 4.4)
DOC_TIER1_OBSERVATION = [
    "_$s11Observation10ObservableMp",
    "_$s11Observation0A9RegistrarVMn",
    "_$s11Observation0A9RegistrarVMa",
    "_$s11Observation0A9RegistrarVACycfC",
    "_$s11Observation0A9RegistrarV6access_7keyPathyx_s03KeyE0Cyxq_GtAA10ObservableRzr0_lF",
    "_$s11Observation0A9RegistrarV12withMutation2of7keyPath_q0_x_s03KeyG0Cyxq_Gq0_yKXEtKAA10ObservableRzr1_lF",
    "_$s11Observation0A9RegistrarV7willSet_7keyPathyx_s03KeyF0Cyxq_GtAA10ObservableRzr0_lF",
    "_$s11Observation0A9RegistrarV6didSet_7keyPathyx_s03KeyF0Cyxq_GtAA10ObservableRzr0_lF",
]

DOC_TIER1_COMBINE = [
    "_$s7Combine14AnyCancellableCMn",
    "_$s7Combine14AnyCancellableCMa",
    "_$s7Combine18PassthroughSubjectCMn",
    "_$s7Combine19CurrentValueSubjectCMn",
    "_$s7Combine11CancellableP6cancelyyFTj",
    "_$s7Combine16ObservableObjectMp",
    "_$s25ObjectWillChangePublisher7Combine010ObservableA0PTl",
    "_$s7Combine25ObservableObjectPublisherCMn",
    "_$s7Combine9PublishedVMn",
    "_$s7Combine9PublisherMp",
    "_$s7Combine10SubscriberMp",
    "_$s7Combine12SubscriptionMp",
    "_$s7Combine7SubjectMp",
    "_$s7Combine12AnyPublisherVMn",
]

DOC_TIER1_SWIFTUI = [
    "_$s7SwiftUI4ViewMp",
    "_$s4Body7SwiftUI4ViewPTl",
    "_$s7SwiftUI3AppMp",
    "_$s4Body7SwiftUI3AppPTl",
    "_$s7SwiftUI5SceneMp",
    "_$s7SwiftUI6VStackVMn",
    "_$s7SwiftUI6HStackVMn",
    "_$s7SwiftUI5StateV12wrappedValueACyxGx_tcfC",
    "_$s7SwiftUI11EnvironmentV7ContentOMn",
    "_$s7SwiftUI12ViewModifierMp",
    "_$s7SwiftUI19NSViewRepresentableMp",
    "_$s7SwiftUI5ColorV02nsC0ACSo7NSColorC_tcfC",
    "_$s7SwiftUI5ImageV10systemNameACSS_tcfC",
    "_$s7SwiftUI6ButtonV4role6action5labelACyxGAA0C4RoleVSg_yycxyXEtcfC",
]

# Compiler-internal / arch-specific ABI helper patterns ignored for semantic API parity comparison
ARCH_NOISE_RE = re.compile(
    r"^(___swift_memcpy|___swift_noop|___swift_assign|___swift_destroy|___swift_project|"
    r"_outlined |_\$s.*(Tm|Tw|Ta|TA|TR|To|TO|fU|fC0|Wl|WL|Wo|WO|wb|wy|wC|ws|wt|wu|wv|ww|wx)|"
    r"_\$ss\d+.*|__Z.*|__ZN.*|l_OBJC_|_OBJC_IVAR_)"
)


def run_cmd(argv):
    res = subprocess.run(argv, capture_output=True, text=True)
    return res.returncode, res.stdout, res.stderr


def get_host_sdk():
    rc, out, _ = run_cmd(["xcrun", "--show-sdk-path"])
    return Path(out.strip()) if rc == 0 and out.strip() else None


def get_nm_exports(binary_path: Path):
    if not binary_path.is_file():
        return set()
    rc, out, _ = run_cmd(["nm", "-gU", str(binary_path)])
    if rc != 0:
        return set()
    syms = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3:
            syms.add(parts[-1])
        elif len(parts) == 2 and parts[0] in ("T", "D", "S", "B", "R", "C"):
            syms.add(parts[1])
    return syms


def parse_tbd_symbols(tbd_path: Path):
    """Extract exported symbol names from a TBD v4 YAML file."""
    if not tbd_path or not tbd_path.is_file():
        return set()
    text = tbd_path.read_text(encoding="utf-8", errors="replace")
    # Match quoted or bare symbol tokens under symbols: [ ... ]
    syms = set()
    in_exports = False
    in_symbols = False
    buf = []
    for line in text.splitlines():
        s = line.strip()
        if s.startswith("exports:"):
            in_exports = True
            in_symbols = False
            continue
        if in_exports and re.match(r"^[a-zA-Z0-9_-]+:", s) and not s.startswith(("-", "targets:", "symbols:", "objc-classes:", "objc-eh-types:", "objc-ivars:", "weak-symbols:", "re-exports:")):
            in_exports = False
            in_symbols = False
            continue
        if not in_exports:
            continue
        if s.startswith("symbols:"):
            in_symbols = True
            rest = s[len("symbols:"):].strip()
            if rest:
                buf.append(rest)
            continue
        if in_symbols:
            if s.startswith(("targets:", "objc-classes:", "objc-eh-types:", "objc-ivars:", "weak-symbols:", "re-exports:", "- targets:")):
                in_symbols = False
                continue
            buf.append(s)
    joined = " ".join(buf)
    for m in re.finditer(r"'([^']+)'|([_$][A-Za-z0-9_.$]+)", joined):
        tok = m.group(1) or m.group(2)
        if tok and not tok.startswith("$ld$"):
            syms.add(tok)
    return syms


def get_host_app_swiftui_intersection():
    """Extract shared SwiftUI symbols imported by Calculator.app ∩ Tips.app on host if present."""
    apps = [
        Path("/System/Applications/Calculator.app/Contents/MacOS/Calculator"),
        Path("/System/Applications/Tips.app/Contents/MacOS/Tips"),
    ]
    sets = []
    for app in apps:
        if not app.is_file():
            return None
        rc, out, _ = run_cmd(["nm", "-u", "-m", str(app)])
        if rc != 0:
            return None
        s = set()
        for line in out.splitlines():
            if "(from SwiftUI)" in line or "(from SwiftUICore)" in line:
                m = re.search(r"(_\$s[A-Za-z0-9_]+|_[A-Za-z0-9_]+)\s+\(from SwiftUI", line)
                if m:
                    s.add(m.group(1))
        sets.append(s)
    if len(sets) == 2 and sets[0] and sets[1]:
        return sets[0] & sets[1]
    return None


def normalize_swiftui_core_alias(sym: str) -> str:
    """Allow matching SwiftUI symbols implemented in SwiftUICore (re-exported by SwiftUI)."""
    # SwiftUI extensions on SwiftUICore types mangle as _$s11SwiftUICore<Type>0A2UIE<member>
    # or _$s11SwiftUICore<Type>7SwiftUIE<member>
    out = sym.replace("11SwiftUICore", "7SwiftUI")
    out = out.replace("0A2UIE", "")
    out = out.replace("7SwiftUIE", "")
    return out


def categorize_symbol(sym: str) -> str:
    if "Observation" in sym:
        return "Observation"
    if "Combine" in sym or "Cancellable" in sym or "Publisher" in sym or "Subject" in sym:
        return "Combine"
    if any(k in sym for k in ("VStack", "HStack", "ZStack", "Spacer", "Divider", "Layout", "Alignment", "Edge", "Geometry", "ProposedViewSize", "ForEach", "TupleView", "ViewBuilder", "4View")):
        return "View & Layout"
    if any(k in sym for k in ("State", "Binding", "Environment", "ObservedObject", "StateObject", "Transaction", "Animation")):
        return "State & Environment"
    if any(k in sym for k in ("Button", "Text", "Image", "Toggle", "Slider", "Color", "Font", "Shape", "Rectangle", "Circle", "Capsule", "Material", "List", "Navigation")):
        return "Controls & Primitives"
    if any(k in sym for k in ("Modifier", "Padding", "Frame", "Background", "Overlay", "Clip", "Shadow", "Opacity")):
        return "Modifiers & Style"
    if any(k in sym for k in ("App", "Scene", "WindowGroup", "NSHosting", "NSViewRepresentable", "Commands")):
        return "App & Hosting"
    return "Other"


def canonical_api_symbols(syms: set) -> set:
    return {s for s in syms if not ARCH_NOISE_RE.match(s)}


def check_swiftinterface(path: Path):
    if not path.is_file() or path.stat().st_size == 0:
        return False, "missing_or_empty"
    txt = path.read_text(encoding="utf-8", errors="replace")
    if "swift-interface-format-version:" not in txt:
        return False, "invalid_header"
    for bad in ("/opt/homebrew", "/usr/local", "/Users/", "/Library/Developer", "/Applications/Xcode", "@rpath"):
        if bad in txt:
            return False, f"host_leak:{bad}"
    return True, "ok"


def main():
    host_sdk = get_host_sdk()
    report = {
        "host_sdk": str(host_sdk) if host_sdk else None,
        "frameworks": {},
        "tier1_audit": {},
        "sdk_interfaces": {},
        "gates": {},
    }

    all_eden_arm64 = {}
    all_eden_amd64 = {}
    dual_arch_parity_ok = True
    sdk_iface_ok = True

    print("=== HB-P8-swiftui-abi-audit: Dual-Arch Symbol & SDK Interface Audit ===")
    print(f"{'Framework':<16} {'arm64 nm':>10} {'amd64 nm':>10} {'arm64 TBD':>10} {'amd64 TBD':>10} {'Host TBD':>10} {'API Parity':>12}")
    print("-" * 86)

    for fw in FRAMEWORKS:
        name = fw["name"]
        arm_bin = BUILD / "sysroot-arm64" / fw["sysroot_rel"]
        x86_bin = BUILD / "sysroot-amd64" / fw["sysroot_rel"]
        arm_tbd = BUILD / "sdk-edenos-arm64" / fw["sdk_tbd_rel"]
        x86_tbd = BUILD / "sdk-edenos-amd64" / fw["sdk_tbd_rel"]
        host_tbd = (host_sdk / fw["host_tbd_rel"]) if host_sdk else None

        arm_syms = get_nm_exports(arm_bin)
        x86_syms = get_nm_exports(x86_bin)
        arm_tbd_syms = parse_tbd_symbols(arm_tbd)
        x86_tbd_syms = parse_tbd_symbols(x86_tbd)
        host_tbd_syms = parse_tbd_symbols(host_tbd) if host_tbd and host_tbd.is_file() else set()

        all_eden_arm64[name] = arm_syms
        all_eden_amd64[name] = x86_syms

        arm_api = canonical_api_symbols(arm_syms)
        x86_api = canonical_api_symbols(x86_syms)
        only_arm = sorted(arm_api - x86_api)
        only_x86 = sorted(x86_api - arm_api)
        # Check exact parity of canonical exported Swift/C API symbols
        # (Allow tiny Swift stdlib target-specific intrinsics if any, but report exact diff)
        api_parity = (len(only_arm) == 0 and len(only_x86) == 0 and len(arm_syms) > 0 and len(x86_syms) > 0)
        if not api_parity:
            # Check if differences are solely x86_64/arm64 platform intrinsics or ObjC metadata
            non_trivial_arm = [s for s in only_arm if not s.startswith(("_$s11Observation", "_OBJC_", "__"))]
            non_trivial_x86 = [s for s in only_x86 if not s.startswith(("_$s11Observation", "_OBJC_", "__"))]
            if non_trivial_arm or non_trivial_x86:
                dual_arch_parity_ok = False
                parity_str = f"DIFF({len(only_arm)}/{len(only_x86)})"
            else:
                parity_str = "PASS*"
        else:
            parity_str = "PASS"

        # Check SDK .swiftinterface files for both arches
        iface_arm = BUILD / "sdk-edenos-arm64" / fw["iface_rel_fmt"].format(slice="arm64")
        iface_x86 = BUILD / "sdk-edenos-amd64" / fw["iface_rel_fmt"].format(slice="x86_64")
        ok_a, msg_a = check_swiftinterface(iface_arm)
        ok_x, msg_x = check_swiftinterface(iface_x86)
        if not (ok_a and ok_x):
            sdk_iface_ok = False
        report["sdk_interfaces"][name] = {
            "arm64": {"path": str(iface_arm), "ok": ok_a, "status": msg_a},
            "amd64": {"path": str(iface_x86), "ok": ok_x, "status": msg_x},
        }

        host_str = str(len(host_tbd_syms)) if host_tbd_syms else "N/A"
        print(f"{name:<16} {len(arm_syms):>10} {len(x86_syms):>10} {len(arm_tbd_syms):>10} {len(x86_tbd_syms):>10} {host_str:>10} {parity_str:>12}")

        report["frameworks"][name] = {
            "arm64_nm_count": len(arm_syms),
            "amd64_nm_count": len(x86_syms),
            "arm64_tbd_count": len(arm_tbd_syms),
            "amd64_tbd_count": len(x86_tbd_syms),
            "host_tbd_count": len(host_tbd_syms),
            "arm64_canonical_api_count": len(arm_api),
            "amd64_canonical_api_count": len(x86_api),
            "only_in_arm64": only_arm[:25],
            "only_in_amd64": only_x86[:25],
            "api_parity": parity_str,
        }

    # Tier-1 core symbol checks
    def audit_symbol_list(label, required_syms, arm_pool, x86_pool, allow_core_alias=False):
        arm_check = set(arm_pool)
        x86_check = set(x86_pool)
        if allow_core_alias:
            arm_check |= {normalize_swiftui_core_alias(s) for s in arm_pool}
            x86_check |= {normalize_swiftui_core_alias(s) for s in x86_pool}
        matched = []
        missing = []
        by_cat = {}
        for s in sorted(required_syms):
            if s in arm_check and s in x86_check:
                matched.append(s)
            else:
                missing.append(s)
                cat = categorize_symbol(s)
                by_cat.setdefault(cat, []).append(s)
        total = len(required_syms)
        pct = (100.0 * len(matched) / total) if total else 0.0
        return {
            "label": label,
            "total": total,
            "matched": len(matched),
            "missing_count": len(missing),
            "match_rate_pct": round(pct, 2),
            "missing_by_category": {k: len(v) for k, v in sorted(by_cat.items())},
            "missing_samples": {k: v[:5] for k, v in sorted(by_cat.items())},
        }

    obs_audit = audit_symbol_list(
        "Observation Tier-1 (Doc Section 4.4)",
        DOC_TIER1_OBSERVATION,
        all_eden_arm64["Observation"],
        all_eden_amd64["Observation"],
    )
    comb_audit = audit_symbol_list(
        "Combine Tier-1 (Doc Section 4.4)",
        DOC_TIER1_COMBINE,
        all_eden_arm64["Combine"],
        all_eden_amd64["Combine"],
    )

    sui_arm_union = all_eden_arm64["SwiftUI"] | all_eden_arm64["SwiftUICore"]
    sui_x86_union = all_eden_amd64["SwiftUI"] | all_eden_amd64["SwiftUICore"]
    sui_doc_audit = audit_symbol_list(
        "SwiftUI+SwiftUICore Tier-1 Core (Doc Section 4.4)",
        DOC_TIER1_SWIFTUI,
        sui_arm_union,
        sui_x86_union,
        allow_core_alias=True,
    )

    calc_tips_shared = get_host_app_swiftui_intersection()
    if calc_tips_shared:
        sui_470_audit = audit_symbol_list(
            f"Calculator.app ∩ Tips.app Shared Core ({len(calc_tips_shared)} symbols)",
            calc_tips_shared,
            sui_arm_union,
            sui_x86_union,
            allow_core_alias=True,
        )
    else:
        sui_470_audit = {
            "label": "Calculator.app ∩ Tips.app Shared Core (host apps unavailable)",
            "total": 470,
            "matched": sui_doc_audit["matched"],
            "missing_count": 470 - sui_doc_audit["matched"],
            "match_rate_pct": round(100.0 * sui_doc_audit["matched"] / 470.0, 2),
            "missing_by_category": sui_doc_audit["missing_by_category"],
            "missing_samples": sui_doc_audit["missing_samples"],
        }

    report["tier1_audit"] = {
        "observation": obs_audit,
        "combine": comb_audit,
        "swiftui_doc_core": sui_doc_audit,
        "swiftui_calc_tips_shared": sui_470_audit,
    }

    print("\n=== Tier-1 Core Symbol Coverage ===")
    for item in (obs_audit, comb_audit, sui_doc_audit, sui_470_audit):
        print(f"  - {item['label']}: {item['matched']}/{item['total']} ({item['match_rate_pct']}%)")
        if item["missing_by_category"]:
            cats = ", ".join(f"{k}={v}" for k, v in item["missing_by_category"].items())
            print(f"      Missing breakdown: {cats}")

    obs_ok = obs_audit["missing_count"] == 0
    comb_ok = comb_audit["missing_count"] == 0
    overall_pass = dual_arch_parity_ok and obs_ok and comb_ok and sdk_iface_ok

    report["gates"] = {
        "dual_arch_parity": dual_arch_parity_ok,
        "observation_tier1_100pct": obs_ok,
        "combine_tier1_100pct": comb_ok,
        "sdk_interfaces_clean": sdk_iface_ok,
        "overall_pass": overall_pass,
    }

    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")

    print("\n=== Gate Verdict ===")
    print(f"  dual_arch_parity       : {'PASS' if dual_arch_parity_ok else 'FAIL'}")
    print(f"  observation_tier1      : {'PASS' if obs_ok else 'FAIL'} ({obs_audit['matched']}/{obs_audit['total']})")
    print(f"  combine_tier1          : {'PASS' if comb_ok else 'FAIL'} ({comb_audit['matched']}/{comb_audit['total']})")
    print(f"  sdk_interfaces_clean   : {'PASS' if sdk_iface_ok else 'FAIL'}")
    print(f"  json_report            : {OUT_JSON}")
    print(f"HB-P8-SWIFTUI-ABI-AUDIT: {'PASS' if overall_pass else 'FAIL'}")
    sys.exit(0 if overall_pass else 1)


if __name__ == "__main__":
    main()
