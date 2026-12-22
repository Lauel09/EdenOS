#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# P1-LIVE-40 (QA-88): Verify ACPIPlatformExpert::handleInterrupt performs zero
# IRQ-context IORegistry iteration, allocation, or blocking calls, and survives
# dual-arch cold boots (arm64 HVF + 3x consecutive amd64 TCG cold boots) with
# 0 preemption_level / IOACPIFamily panics and active APIC/VirtIO interrupts.
#
# Usage: sh tools/tests/unittests/kernel/p1_live40_ioacpi_irq_gate.sh [--arch arm64|amd64|both] [--host-only]
set -u

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/../../lib/gate-common.sh"
gate_init "P1-LIVE-40-IOACPI-IRQ" "$@"

PASSES=0
FAILS=0
gate_pass() { PASSES=$((PASSES + 1)); printf 'PASS: %s\n' "$*"; }
gate_fail() { FAILS=$((FAILS + 1)); printf 'FAIL: %s\n' "$*" >&2; }

ARM64_BOOTS="${P1_LIVE40_ARM64_BOOTS:-1}"
AMD64_BOOTS="${P1_LIVE40_AMD64_BOOTS:-3}"
ARM64_TIMEOUT="${P1_LIVE40_ARM64_TIMEOUT:-120}"
AMD64_TIMEOUT="${P1_LIVE40_AMD64_TIMEOUT:-360}"
SMP="${P1_LIVE40_SMP:-4}"

QEMU_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    QEMU_PREFIX=$(brew --prefix 2>/dev/null || true)
fi
[ -n "$QEMU_PREFIX" ] || QEMU_PREFIX="/usr/local"
FW_ARM64="${LADDER_FW:-$QEMU_PREFIX/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-$QEMU_PREFIX/share/qemu/edk2-x86_64-code.fd}"
QEMU_AARCH64=$(command -v qemu-system-aarch64 || echo "$QEMU_PREFIX/bin/qemu-system-aarch64")
QEMU_X86_64=$(command -v qemu-system-x86_64 || echo "$QEMU_PREFIX/bin/qemu-system-x86_64")

SLOT=""
CREATED_X86_ALLOW=0
X86_ALLOW="$GATE_ROOT/../fleet/x86-boot-allowed"

cleanup_all() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    if [ -n "$SLOT" ]; then
        rm -rf "$SLOT" 2>/dev/null || true
        SLOT=""
    fi
    rm -rf "$GATE_LOCK" 2>/dev/null || true
}
trap cleanup_all EXIT INT TERM

acquire_bootslot() {
    SLOT=""
    _waited=0
    while [ -z "$SLOT" ] && [ "$_waited" -lt 600 ]; do
        for _n in 1 2 3 4 5 6 7 8; do
            if mkdir "$GATE_COORD/bootslot.$_n" 2>/dev/null; then
                printf '%s %s boot\n' "$GATE_ID" "$$" > "$GATE_COORD/bootslot.$_n/owner"
                SLOT="$GATE_COORD/bootslot.$_n"
                return 0
            fi
        done
        sleep 2
        _waited=$((_waited + 2))
    done
    gate_die "Timed out waiting for a fleet bootslot"
}

release_bootslot() {
    if [ -n "$SLOT" ]; then
        rm -rf "$SLOT" 2>/dev/null || true
        SLOT=""
    fi
}

normalize_mbr() {
    /usr/bin/python3 - "$1" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PY
}

# --- Phase 1: Static source audit ---
gate_info "Phase 1: Static source audit (IRQ-context safety)"
PE_CPP="$GATE_ROOT/Kernel/Extensions/IOACPIFamily/ACPIPlatformExpert.cpp"
CPU_CPP="$GATE_ROOT/Kernel/Extensions/IOACPIFamily/arch/i386/ACPICPU.cpp"

if /usr/bin/python3 - "$PE_CPP" "$CPU_CPP" <<'PY'
import re, sys

