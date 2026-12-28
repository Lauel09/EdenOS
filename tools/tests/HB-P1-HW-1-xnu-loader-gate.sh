#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# P1-HW-1 (Ticket #2): xnu-loader (PureDarwin x86_64 port) build, host ASan/UBSan
# helper test, laptop usb.img staging, and licence audit gate.
# Compile, host-test, and image-layout verification ONLY (zero QEMU boots).
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"
gate_init "P1-HW-1-xnu-loader" "$@"

if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix)"
    if [ -d "$BREW_PREFIX/opt/llvm/bin" ]; then
        PATH="$BREW_PREFIX/opt/llvm/bin:$PATH"
    fi
    if [ -d "$BREW_PREFIX/bin" ]; then
        PATH="$BREW_PREFIX/bin:$PATH"
    fi
    export PATH
fi

TMPDIR_GATE="$(mktemp -d "${TMPDIR:-/tmp}/p1-hw-1-xnu-loader-gate.XXXXXX")"
trap 'rm -rf "$TMPDIR_GATE"' EXIT INT TERM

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

gate_info "[1/5] Build tools/bootloader/xnu-loader and verify PE32+ x86_64 + zero-AVX"
XNU_LOADER_DIR="$GATE_ROOT/tools/bootloader/xnu-loader"
XNU_LOADER_BUILD="$XNU_LOADER_DIR/build.sh"
LOADER_OUT="$TMPDIR_GATE/BOOTX64.EFI"

if [ ! -f "$XNU_LOADER_BUILD" ]; then
    check_fail "missing $XNU_LOADER_BUILD"
else
    if sh "$XNU_LOADER_BUILD" -o "$LOADER_OUT"; then
        check_pass "xnu-loader build.sh succeeded ($LOADER_OUT)"
    else
        check_fail "xnu-loader build.sh failed"
    fi
fi

if [ -f "$LOADER_OUT" ]; then
    if python3 - "$LOADER_OUT" <<'PY'
import struct, sys

path = sys.argv[1]
data = open(path, "rb").read()
if data[:2] != b"MZ":
    sys.exit("BOOTX64.EFI missing MZ header")
pe_off = struct.unpack_from("<I", data, 0x3C)[0]
if data[pe_off:pe_off + 4] != b"PE\x00\x00":
    sys.exit("BOOTX64.EFI missing PE signature")
machine = struct.unpack_from("<H", data, pe_off + 4)[0]
if machine != 0x8664:
    sys.exit(f"BOOTX64.EFI wrong PE machine: 0x{machine:04x} (expected 0x8664)")
opt_off = pe_off + 24
opt_magic = struct.unpack_from("<H", data, opt_off)[0]
if opt_magic != 0x020B:
    sys.exit(f"BOOTX64.EFI not PE32+: 0x{opt_magic:04x}")
subsystem = struct.unpack_from("<H", data, opt_off + 68)[0]
if subsystem != 10:
    sys.exit(f"BOOTX64.EFI wrong subsystem: {subsystem} (expected 10 EFI_APPLICATION)")
needle = "\\ravyn\\loader.log".encode("utf-16-le")
if needle not in data:
    sys.exit("BOOTX64.EFI missing UTF-16LE \\ravyn\\loader.log path")
print(f"PE32+ OK: {path} ({len(data)} bytes, machine=0x{machine:04x}, subsystem={subsystem}, loader.log=present)")
PY
    then
        check_pass "xnu-loader PE32+ x86_64 EFI_APPLICATION header + loader.log verified"
    else
        check_fail "xnu-loader PE32+ header verification failed"
    fi

    OBJDUMP=""
    if command -v llvm-objdump >/dev/null 2>&1; then
        OBJDUMP="llvm-objdump"
    elif command -v objdump >/dev/null 2>&1; then
        OBJDUMP="objdump"
    fi

    detect_avx_disasm() {
        sed -E 's/[[:space:]]*#.*$//; s/<[^>]*>//g' |
            grep -E '^[[:space:]]*[0-9a-fA-F]+:.*\b(v[a-z0-9]+|ymm[0-9]+|zmm[0-9]+|k[0-7])\b' |
            grep -Ev '^[[:space:]]*[0-9a-fA-F]+:[[:space:]0-9a-fA-F]+\b(verr|verw)\b' || true
    }

    run_avx_detector_selftest() {
        _probe_fails=0
        for _probe in \
            "140001000: c4 e2 79 dc c8               vaesenc %xmm0, %xmm1" \
            "140001005: c4 e3 79 44 c8 01            vpclmulqdq \$0x01, %xmm0, %xmm1" \
            "14000100b: c5 f1 72 f0 03               vpslld \$3, %xmm0, %xmm1" \
            "140001010: c4 e3 79 4a c8 30            vblendvps %xmm3, %xmm0, %xmm1" \
            "140001016: c5 f8 53 c8                  vrcpps %xmm0, %xmm1" \
            "14000101a: c5 f8 28 c8                  vmovaps %xmm0, %xmm1"; do
            _hit="$(printf '%s\n' "$_probe" | detect_avx_disasm)"
            if [ -z "$_hit" ]; then
                printf 'AVX_SELFTEST_MISS: %s\n' "$_probe" >&2
                _probe_fails=$((_probe_fails + 1))
            fi
        done

        for _neg_probe in \
            "140001020: 0f 00 e0                     verr %ax" \
            "140001023: 0f 00 e8                     verw %ax"; do
            _hit="$(printf '%s\n' "$_neg_probe" | detect_avx_disasm)"
            if [ -n "$_hit" ]; then
                printf 'AVX_SELFTEST_FALSE_POS: %s\n' "$_neg_probe" >&2
                _probe_fails=$((_probe_fails + 1))
            fi
        done

        if [ "$_probe_fails" -ne 0 ]; then
            check_fail "AVX detector self-test failed ($_probe_fails probe mismatch(es))"
        else
            check_pass "AVX detector self-test passed (6/6 AVX probes caught, verr/verw excluded)"
        fi
    }

    run_avx_detector_selftest

    if [ -z "$OBJDUMP" ]; then
        check_fail "neither llvm-objdump nor objdump found in PATH"
    else
        AVX_HITS="$("$OBJDUMP" -d "$LOADER_OUT" | detect_avx_disasm)"
        if [ -n "$AVX_HITS" ]; then
            printf '%s\n' "$AVX_HITS" | head -n 20 >&2
            check_fail "xnu-loader BOOTX64.EFI contains AVX/AVX2/FMA instructions"
        else
            check_pass "xnu-loader BOOTX64.EFI has 0 AVX/AVX2/FMA instructions ($OBJDUMP)"
        fi
    fi
