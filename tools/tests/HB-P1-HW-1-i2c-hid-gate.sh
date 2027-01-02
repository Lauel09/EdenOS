#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# P1-HW-1 (Ticket #3): HID-over-I2C touchpad stack dual-arch kext
# verification, Info.plist lint, host ASan/UBSan unit test, and licence audit gate.
# Compile, host-test, and binary/licence verification ONLY (zero QEMU boots).
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"
gate_init "P1-HW-1-i2c-hid" "$@"

BUILD_DIR="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$GATE_ROOT/.." && pwd)/build}"
SYSROOT_ARM64="${EDEN_SYSROOT_ARM64:-$BUILD_DIR/sysroot-arm64}"
SYSROOT_AMD64="${EDEN_SYSROOT_AMD64:-$BUILD_DIR/sysroot-amd64}"

FAILS=0
PASSES=0

check_pass() {
    PASSES=$((PASSES + 1))
    printf 'CHECK PASS: %s\n' "$*"
}

check_fail() {
    FAILS=$((FAILS + 1))
    printf 'CHECK FAIL: %s\n' "$*" >&2
}

gate_info "[1/5] Verify staged kext binaries for arm64 + amd64 (verify-bin.sh: 0 leaks, 0 AVX)"
find_kext_bin() {
    _root="$1"
    _name="$2"
    if [ -f "$_root/System/Library/Extensions/$_name.kext/Contents/MacOS/$_name" ]; then
        printf '%s\n' "$_root/System/Library/Extensions/$_name.kext/Contents/MacOS/$_name"
    elif [ -f "$_root/System/Library/Extensions/$_name.kext/$_name" ]; then
        printf '%s\n' "$_root/System/Library/Extensions/$_name.kext/$_name"
    else
        return 1
    fi
}

ARM64_KEXTS=""
for k in EdenI2C EdenDesignWareI2C EdenI2CHID; do
    if BIN="$(find_kext_bin "$SYSROOT_ARM64" "$k")"; then
        ARM64_KEXTS="$ARM64_KEXTS $BIN"
    else
        check_fail "missing arm64 kext binary: $SYSROOT_ARM64/System/Library/Extensions/$k.kext/Contents/MacOS/$k"
    fi
done

if [ -n "$ARM64_KEXTS" ]; then
    # shellcheck disable=SC2086
    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 $ARM64_KEXTS; then
        check_pass "arm64 kexts passed verify-bin.sh (0 leaks)"
    else
        check_fail "arm64 kexts failed verify-bin.sh"
    fi
fi

AMD64_KEXTS=""
for k in IOACPIFamily EdenI2C EdenDesignWareI2C EdenI2CHID; do
    if BIN="$(find_kext_bin "$SYSROOT_AMD64" "$k")"; then
        AMD64_KEXTS="$AMD64_KEXTS $BIN"
    else
        check_fail "missing amd64 kext binary: $SYSROOT_AMD64/System/Library/Extensions/$k.kext/Contents/MacOS/$k"
    fi
done

if [ -n "$AMD64_KEXTS" ]; then
    # shellcheck disable=SC2086
    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 $AMD64_KEXTS; then
        check_pass "amd64 kexts passed verify-bin.sh (0 leaks, 0 AVX)"
    else
        check_fail "amd64 kexts failed verify-bin.sh"
    fi
fi

if IOACPI_AMD64="$(find_kext_bin "$SYSROOT_AMD64" IOACPIFamily)"; then
    if nm "$IOACPI_AMD64" 2>/dev/null | grep -q 'eden_dwiic_acpi_publish'; then
        check_pass "IOACPIFamily (amd64) links eden_dwiic_acpi_publish"
    else
        check_fail "IOACPIFamily (amd64) missing eden_dwiic_acpi_publish symbol"
    fi
fi

gate_info "[2/5] Lint every Info.plist with plutil -lint"
for k in EdenI2C EdenDesignWareI2C EdenI2CHID IOACPIFamily; do
    PLIST="$GATE_ROOT/Kernel/Extensions/$k/Info.plist"
    if [ ! -f "$PLIST" ]; then
        check_fail "missing $PLIST"
    elif plutil -lint "$PLIST" >/dev/null 2>&1; then
        check_pass "plutil -lint OK: Kernel/Extensions/$k/Info.plist"
    else
        check_fail "plutil -lint failed: Kernel/Extensions/$k/Info.plist"
    fi
done

gate_info "[3/5] Run host ASan/UBSan unit test (p1_hw1_i2c_hid_test.c)"
UNIT_TEST="$GATE_ROOT/tools/tests/unittests/hid/p1_hw1_i2c_hid_test.c"
if [ ! -f "$UNIT_TEST" ]; then
    check_fail "missing $UNIT_TEST"
else
    if sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_TEST"; then
        check_pass "p1_hw1_i2c_hid_test.c passed under ASan/UBSan"
    else
        check_fail "p1_hw1_i2c_hid_test.c failed under ASan/UBSan"
    fi
fi

gate_info "[4/5] File-by-file licence, provenance, and Makefile portability audit"
if python3 - "$GATE_ROOT" <<'PY'
import os, re, sys

root = sys.argv[1]
gpl_pat = re.compile(r"\b(A?GPL|GNU\s+General\s+Public\s+License|GNU\s+Affero|LGPL)\b", re.IGNORECASE)
header_pat = re.compile(
    r"(SPDX-License-Identifier:\s*(MPL-2\.0|MIT|BSD-2-Clause|MPL-2\.0 OR BSD-2-Clause)|Mozilla Public[\s*]+License,\s*v\.\s*2\.0"
    r"|Permission to use, copy, modify, (and/or|and) distribute this software"
    r"|Redistribution and use in source and binary forms)",
    re.IGNORECASE,
)