pe_src = open(sys.argv[1], "r", encoding="utf-8").read()
cpu_src = open(sys.argv[2], "r", encoding="utf-8").read()

def extract_fn(src, sig):
    m = re.search(sig, src)
    if not m:
        raise SystemExit(f"Could not locate function matching {sig}")
    start = src.find("{", m.end())
    depth = 0
    for i in range(start, len(src)):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                return src[start:i + 1]
    raise SystemExit(f"Unbalanced braces in {sig}")

forbidden = [
    "getChildIterator",
    "OSIterator",
    "getProperty",
    "OSDynamicCast",
    "OSArray",
    "IOMalloc",
    "kalloc",
    "IOLock",
]

pe_body = extract_fn(pe_src, r"IOReturn\s+ACPIPlatformExpert::handleInterrupt\s*\([^)]*\)")
cpu_body = extract_fn(cpu_src, r"IOReturn\s+ACPICPUInterruptController::handleInterrupt\s*\([^)]*\)")

errs = []
for name, body in [("ACPIPlatformExpert::handleInterrupt", pe_body),
                   ("ACPICPUInterruptController::handleInterrupt", cpu_body)]:
    for tok in forbidden:
        if tok in body:
            errs.append(f"{name} contains forbidden IRQ-context call/type: {tok}")

if "__ATOMIC_ACQUIRE" not in pe_body:
    errs.append("ACPIPlatformExpert::handleInterrupt must load _apic with __ATOMIC_ACQUIRE")
if "registerInterruptController" not in pe_src:
    errs.append("ACPIPlatformExpert.cpp missing registerInterruptController override to cache _apic")

if errs:
    for e in errs:
        print(f"AUDIT-ERR: {e}", file=sys.stderr)
    sys.exit(1)
PY
then
    gate_pass "source audit: zero blocking/IORegistry/alloc calls in handleInterrupt paths"
else
    gate_fail "source audit failed"
fi

# --- Phase 2: Binary & symbol checks ---
check_arch_binary() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _kext="$EDEN_SYSROOT/System/Library/Extensions/IOACPIFamily.kext/Contents/MacOS/IOACPIFamily"
    [ -f "$_kext" ] || { gate_fail "$_arch: missing $_kext"; return 1; }

    gate_verify_bin "$_arch" "$_kext"
    gate_pass "$_arch: verify-bin.sh PASS (0 leaks, 0 AVX)"

    _cxa=$("$GATE_TC/usr/bin/llvm-nm" -u "$_kext" 2>/dev/null | grep -c 'cxa_atexit' || true)
    if [ "$_cxa" -eq 0 ]; then
        gate_pass "$_arch: 0 ___cxa_atexit undefined symbols"
    else
        gate_fail "$_arch: found $_cxa ___cxa_atexit symbols in IOACPIFamily"
    fi

    _dis="$GATE_OUT/handleInterrupt-${_arch}.asm"
    if [ "$_arch" = "amd64" ]; then
        otool -tV -p '__ZN18ACPIPlatformExpert15handleInterruptEPvP9IOServicei' "$_kext" 2>&1 | awk '
            /^__ZN18ACPIPlatformExpert15handleInterruptEPvP9IOServicei:$/ { p=1; print; next }
            p && /^[A-Za-z_][^[:space:]]*:$/ { exit }
            p { print }
        ' > "$_dis"
    else
        "$GATE_TC/usr/bin/llvm-objdump" -d \
            --disassemble-symbols='__ZN18ACPIPlatformExpert15handleInterruptEPvP9IOServicei' \
            "$_kext" > "$_dis" 2>&1 || true
    fi

    if ! grep -q '__ZN18ACPIPlatformExpert15handleInterruptEPvP9IOServicei' "$_dis"; then
        gate_fail "$_arch: ACPIPlatformExpert::handleInterrupt symbol not found in disassembly"
        return 1
    fi

    if grep -E -q 'getChildIterator|getProperty|OSArray|kalloc|IOMalloc|IOLock|safeMetaCast' "$_dis"; then
        gate_fail "$_arch: forbidden relocation/call found in ACPIPlatformExpert::handleInterrupt"
        grep -E -n 'getChildIterator|getProperty|OSArray|kalloc|IOMalloc|IOLock|safeMetaCast' "$_dis" >&2
        return 1
    fi
    gate_pass "$_arch: disassembly of handleInterrupt has 0 getChildIterator/kalloc/OSArray/getProperty calls"

    if [ "$_arch" = "amd64" ]; then
        if grep -q 'lapic_end_of_interrupt' "$_dis"; then
            gate_pass "amd64: handleInterrupt calls _lapic_end_of_interrupt"
        else
            gate_fail "amd64: handleInterrupt missing _lapic_end_of_interrupt call"
        fi
    fi
}

