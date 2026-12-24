#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# P1-LIVE-41: Verify EdenAHCIPort AHCI 1.3.1 port-engine ordering, per-port
# slot-0 command serialization across IOLockSleepDeadline (ASan/UBSan host
# unit test), ARM64/x86 DMA/MMIO memory barriers, ISR PORT_IS_TFES latching,
# release/acquire disk readiness publication, dual-arch binary hygiene, and
# consecutive headless AHCI root-disk cold boots (20x arm64 HVF by default
# with eden-desktop.sh's exact -smp 2 + GPU/HID/HDA/net device set) with
# 0 "cannot mount root" / "errno = 19" / panics / corpses.
#
# Usage: sh tools/tests/unittests/kernel/p1_live41_ahci_mountroot_gate.sh [--arch arm64|amd64|both] [--host-only]
set -u

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/../../lib/gate-common.sh"
gate_init "P1-LIVE-41-AHCI-MOUNTROOT" "$@"
if [ -n "${P1_LIVE41_OUT:-}" ]; then
    GATE_OUT="$P1_LIVE41_OUT"
    mkdir -p "$GATE_OUT"
fi

PASSES=0
FAILS=0
gate_pass() { PASSES=$((PASSES + 1)); printf 'PASS: %s\n' "$*"; }
gate_fail() { FAILS=$((FAILS + 1)); printf 'FAIL: %s\n' "$*" >&2; }

ARM64_BOOTS="${P1_LIVE41_ARM64_BOOTS:-20}"
AMD64_BOOTS="${P1_LIVE41_AMD64_BOOTS:-1}"
ARM64_TIMEOUT="${P1_LIVE41_ARM64_TIMEOUT:-120}"
AMD64_TIMEOUT="${P1_LIVE41_AMD64_TIMEOUT:-360}"
SMP="${P1_LIVE41_SMP:-2}"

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

# --- Phase 1: Static source audit + host ASan/UBSan serialization test ---
gate_info "Phase 1: Static source audit (AHCI 1.3.1 ordering, slot-0 serialization, DMA barriers, atomic readiness)"
AHCI_H="$GATE_ROOT/Kernel/Extensions/EdenAHCIPort/EdenAHCIPort.h"
AHCI_CPP="$GATE_ROOT/Kernel/Extensions/EdenAHCIPort/EdenAHCIPort.cpp"
AHCI_SERIAL_H="$GATE_ROOT/Kernel/Extensions/EdenAHCIPort/EdenAHCICmdSerial.h"
DISK_CPP="$GATE_ROOT/Kernel/Extensions/EdenAHCIPort/EdenAHCIDisk.cpp"

if /usr/bin/python3 - "$AHCI_H" "$AHCI_CPP" "$DISK_CPP" "$AHCI_SERIAL_H" <<'PY'
import re, sys

hdr = open(sys.argv[1], "r", encoding="utf-8").read()
cpp = open(sys.argv[2], "r", encoding="utf-8").read()
disk = open(sys.argv[3], "r", encoding="utf-8").read()
serial_h = open(sys.argv[4], "r", encoding="utf-8").read()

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

errs = []

# 1. Explicit ARM64 DSB SY & x86 fence helpers + acquire load helper in header
for tok in ("dsb sy", "ahciDmaWriteBarrier", "ahciDmaReadBarrier", "ahciMmioBarrier", "__ATOMIC_ACQUIRE", "EdenAHCICmdSerial.h"):
    if tok not in hdr:
        errs.append(f"EdenAHCIPort.h missing required barrier/atomic/serial token: {tok}")

# 1b. Per-port cmd_busy loop in EdenAHCICmdSerial.h
for tok in ("while (st->cmd_busy", "st->cmd_busy = true", "st->cmd_busy = false", "eden_ahci_serial_begin_stop"):
    if tok not in serial_h:
        errs.append(f"EdenAHCICmdSerial.h missing required slot-0 serialization token: {tok}")