required_files = [
    "Kernel/Extensions/IOACPIFamily/EdenDesignWareI2CACPI.cpp",
    "Kernel/Extensions/EdenI2C/Info.plist",
    "Kernel/Extensions/EdenI2C/Makefile",
    "Kernel/Extensions/EdenI2C/EdenI2CController.cpp",
    "Kernel/Extensions/EdenI2C/EdenI2CController.h",
    "Kernel/Extensions/EdenI2C/eden_i2c_os.h",
    "Kernel/Extensions/EdenI2C/i2c_exec.c",
    "Kernel/Extensions/EdenI2C/i2cvar.h",
    "Kernel/Extensions/EdenI2C/i2c_io.h",
    "Kernel/Extensions/EdenDesignWareI2C/Info.plist",
    "Kernel/Extensions/EdenDesignWareI2C/Makefile",
    "Kernel/Extensions/EdenDesignWareI2C/EdenDesignWareI2C.cpp",
    "Kernel/Extensions/EdenDesignWareI2C/EdenDesignWareI2C.h",
    "Kernel/Extensions/EdenDesignWareI2C/EdenDesignWareI2CData.h",
    "Kernel/Extensions/EdenDesignWareI2C/EdenDesignWareI2CTransfer.h",
    "Kernel/Extensions/EdenDesignWareI2C/eden_dwiic_os.h",
    "Kernel/Extensions/EdenDesignWareI2C/dwiic.c",
    "Kernel/Extensions/EdenDesignWareI2C/dwiicvar.h",
    "Kernel/Extensions/EdenDesignWareI2C/dwiicreg.h",
    "Kernel/Extensions/EdenDesignWareI2C/lpssreg.h",
    "Kernel/Extensions/EdenI2CHID/Info.plist",
    "Kernel/Extensions/EdenI2CHID/Makefile",
    "Kernel/Extensions/EdenI2CHID/EdenI2CHIDDevice.cpp",
    "Kernel/Extensions/EdenI2CHID/EdenI2CHIDDevice.h",
    "Kernel/Extensions/EdenI2CHID/eden_ihidev_os.h",
    "Kernel/Extensions/EdenI2CHID/eden_hidptr.c",
    "Kernel/Extensions/EdenI2CHID/eden_hidptr.h",
    "Kernel/Extensions/EdenI2CHID/eden_wsmouse.h",
    "Kernel/Extensions/EdenI2CHID/ihidev.c",
    "Kernel/Extensions/EdenI2CHID/ihidev.h",
    "Kernel/Extensions/EdenI2CHID/hid.c",
    "Kernel/Extensions/EdenI2CHID/hid.h",
    "Kernel/Extensions/EdenI2CHID/hidms.c",
    "Kernel/Extensions/EdenI2CHID/hidmsvar.h",
    "LICENSES/BSD-2-Clause.txt",
    "LICENSES/MIT.txt",
]

errors = []
scanned = 0
for rel in required_files:
    p = os.path.join(root, rel)
    if not os.path.isfile(p):
        errors.append(f"missing required file: {rel}")
        continue
    scanned += 1
    text = open(p, "r", encoding="utf-8", errors="ignore").read()
    for lineno, line in enumerate(text.splitlines(), 1):
        if gpl_pat.search(line):
            errors.append(f"GPL/AGPL/LGPL hit in {rel}:{lineno}: {line.strip()}")
    if rel.endswith((".c", ".cpp", ".h", "Makefile")):
        head = "\n".join(text.splitlines()[:30])
        if not header_pat.search(head):
            errors.append(f"missing permissive/MPL-2.0 licence header in {rel}")
    if rel.endswith("Makefile"):
        if "-mno-avx -mno-avx2 -mno-fma" not in text:
            errors.append(f"{rel} missing -mno-avx -mno-avx2 -mno-fma for amd64")
        if "/Users/" in text or "/home/" in text:
            errors.append(f"{rel} contains hardcoded home path")

for prov_rel, needle in [
    ("Kernel/_PROVENANCE", "github.com/openbsd/src"),
    ("LICENSES.md", "EdenI2CHID"),
    ("LICENSES.md", "EdenDesignWareI2C"),
    ("Kernel/Extensions/Makefile", "EdenI2C EdenDesignWareI2C EdenI2CHID"),
]:
    p = os.path.join(root, prov_rel)
    if not os.path.isfile(p) or needle not in open(p, "r", encoding="utf-8", errors="ignore").read():
        errors.append(f"{prov_rel} missing expected entry: {needle}")

if errors:
    for e in errors:
        print("AUDIT_FAIL:", e, file=sys.stderr)
    sys.exit(1)

print(f"LICENCE_AUDIT_OK: {scanned} files verified, 0 GPL/AGPL/LGPL references, all headers/Makefiles/provenance valid")
PY
then
    check_pass "file-by-file licence, provenance, and Makefile audit passed (0 GPL/AGPL/LGPL)"
else
    check_fail "file-by-file licence/provenance/Makefile audit failed"
fi

gate_info "[5/5] Summary"
printf 'SUMMARY: PASSES=%d FAILS=%d\n' "$PASSES" "$FAILS"
if [ "$FAILS" -ne 0 ]; then
    gate_die "P1-HW-1 i2c-hid gate FAILED ($FAILS failure(s))"
fi
echo "GATE-OK [P1-HW-1-i2c-hid]: all $PASSES checks passed (zero QEMU boots)"