else
    check_fail "skipping PE32+/AVX inspection: $LOADER_OUT not built"
fi

gate_info "[2/5] Run host ASan/UBSan loader helper test (booter_kext_test.c)"
HELPER_TEST="$GATE_ROOT/tools/bootloader/test/booter_kext_test.c"
if [ ! -f "$HELPER_TEST" ]; then
    check_fail "missing $HELPER_TEST"
else
    if sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$HELPER_TEST"; then
        check_pass "booter_kext_test.c passed under ASan/UBSan"
    else
        check_fail "booter_kext_test.c failed under ASan/UBSan"
    fi
fi

gate_info "[3/5] Build laptop usb.img with --loader xnu-loader and verify ESP + GPT/HFS+/size"
USB_OUT="${P1_HW_1_XNU_LOADER_OUT:-$GATE_ROOT/out/p1-hw-1-xnu-loader-usb}"
if sh "$GATE_ROOT/tools/xnu-boot.sh" --arch x86_64 --laptop --build-only --loader xnu-loader --out "$USB_OUT"; then
    USB_IMG="$USB_OUT/usb.img"
    if [ ! -f "$USB_IMG" ]; then
        check_fail "expected $USB_IMG after xnu-boot.sh --loader xnu-loader"
    else
        USB_VERIFY_OUT="$(python3 "$GATE_ROOT/tools/image/usbdisk.py" verify "$USB_IMG" 2>&1)" || true
        printf '%s\n' "$USB_VERIFY_OUT"
        if printf '%s\n' "$USB_VERIFY_OUT" | grep -q 'usbdisk: OK' &&
           printf '%s\n' "$USB_VERIFY_OUT" | grep -q 'Apple_HFS root partition' &&
           printf '%s\n' "$USB_VERIFY_OUT" | grep -q 'no rd=md0'; then
            check_pass "usbdisk.py verify passed on xnu-loader partition-root usb.img"
        else
            check_fail "usbdisk.py verify failed on xnu-loader usb.img"
        fi

        if command -v minfo >/dev/null 2>&1 && command -v mdir >/dev/null 2>&1 && command -v mcopy >/dev/null 2>&1 && command -v mtype >/dev/null 2>&1; then
            ESP_IMG="${USB_IMG}@@1048576"
            MINFO_OUT="$(minfo -i "$ESP_IMG")"
            if printf '%s\n' "$MINFO_OUT" | grep -q 'FAT32' && printf '%s\n' "$MINFO_OUT" | grep -q 'RAVYNUSB'; then
                check_pass "ESP is FAT32 with RAVYNUSB label"
            else
                check_fail "ESP missing FAT32 or RAVYNUSB label"
            fi

            if mdir -i "$ESP_IMG" ::/EFI/BOOT | grep -qi 'BOOTX64' &&
               mdir -i "$ESP_IMG" ::/System/Library/Kernels | grep -qi 'kernel'; then
                check_pass "ESP contains BOOTX64.EFI and kernel"
            else
                check_fail "ESP missing one or more required boot artifacts"
            fi

            if mdir -i "$ESP_IMG" ::/ravyn 2>/dev/null | grep -qi 'root.img'; then
                check_fail "partition-root ESP unexpectedly contains /ravyn/root.img"
            else
                check_pass "partition-root ESP has no /ravyn/root.img"
            fi
            if mtype -i "$ESP_IMG" ::/boot-args 2>/dev/null | grep -q 'rd=md0'; then
                check_fail "partition-root ESP /boot-args requests rd=md0"
            else
                check_pass "partition-root ESP /boot-args does not request rd=md0"
            fi

            EXTRACTED_EFI="$TMPDIR_GATE/ESP_BOOTX64.EFI"
            mcopy -i "$ESP_IMG" ::/EFI/BOOT/BOOTX64.EFI "$EXTRACTED_EFI"
            if [ -f "$LOADER_OUT" ] && [ -f "$EXTRACTED_EFI" ]; then
                BUILT_SHA="$(shasum -a 256 "$LOADER_OUT" | awk '{print $1}')"
                ESP_SHA="$(shasum -a 256 "$EXTRACTED_EFI" | awk '{print $1}')"
                if [ "$BUILT_SHA" = "$ESP_SHA" ]; then
                    check_pass "ESP BOOTX64.EFI matches built xnu-loader byte-for-byte ($ESP_SHA)"
                else
                    check_fail "ESP BOOTX64.EFI ($ESP_SHA) != built xnu-loader ($BUILT_SHA)"
                fi
            else
                check_fail "could not compare ESP BOOTX64.EFI against built xnu-loader"
            fi

            # Negative check: truncated copy must be rejected by usbdisk.py verify.
            TRUNC_IMG="$TMPDIR_GATE/usb-truncated.img"
            dd if="$USB_IMG" of="$TRUNC_IMG" bs=1048576 count=2 2>/dev/null
            if python3 "$GATE_ROOT/tools/image/usbdisk.py" verify "$TRUNC_IMG" >/dev/null 2>&1; then
                check_fail "usbdisk.py verify unexpectedly accepted truncated usb.img"
            else
                check_pass "negative check: truncated usb.img rejected"
            fi
        else
            check_fail "mtools (minfo/mdir/mcopy/mtype) not found in PATH"
        fi
    fi
