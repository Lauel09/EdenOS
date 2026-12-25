#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-BUILD-AUDIT-515-portability-gate.sh
# Reusable host portability and build-wiring hygiene gate (BUILD-AUDIT-515).
#
# Scans parameterized build wiring and recently audited gate scripts for:
#   1. Hardcoded developer paths (/Users/<name>/, /home/<name>/)
#   2. Unguarded Homebrew/MacPorts paths (/opt/homebrew, /usr/local/opt)
#   3. Literal sysroot-arm64 / sysroot-amd64 paths where arch/sysroot must be parameterized
#   4. Hardcoded $GATE_ROOT/../build bypassing $GATE_BUILD in CotEditor Swift AppKit gates
#   5. macbuild-audit.py --host-portability regressions on audited scripts
#
# Usage:
#   sh tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh [--host-only] [--arch arm64|amd64|both]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_REQUIRE_TC=0
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "BUILD-AUDIT-515" "$@"

PY=/usr/bin/python3
[ -x "$PY" ] || PY=python3

gate_info "Scanning build wiring and audited gates for portability regressions"

FAILS=0

if "$PY" - "$GATE_ROOT" <<'PY'
import glob
import os
import re
import sys

root = sys.argv[1]

build_wiring_globs = [
    "CMakeLists.txt",
    "Makefile",
    "cmake/targets/*.cmake",
    "tools/build-*.sh",
    "tools/mkimage.sh",
    "tools/cold-build-gate.sh",
    "BSD/share/terminfo/Makefile",
    "CoreServices/ReportCrash/Makefile",
    "CoreServices/fseventsd/Makefile",
    "CoreServices/usernoted/Makefile",
    "Frameworks/AudioToolbox/CMakeLists.txt",
    "Libraries/libfuse/Makefile",
    "Services/securityd/Makefile",
    "tools/tests/lib/gate-common.sh",
    "tools/tests/HB-APP-coteditor-swift-appkit-gate.sh",
    "tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh",
    "tools/tests/HB-APP-transmission-11-urlrequest-gate.sh",
    "tools/tests/HB-STAB-2d-nsurl-nil-gate.sh",
    "tools/tests/HB-STAB-2e-reportcrash-gate.sh",
    "Libraries/VulkanMetal/Makefile",
    "Frameworks/FoundationModels/Makefile",
    "Libraries/libedentelemetry/Makefile",
    "PrivateFrameworks/ktrace/Makefile",
    "Libraries/libapfs/Makefile",
    "Frameworks/ServiceManagement/Makefile",
    "Frameworks/UserNotifications/Makefile",
    "PrivateFrameworks/CoreSymbolication/Makefile",
]

sysroot_param_files = {
    "CMakeLists.txt",
    "Makefile",
    "tools/mkimage.sh",
    "tools/cold-build-gate.sh",
    "CoreServices/ReportCrash/Makefile",
    "CoreServices/fseventsd/Makefile",
    "CoreServices/usernoted/Makefile",
    "Frameworks/AudioToolbox/CMakeLists.txt",
    "Libraries/libfuse/Makefile",
    "Services/securityd/Makefile",
    "tools/tests/lib/gate-common.sh",
    "Libraries/VulkanMetal/Makefile",
    "Frameworks/FoundationModels/Makefile",
    "Libraries/libedentelemetry/Makefile",
    "PrivateFrameworks/ktrace/Makefile",
    "Libraries/libapfs/Makefile",
    "Frameworks/ServiceManagement/Makefile",
    "Frameworks/UserNotifications/Makefile",
    "PrivateFrameworks/CoreSymbolication/Makefile",
}

coteditor_gates = {
    "tools/tests/HB-APP-coteditor-swift-appkit-gate.sh",
    "tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh",
}

files = []
seen = set()
for pat in build_wiring_globs:
    for path in sorted(glob.glob(os.path.join(root, pat))):
        rel = os.path.relpath(path, root)
        if rel not in seen and os.path.isfile(path):
            seen.add(rel)
            files.append((rel, path))

user_path_re = re.compile(r"(/Users/[A-Za-z0-9._-]+/|/home/[A-Za-z0-9._-]+/)")
brew_path_re = re.compile(r"(/opt/homebrew|/usr/local/opt/|/opt/local/)")
sysroot_lit_re = re.compile(r"\bsysroot-(arm64|amd64)\b")
bypass_build_re = re.compile(r"\$GATE_ROOT/\.\./build\b")