# 2. identifyDevice() must NOT call resetPort() after rebasePort() (AHCI 1.3.1 10.4.2)
ident_body = extract_fn(cpp, r"bool\s+EdenAHCIPort::identifyDevice\s*\([^)]*\)")
if "resetPort(" in ident_body:
    errs.append("identifyDevice() must not issue COMRESET (resetPort) after rebasePort() starts PORT_CMD_ST")

# 3. issueCommand() must serialize slot-0 ownership and emit DMA barriers
issue_body = extract_fn(cpp, r"bool\s+EdenAHCIPort::issueCommand\s*\([^)]*\)")
for tok in ("eden_ahci_serial_acquire", "eden_ahci_serial_wait_dma", "eden_ahci_serial_release"):
    if tok not in issue_body:
        errs.append(f"issueCommand() missing slot-0 serialization call: {tok}")
pos_wbar = issue_body.find("ahciDmaWriteBarrier()")
pos_ci = issue_body.find("portWrite32(portState.port, PORT_CI, 1U)")
pos_rbar = issue_body.find("ahciDmaReadBarrier()")
pos_bcopy = issue_body.find("bcopy((const void *)dmaBuf, buffer, byteCount)")
if pos_wbar < 0 or pos_ci < 0 or pos_wbar > pos_ci:
    errs.append("issueCommand() must emit ahciDmaWriteBarrier() before PORT_CI doorbell write")
if pos_rbar < 0 or pos_bcopy < 0 or pos_rbar > pos_bcopy:
    errs.append("issueCommand() must emit ahciDmaReadBarrier() before copying dmaBuf to caller")
if "fPortErrorIS" not in issue_body:
    errs.append("issueCommand() must check latched fPortErrorIS for PORT_IS_TFES")

# 3b. stop() must drain in-flight commands via eden_ahci_serial_begin_stop
stop_body = extract_fn(cpp, r"void\s+EdenAHCIPort::stop\s*\([^)]*\)")
if "eden_ahci_serial_begin_stop" not in stop_body:
    errs.append("stop() must drain in-flight slot-0 commands via eden_ahci_serial_begin_stop")

# 4. interruptOccurred() must latch PORT_IS_TFES atomically before W1C
isr_body = extract_fn(cpp, r"void\s+EdenAHCIPort::interruptOccurred\s*\([^)]*\)")
if "PORT_IS_TFES" not in isr_body or "__atomic_fetch_or" not in isr_body:
    errs.append("interruptOccurred() must atomically latch PORT_IS_TFES into fPortErrorIS before W1C")

# 5. startPortEngine() must verify CR==0, FRE->FR==1, waitWhileBusy, ST->CR==1
start_eng = extract_fn(cpp, r"bool\s+EdenAHCIPort::startPortEngine\s*\([^)]*\)")
for tok in ("PORT_CMD_CR", "PORT_CMD_FRE", "PORT_CMD_FR", "waitWhileBusy", "PORT_CMD_ST"):
    if tok not in start_eng:
        errs.append(f"startPortEngine() missing AHCI 1.3.1 step: {tok}")

# 6. start() must publish portState.valid with __ATOMIC_RELEASE after identifyDevice()
start_body = extract_fn(cpp, r"bool\s+EdenAHCIPort::start\s*\([^)]*\)")
pos_ident = start_body.find("identifyDevice(")
pos_pub = start_body.find("__atomic_store_n(&portState.valid, true, __ATOMIC_RELEASE)")
pos_reg = start_body.find("diskNub->registerService()")
if pos_ident < 0 or pos_pub < 0 or pos_reg < 0 or not (pos_ident < pos_pub < pos_reg):
    errs.append("start() must publish portState.valid (__ATOMIC_RELEASE) strictly after identifyDevice() and before diskNub->registerService()")

# 7. EdenAHCIDisk::initWithPort() must reject zero-sector ports
disk_init = extract_fn(disk, r"bool\s+EdenAHCIDisk::initWithPort\s*\([^)]*\)")
if "sectorCount(portIndex) == 0" not in disk_init:
    errs.append("EdenAHCIDisk::initWithPort() must guard against zero-sector ports")