else
    check_fail "xnu-boot.sh --arch x86_64 --laptop --build-only --loader xnu-loader failed"
fi

gate_info "[4/5] Licence audit: assert zero GPL/AGPL headers across tools/bootloader/xnu-loader/"
if [ ! -d "$XNU_LOADER_DIR" ]; then
    check_fail "missing $XNU_LOADER_DIR for licence audit"
else
    if python3 - "$XNU_LOADER_DIR" <<'PY'
import os, re, sys

root = sys.argv[1]
pat = re.compile(r"\b(A?GPL|GNU\s+General\s+Public\s+License|GNU\s+Affero|LGPL)\b", re.IGNORECASE)
forbidden_rel = (
    "gnu-efi/inc/subst/elf.h",
    "gnu-efi/tests",
    "gnu-efi/apps",
    "gnu-efi/gnuefi",
    "gnu-efi/.vs",
    "gnu-efi/.github",
)
hits = []
for rel in forbidden_rel:
    if os.path.exists(os.path.join(root, rel)):
        hits.append(f"forbidden upstream GPL/LGPL path present: {rel}")

count = 0
for dirpath, _, filenames in os.walk(root):
    for fn in sorted(filenames):
        if fn.endswith((".EFI", ".efi", ".obj", ".o")):
            continue
        p = os.path.join(dirpath, fn)
        rel = os.path.relpath(p, root)
        # gnu-efi/LICENSE is the unmodified upstream directory-index notice
        # listing which directories of the full gnu-efi repo are BSD-3-Clause
        # (inc/, lib/ — the only dirs vendored here) vs GPL/LGPL (excluded above).
        if rel == "gnu-efi/LICENSE":
            continue
        count += 1
        try:
            text = open(p, "r", encoding="utf-8", errors="ignore").read()
        except OSError as e:
            hits.append(f"{rel}: read error: {e}")
            continue
        for lineno, line in enumerate(text.splitlines(), 1):
            if pat.search(line):
                hits.append(f"{rel}:{lineno}: {line.strip()}")
if count == 0:
    sys.exit("no source files found under xnu-loader/")
if hits:
    for h in hits[:30]:
        print("LICENCE_HIT:", h, file=sys.stderr)
    sys.exit(f"found {len(hits)} GPL/AGPL/LGPL violation(s) across {count} files")
print(f"LICENCE_AUDIT_OK: {count} files scanned under tools/bootloader/xnu-loader/, 0 GPL/AGPL/LGPL references, 0 excluded gnu-efi dirs")
PY
    then
        check_pass "zero GPL/AGPL/LGPL headers across tools/bootloader/xnu-loader/"
    else
        check_fail "GPL/AGPL/LGPL reference found under tools/bootloader/xnu-loader/"
    fi
fi

gate_info "[5/5] Summary"
printf 'SUMMARY: PASSES=%d FAILS=%d\n' "$PASSES" "$FAILS"
if [ "$FAILS" -ne 0 ]; then
    gate_die "P1-HW-1 xnu-loader gate FAILED ($FAILS failure(s))"
fi
echo "GATE-OK [P1-HW-1-xnu-loader]: all $PASSES checks passed (zero QEMU boots)"