# --- Phase 3: Headless cold-boot regression checks ---
run_cold_boots() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _karch="arm64"
    _boots="$ARM64_BOOTS"
    _timeout="$ARM64_TIMEOUT"
    if [ "$_arch" = "amd64" ]; then
        _karch="x86_64"
        _boots="$AMD64_BOOTS"
        _timeout="$AMD64_TIMEOUT"
    fi

    _img="$GATE_OUT/p1-live40-${_arch}.img"
    gate_info "[$_arch] Preparing headless HFS+ boot image"
    gate_acquire_lock
    if ! sh "$GATE_ROOT/tools/mkimage.sh" \
        --arch "$_karch" --format real --hfs-free-mb 128 \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_img" > "$GATE_OUT/mkimage-${_arch}.log" 2>&1; then
        gate_release_lock
        gate_fail "$_arch: mkimage.sh failed"
        tail -n 30 "$GATE_OUT/mkimage-${_arch}.log" >&2
        return 1
    fi
    normalize_mbr "$_img"
    gate_release_lock
    gate_pass "$_arch: headless boot image created"

    _iter=1
    while [ "$_iter" -le "$_boots" ]; do
        gate_info "[$_arch] Cold boot $_iter/$_boots"
        _ser="$GATE_OUT/serial-${_arch}-boot${_iter}.log"
        _err="$GATE_OUT/qemu-${_arch}-boot${_iter}.err"
        rm -f "$_ser" "$_err"

        acquire_bootslot
        if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
            mkdir -p "$(dirname "$X86_ALLOW")"
            printf '%s %s\n' "$GATE_ID" "$$" > "$X86_ALLOW"
            CREATED_X86_ALLOW=1
        fi

        if /usr/bin/python3 -u - "$_arch" "$_iter" "$_img" "$_ser" "$_err" "$_timeout" "$SMP" \
            "$QEMU_AARCH64" "$FW_ARM64" "$QEMU_X86_64" "$FW_AMD64" <<'PY'
import os, re, select, subprocess, sys, time

(arch, boot_idx, img, ser_path, err_path, timeout_s, smp,
 qemu_arm64, fw_arm64, qemu_amd64, fw_amd64) = sys.argv[1:12]
timeout_s = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu_arm64,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf",
        "-cpu", "host",
        "-smp", smp,
        "-m", "2G",
        "-snapshot",
        "-bios", fw_arm64,
        "-drive", f"if=none,id=root,format=raw,cache=writeback,file={img}",
        "-device", "virtio-blk-pci,drive=root,disable-legacy=on",
        "-device", "virtio-rng-device",
        "-display", "none", "-monitor", "none", "-no-reboot", "-serial", "stdio",
    ]
else:
    cmd = [
        qemu_amd64,
        "-M", "q35",
        "-cpu", "Penryn",
        "-m", "2G",
        "-accel", "tcg",
        "-snapshot",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw_amd64}",
        "-drive", f"if=none,id=root,format=raw,cache=writeback,file={img}",
        "-device", "virtio-blk-pci,drive=root,disable-legacy=on",
        "-device", "virtio-rng-pci",
        "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio",
    ]

ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
t0 = time.monotonic()
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
fd = proc.stdout.fileno()
buf = bytearray()
deadline = t0 + timeout_s