# Lines that intentionally inspect binaries for leaked host paths, report leak errors, or probe guarded prefixes
leak_check_re = re.compile(
    r"(otool\s+-|grep\s+|egrep\s+|#.*probe|@rpath|/opt/homebrew/\*\||echo\s+.*forbidden\s+/opt/homebrew)"
)
brew_guard_re = re.compile(
    r"(brew\s+--prefix|HOMEBREW_PREFIX|\[\s+-[dx]\s+[\"']?/opt/homebrew|for\s+_p\s+in\s+.*(?:/opt/homebrew|/usr/local)|CMAKE_IGNORE_PREFIX_PATH)"
)
guest_user_re = re.compile(r"/Users/(root|user|brew|liveuser)/")
heredoc_start_re = re.compile(r"cat\s+<<\s*['\"]?([A-Za-z_][A-Za-z0-9_]*)['\"]?")

findings = []

for rel, path in files:
    is_build_script = rel.startswith("tools/build-") and rel.endswith(".sh")
    check_sysroot = rel in sysroot_param_files or is_build_script
    heredoc_end = None
    with open(path, "r", encoding="utf-8", errors="ignore") as f:
        for lineno, raw in enumerate(f, 1):
            stripped = raw.strip()
            if heredoc_end is not None:
                if stripped == heredoc_end:
                    heredoc_end = None
                continue
            m_hd = heredoc_start_re.search(raw)
            if m_hd:
                heredoc_end = m_hd.group(1)
                continue
            if not stripped or stripped.startswith("#") or stripped.startswith("//"):
                continue

            if not leak_check_re.search(raw):
                if user_path_re.search(raw) and not guest_user_re.search(raw):
                    findings.append((rel, lineno, "hardcoded-user-path", stripped))

                if brew_path_re.search(raw) and not brew_guard_re.search(raw):
                    findings.append((rel, lineno, "unguarded-homebrew-path", stripped))

            if check_sysroot and sysroot_lit_re.search(raw):
                findings.append((rel, lineno, "literal-sysroot-arch", stripped))

            if rel in coteditor_gates and bypass_build_re.search(raw):
                findings.append((rel, lineno, "bypassed-gate-build", stripped))

print(f"SCANNED_FILES={len(files)}")
print(f"FINDINGS={len(findings)}")
for rel, lineno, kind, text in findings:
    print(f"FINDING [{kind}] {rel}:{lineno}: {text}")

sys.exit(1 if findings else 0)
PY
then
    echo "  PASS: static portability & build-wiring scan (0 findings)"
else
    echo "  FAIL: static portability & build-wiring scan reported findings" >&2
    FAILS=$((FAILS + 1))
fi

# Verify macbuild-audit.py --host-portability on audited shell scripts
for _sc in \
    tools/tests/lib/gate-common.sh \
    tools/tests/HB-APP-coteditor-swift-appkit-gate.sh \
    tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh \
    tools/tests/HB-APP-transmission-11-urlrequest-gate.sh \
    tools/tests/HB-STAB-2d-nsurl-nil-gate.sh \
    tools/tests/HB-STAB-2e-reportcrash-gate.sh \
    tools/tests/HB-BUILD-AUDIT-515-portability-gate.sh
do
    if "$PY" "$GATE_ROOT/tools/macbuild-audit.py" --host-portability --path "$GATE_ROOT/$_sc" >/dev/null 2>&1; then
        echo "  PASS: macbuild-audit --host-portability $_sc"
    else
        "$PY" "$GATE_ROOT/tools/macbuild-audit.py" --host-portability --path "$GATE_ROOT/$_sc" >&2 || true
        echo "  FAIL: macbuild-audit --host-portability $_sc" >&2
        FAILS=$((FAILS + 1))
    fi
done

if [ "$FAILS" -ne 0 ]; then
    echo "HB-BUILD-AUDIT-515-PORTABILITY-GATE-FAIL fails=$FAILS" >&2
    exit 1
fi

echo "HB-BUILD-AUDIT-515-PORTABILITY-GATE-PASS fails=0"