if errs:
    for e in errs:
        print(f"AUDIT-ERR: {e}", file=sys.stderr)
    sys.exit(1)
PY
then
    gate_pass "source audit: AHCI 1.3.1 engine ordering, slot-0 serialization, ARM64/x86 DMA barriers, ISR TFES latching, atomic readiness verified"
else
    gate_fail "source audit failed"
fi

gate_info "Phase 1b: Host ASan/UBSan slot-0 command serialization concurrency test"
if sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan \
    "$GATE_ROOT/tools/tests/unittests/kernel/p1_live41_ahci_cmd_serial_test.c" -- -lpthread; then
    gate_pass "host ASan/UBSan p1_live41_ahci_cmd_serial_test PASS"
else
    gate_fail "host ASan/UBSan p1_live41_ahci_cmd_serial_test FAILED"
fi

# --- Phase 2: Binary & symbol checks ---
check_arch_binary() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _kext="$EDEN_SYSROOT/System/Library/Extensions/EdenAHCIPort.kext/Contents/MacOS/EdenAHCIPort"
    [ -f "$_kext" ] || { gate_fail "$_arch: missing $_kext"; return 1; }

    gate_verify_bin "$_arch" "$_kext"
    gate_pass "$_arch: verify-bin.sh PASS (0 leaks, 0 AVX)"

    _cxa=$("$GATE_TC/usr/bin/llvm-nm" -u "$_kext" 2>/dev/null | grep -c 'cxa_atexit' || true)
    if [ "$_cxa" -eq 0 ]; then
        gate_pass "$_arch: 0 ___cxa_atexit undefined symbols"
    else
        gate_fail "$_arch: found $_cxa ___cxa_atexit symbols in EdenAHCIPort"
    fi

    _undef_start=$("$GATE_TC/usr/bin/llvm-nm" -u "$_kext" 2>/dev/null | grep -cE '^__start$|^__stop$' || true)
    if [ "$_undef_start" -eq 0 ]; then
        gate_pass "$_arch: 0 undefined __start/__stop symbols"
    else
        gate_fail "$_arch: found $_undef_start undefined __start/__stop symbols in EdenAHCIPort"
    fi

    if [ "$_arch" = "arm64" ]; then
        _dis="$GATE_OUT/issueCommand-arm64.asm"
        "$GATE_TC/usr/bin/llvm-objdump" -d \
            --disassemble-symbols='__ZN12EdenAHCIPort12issueCommandERNS_9PortStateEhyPvyb' \
            "$_kext" > "$_dis" 2>&1 || true
        _dsb_cnt=$(grep -cE '\bdsb[[:space:]]+sy\b' "$_dis" || true)
        if [ "$_dsb_cnt" -ge 2 ]; then
            gate_pass "arm64: issueCommand disassembly contains $_dsb_cnt dsb sy barriers"
        else
            # Fallback symbol match in case mangling differs
            _dsb_all=$("$GATE_TC/usr/bin/llvm-objdump" -d "$_kext" 2>/dev/null | grep -cE '\bdsb[[:space:]]+sy\b' || true)
            if [ "$_dsb_all" -ge 3 ]; then
                gate_pass "arm64: EdenAHCIPort disassembly contains $_dsb_all dsb sy barriers"
            else
                gate_fail "arm64: expected >=3 dsb sy barriers in EdenAHCIPort disassembly (found $_dsb_all)"
            fi
        fi
    fi
}