def pump(wait=0.05):
    r, _, _ = select.select([fd], [], [], wait)
    if r:
        chunk = os.read(fd, 8192)
        if chunk:
            buf.extend(chunk)
            ser_f.write(chunk)
            ser_f.flush()
            return True
    return False

def wait_for(pat, start=0):
    while time.monotonic() < deadline:
        pump(0.05)
        data = bytes(buf[start:])
        if b"panic(" in data or b"Kernel Panic" in data or b"Debugger called:" in data or b"preemption_level" in data:
            time.sleep(0.5); pump(0.1)
            raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: kernel panic / preemption_level fault detected")
        if re.search(pat, data):
            return len(buf)
        if proc.poll() is not None:
            raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: QEMU exited early rc={proc.returncode}")
    raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: timed out waiting for {pat!r}")

def send_paced(s):
    for ch in s.encode():
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.01)

try:
    pos = wait_for(rb"login:")
    elapsed = time.monotonic() - t0
    print(f"  [{arch} boot {boot_idx}] reached login: in {elapsed:.2f}s", flush=True)
    time.sleep(0.25)
    send_paced("root\n")
    t_login = min(deadline, time.monotonic() + 30.0)
    while time.monotonic() < t_login:
        pump(0.05)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n"); pos = len(buf)
        elif re.search(rb"[#$]\s*$", tail):
            break

    cmd_pos = len(buf)
    send_paced(
        "uname -a; "
        "CORPSES=$(find /Library/Logs/DiagnosticReports /tmp -maxdepth 2 "
        "\\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null | wc -l | tr -d ' '); "
        "printf 'RC_CORPSES=%s\\n' \"$CORPSES\"; "
        "printf 'P1_LIVE40_%s\\n' 'OK'\n"
    )
    wait_for(rb"P1_LIVE40_OK", start=cmd_pos)

    full_text = bytes(buf).decode("utf-8", "replace").replace("\r", "")
    cmd_text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")

    if "BSD root:" not in full_text:
        raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: missing BSD root mount log")
    if "IOVirtIOBlock" not in full_text and "Got boot device" not in full_text:
        raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: missing VirtIO block activity")
    if arch == "amd64" and "IOAPIC:" not in full_text:
        raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: missing IOAPIC registration log")

    m_rc = re.search(r"RC_CORPSES=(\d+)", cmd_text)
    corpses = int(m_rc.group(1)) if m_rc else -1
    if corpses != 0:
        raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: unexpected crash corpses={corpses}")

finally:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
    ser_f.close()
    err_f.close()
PY
        then
            release_bootslot
            if [ "$_arch" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
                rm -f "$X86_ALLOW" 2>/dev/null || true
                CREATED_X86_ALLOW=0
            fi
            gate_assert_serial_clean "$_ser"
            gate_pass "$_arch: cold boot $_iter/$_boots clean (userspace reached, active interrupts, 0 panics, 0 corpses)"
        else
            release_bootslot
            if [ "$_arch" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
                rm -f "$X86_ALLOW" 2>/dev/null || true
                CREATED_X86_ALLOW=0
            fi
            gate_fail "$_arch: cold boot $_iter/$_boots failed (see $_ser)"
            [ -f "$_ser" ] && tail -n 30 "$_ser" >&2
            return 1
        fi
        _iter=$((_iter + 1))
    done

    rm -f "$_img" "${_img}.sha256" "${_img%.img}.esp.img" "${_img%.img}.hfs.img" "${_img%.img}.build.json" "${_img%.img}.manifest.txt"
}

for _a in $GATE_ARCHES; do
    check_arch_binary "$_a"
    if [ "$GATE_HOST_ONLY" -eq 0 ]; then
        run_cold_boots "$_a"
    fi
done

printf '\n=== [%s] SUMMARY: PASSES=%d FAILS=%d ===\n' "$GATE_ID" "$PASSES" "$FAILS"
[ "$FAILS" -eq 0 ]