# --- Phase 3: Headless AHCI root-disk cold boots ---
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

    _img="$GATE_OUT/p1-live41-${_arch}.img"
    _esp="${_img%.img}.esp.img"
    _hfs="${_img%.img}.hfs.img"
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
    if [ ! -f "$_esp" ] || [ ! -f "$_hfs" ]; then
        gate_fail "$_arch: missing expected ESP/HFS split images ($_esp, $_hfs)"
        return 1
    fi
    gate_pass "$_arch: headless boot image created"

    _iter=1
    while [ "$_iter" -le "$_boots" ]; do
        gate_info "[$_arch] AHCI cold boot $_iter/$_boots"
        _ser="$GATE_OUT/serial-${_arch}-boot${_iter}.log"
        _err="$GATE_OUT/qemu-${_arch}-boot${_iter}.err"
        rm -f "$_ser" "$_err"

        acquire_bootslot
        if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
            mkdir -p "$(dirname "$X86_ALLOW")"
            printf '%s %s\n' "$GATE_ID" "$$" > "$X86_ALLOW"
            CREATED_X86_ALLOW=1
        fi

        if /usr/bin/python3 -u - "$_arch" "$_iter" "$_esp" "$_hfs" "$_ser" "$_err" "$_timeout" "$SMP" \
            "$QEMU_AARCH64" "$FW_ARM64" "$QEMU_X86_64" "$FW_AMD64" <<'PY'
import os, re, select, subprocess, sys, time

(arch, boot_idx, esp_img, hfs_img, ser_path, err_path, timeout_s, smp,
 qemu_arm64, fw_arm64, qemu_amd64, fw_amd64) = sys.argv[1:13]
timeout_s = float(timeout_s)

if arch == "arm64":
    # Match eden-desktop.sh's exact arm64 device set (-smp 2, GPU, HID, HDA, net)
    # while booting EFI from virtio-blk and HFS+ root from AHCI (ahci0.0).
    cmd = [
        qemu_arm64,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf",
        "-cpu", "host",
        "-smp", smp,
        "-m", "2G",
        "-bios", fw_arm64,
        "-drive", f"if=none,id=esp,format=raw,file={esp_img},file.locking=off",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs_img},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1920,yres=1080",
        "-device", "virtio-keyboard-pci,id=vkbd",
        "-device", "virtio-tablet-pci,id=vtab",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-netdev", "user,id=net0",
        "-device", "virtio-net-pci,netdev=net0",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-serial", "stdio",
    ]
else:
    # Q35 ICH9 AHCI attaches both ESP and HFS+ root directly.
    cmd = [
        qemu_amd64,
        "-M", "q35",
        "-cpu", "Penryn",
        "-m", "2G",
        "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp_img},format=raw,file.locking=off",
        "-drive", f"file={hfs_img},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw_amd64}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio",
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
        if b"panic(" in data or b"Kernel Panic" in data or b"Debugger called:" in data:
            time.sleep(0.5); pump(0.1)
            raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: kernel panic detected")
        if b"cannot mount root" in data or b"errno = 19" in data:
            time.sleep(0.5); pump(0.1)
            raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: cannot mount root / errno = 19 detected")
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
        "uname -a; mount | head -n 3; "
        "CORPSES=$(find /Library/Logs/DiagnosticReports /tmp -maxdepth 2 "
        "\\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null | wc -l | tr -d ' '); "
        "printf 'RC_CORPSES=%s\\n' \"$CORPSES\"; "
        "printf 'P1_LIVE41_%s\\n' 'OK'\n"
    )
    wait_for(rb"P1_LIVE41_OK", start=cmd_pos)

    full_text = bytes(buf).decode("utf-8", "replace").replace("\r", "")
    cmd_text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")

    if "BSD root:" not in full_text:
        raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: missing BSD root mount log")
    if "cannot mount root" in full_text or "errno = 19" in full_text:
        raise SystemExit(f"FAIL [{arch} boot {boot_idx}]: cannot mount root / errno = 19 in serial log")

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
            gate_pass "$_arch: AHCI cold boot $_iter/$_boots clean (0 cannot mount root, 0 errno=19, 0 panics, 0 corpses)"
        else
            release_bootslot
            if [ "$_arch" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
                rm -f "$X86_ALLOW" 2>/dev/null || true
                CREATED_X86_ALLOW=0
            fi
            gate_fail "$_arch: AHCI cold boot $_iter/$_boots failed (see $_ser)"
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
