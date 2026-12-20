#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P8-HW-1-edenboot-ab-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) gate for
# P8-HW-1: EdenBoot UEFI 2.10 Bare-Metal Readiness, Panic-Safe A/B Slot
# Rollback, and edenslotctl userspace CLI.
#
# Usage: tools/tests/HB-P8-HW-1-edenboot-ab-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p8-hw-1-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        -h|--help) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]"; exit 0 ;;
        *) echo "Invalid argument: $1" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
SMP="${P8_HW1_SMP:-2}"
ARM64_TIMEOUT="${P8_HW1_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P8_HW1_AMD64_TIMEOUT:-420}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-HW-1 %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-5 6 7 8 4 1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-HW-1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

normalize_mbr() {
    python3 - "$1" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PY
}

get_esp_offset_bytes() {
    python3 - "$1" <<'PY'
import struct, sys
img = sys.argv[1]
with open(img, "rb") as f:
    # Check GPT header at LBA 1
    f.seek(512)
    hdr = f.read(92)
    if hdr[:8] == b"EFI PART":
        part_lba, num_parts, part_sz = struct.unpack_from("<QII", hdr, 72)
        f.seek(part_lba * 512)
        esp_guid = bytes.fromhex("28732ac11ff8d211ba4b00a0c93ec93b")
        for _ in range(num_parts):
            ent = f.read(part_sz)
            if ent[:16] == esp_guid:
                first_lba = struct.unpack_from("<Q", ent, 32)[0]
                print(first_lba * 512)
                sys.exit(0)
    # Fallback to MBR
    f.seek(446)
    for _ in range(4):
        e = f.read(16)
        if e[4] in (0x0B, 0x0C, 0xEF, 0x06):
            lba = struct.unpack_from("<I", e, 8)[0]
            print(lba * 512)
            sys.exit(0)
sys.exit(1)
PY
}

audit_binary() {
    local path="$1" want_arch="$2"
    [ -f "$path" ] || { echo "FAIL: missing $path" >&2; return 1; }
    local got_arch
    got_arch=$(lipo -archs "$path" 2>/dev/null || true)
    [ "$got_arch" = "$want_arch" ] || { echo "FAIL: $path arch=$got_arch want=$want_arch" >&2; return 1; }
    if otool -L "$path" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/|/System/Volumes/'; then
        echo "FAIL: host path leak in otool -L $path" >&2
        otool -L "$path" >&2
        return 1
    fi
    return 0
}

run_qemu_boot() {
    local ser_log="$1" qemu_log="$2" cmd="$3" marker="$4" timeout_s="$5"
    shift 5
    rm -f "$ser_log" "$qemu_log"
    python3 -u - "$ser_log" "$qemu_log" "$cmd" "$marker" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
ser_p, qerr_p, cmd, marker, timeout_s = sys.argv[1:6]
argv = sys.argv[6:]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")
ser_f = open(ser_p, "wb")
err_f = open(qerr_p, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c:
                ser_f.write(c); ser_f.flush(); buf.extend(c); return len(c)
        except BlockingIOError:
            pass
    return 0

def send_paced(s):
    for ch in s:
        proc.stdin.write(ch.encode("utf-8")); proc.stdin.flush(); pump(0.0); time.sleep(0.02)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data): return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t = time.time() + 2.0
            while time.time() < t: pump(0.1)
            print("SERIAL-FAIL: kernel panic detected", flush=True); return -2
        if proc.poll() is not None:
            pump(0.0)
            if re.search(pat, bytes(buf[start:])): return len(buf)
            print(f"SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True); return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"SERIAL-FAIL: no login prompt (rc={pos})", flush=True); rc = 1
    else:
        time.sleep(0.5); send_paced("root\n")
        t_end = min(deadline, time.time() + 45.0); ok = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send_paced("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail): ok = True; break
        if not ok:
            send_paced("echo P8HW1-SHELL-$((6*7))\n")
            if wait_for(rb"P8HW1-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True); time.sleep(0.6); pump(0.0)
            proc.terminate()
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
}

FAILS=0
record_fail() { echo "FAIL: $*" >&2; FAILS=$((FAILS + 1)); }

echo "=== Phase 1: Host & Static Verification ==="

# 1.1 PE32+ EFI validation
python3 "$ROOT/tools/image/pe.py" "$ROOT/tools/bootloader/BOOTX64.EFI" >/dev/null || record_fail "BOOTX64.EFI PE32+ invalid"
python3 "$ROOT/tools/image/pe.py" "$ROOT/tools/bootloader/BOOTAA64.EFI" >/dev/null || record_fail "BOOTAA64.EFI PE32+ invalid"
echo "PASS: PE32+ EFI headers validated (BOOTX64.EFI + BOOTAA64.EFI)"

# 1.2 Static source hygiene
if grep -q 'KERNEL_MIN_PHYS' "$ROOT/tools/bootloader/uefi_stub_arm64.c"; then
    record_fail "hardcoded KERNEL_MIN_PHYS still present in uefi_stub_arm64.c"
fi
if ! grep -q 'MAX_BOOT_CPUS 128' "$ROOT/tools/bootloader/uefi_stub_arm64.c"; then
    record_fail "MAX_BOOT_CPUS < 128 in uefi_stub_arm64.c"
fi
if ! grep -q 'eden_ci_probe=1' "$ROOT/tools/bootloader/uefi_stub.c"; then
    record_fail "0x6000 probe not gated behind eden_ci_probe=1 in uefi_stub.c"
fi
echo "PASS: Static bare-metal hygiene checks"

# 1.3 Host unit test for edenboot_common.c
cc -O2 -Wall -Wextra -DEDENBOOT_HOST_TEST -I"$ROOT/tools/bootloader" \
    -o "$OUT/hb-p8-hw-1-unit-test" \
    "$ROOT/tools/tests/HB-P8-HW-1-unit-test.c" \
    "$ROOT/tools/bootloader/edenboot_common.c"
"$OUT/hb-p8-hw-1-unit-test" || record_fail "HB-P8-HW-1-unit-test failed"

# 1.4 Host edenslotctl CLI lifecycle test
cc -O2 -Wall -Wextra -DEDENBOOT_HOST_TEST -I"$ROOT/tools/bootloader" \
    -o "$OUT/edenslotctl-host" \
    "$ROOT/BSD/usr.sbin/edenslotctl/edenslotctl.c" \
    "$ROOT/tools/bootloader/edenboot_common.c"
HOST_ESP="$OUT/host-esp"
rm -rf "$HOST_ESP"
mkdir -p "$HOST_ESP"
"$OUT/edenslotctl-host" set-pending B --tries 3 --esp "$HOST_ESP" >/dev/null
"$OUT/edenslotctl-host" status --json --esp "$HOST_ESP" | grep -q '"pending_slot": "B"' || record_fail "host edenslotctl set-pending failed"
"$OUT/edenslotctl-host" mark-healthy --esp "$HOST_ESP" >/dev/null
"$OUT/edenslotctl-host" status --json --esp "$HOST_ESP" | grep -q '"active_slot": "B"' || record_fail "host edenslotctl mark-healthy failed"
"$OUT/edenslotctl-host" rollback --esp "$HOST_ESP" >/dev/null
"$OUT/edenslotctl-host" status --json --esp "$HOST_ESP" | grep -q '"active_slot": "A"' || record_fail "host edenslotctl rollback failed"
"$OUT/edenslotctl-host" boot-menu-once --esp "$HOST_ESP" >/dev/null
"$OUT/edenslotctl-host" status --json --esp "$HOST_ESP" | grep -q '"boot_menu_once": true' || record_fail "host edenslotctl boot-menu-once failed"
echo "PASS: Host edenslotctl lifecycle test"

# 1.5 Sysroot binary hygiene
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    audit_binary "$SYSROOT_ARM64/usr/sbin/edenslotctl" arm64 || record_fail "arm64 edenslotctl binary hygiene"
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    audit_binary "$SYSROOT_AMD64/usr/sbin/edenslotctl" x86_64 || record_fail "amd64 edenslotctl binary hygiene"
fi
echo "PASS: Sysroot edenslotctl binary hygiene"

run_arch_gate() {
    local a="$1"
    local mk_arch sysroot hfs_free fw timeout_s
    local base_img img1 img2 esp_off kernel_tmp

    if [ "$a" = "arm64" ]; then
        mk_arch="arm64"; sysroot="$SYSROOT_ARM64"; hfs_free=256; fw="$FW_ARM64"; timeout_s="$ARM64_TIMEOUT"
    else
        mk_arch="x86_64"; sysroot="$SYSROOT_AMD64"; hfs_free=640; fw="$FW_AMD64"; timeout_s="$AMD64_TIMEOUT"
    fi

    echo "=== Phase 2 ($a): Building real disk image ==="
    base_img="$OUT/eden-p8hw1-$a-base.img"
    img1="$OUT/eden-p8hw1-$a-boot1.img"
    img2="$OUT/eden-p8hw1-$a-boot2.img"
    rm -f "$base_img" "$img1" "$img2"

    acquire_buildlock
    sh "$ROOT/tools/mkimage.sh" --arch "$mk_arch" --format real --hfs-free-mb "$hfs_free" \
        --root "$sysroot" -o "$base_img" >"$OUT/mkimage-$a.log" 2>&1
    normalize_mbr "$base_img"
    release_buildlock

    esp_off=$(get_esp_offset_bytes "$base_img")
    echo "INFO ($a): ESP partition byte offset = $esp_off"

    # ---- Boot 1: Legacy compat + eden_ebs_test=1 + hardware handoff + edenslotctl ----
    cp "$base_img" "$img1"
    printf 'eden_ebs_test=1\n' > "$OUT/boot-args-$a.txt"
    MTOOLS_SKIP_CHECK=1 mcopy -o -i "$img1@@$esp_off" "$OUT/boot-args-$a.txt" ::/boot-args

    local qemu_args=()
    if [ "$a" = "arm64" ]; then
        qemu_args=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -smp "$SMP" -m 2048 -nographic -no-reboot
            -drive "if=pflash,format=raw,readonly=on,file=$fw"
            -drive "if=none,id=hd0,format=raw,file=$img1"
            -device virtio-blk-pci,drive=hd0
            -device ramfb)
    else
        qemu_args=(qemu-system-x86_64 -M q35 -cpu Penryn -accel tcg
            -smp "$SMP" -m 2048 -nographic -no-reboot
            -drive "if=pflash,format=raw,readonly=on,file=$fw"
            -drive "if=none,id=hd0,format=raw,file=$img1"
            -device ahci,id=ahci -device ide-hd,drive=hd0,bus=ahci.0)
    fi

    local guest_cmd1='rm -rf /tmp/p8hw1 && mkdir -p /tmp/p8hw1 && /usr/sbin/edenslotctl set-pending B --tries 2 --esp /tmp/p8hw1 && /usr/sbin/edenslotctl status --json --esp /tmp/p8hw1 | grep -q "\"pending_slot\": \"B\"" && /usr/sbin/edenslotctl mark-healthy --esp /tmp/p8hw1 && /usr/sbin/edenslotctl status --json --esp /tmp/p8hw1 | grep -q "\"active_slot\": \"B\"" && /usr/sbin/edenslotctl rollback --esp /tmp/p8hw1 && /usr/sbin/edenslotctl status --json --esp /tmp/p8hw1 | grep -q "\"active_slot\": \"A\"" && echo P8HW1-BOOT1-OK'

    echo "=== Phase 2 ($a): Boot 1 (eden_ebs_test=1 + edenslotctl) ==="
    acquire_bootslot
    if ! run_qemu_boot "$OUT/serial-$a-boot1.log" "$OUT/qemu-$a-boot1.err" "$guest_cmd1" "P8HW1-BOOT1-OK" "$timeout_s" "${qemu_args[@]}"; then
        record_fail "$a Boot 1 failed"
    fi
    release_bootslot

    if ! grep -q "ExitBootServices refused" "$OUT/serial-$a-boot1.log" ||
       ! grep -qE "ExitBootServices OK on attempt 2|ExitBootServices \(attempt 2\)" "$OUT/serial-$a-boot1.log"; then
        record_fail "$a Boot 1: missing ExitBootServices attempt 1->2 retry in serial log"
    else
        echo "PASS ($a): ExitBootServices zero-alloc retry verified (attempt 1 refused -> attempt 2 OK)"
    fi
    if ! grep -q "SMBIOS" "$OUT/serial-$a-boot1.log" || ! grep -q "ACPI" "$OUT/serial-$a-boot1.log"; then
        record_fail "$a Boot 1: missing SMBIOS/ACPI discovery in serial log"
    else
        echo "PASS ($a): SMBIOS + ACPI firmware table discovery verified"
    fi
    if grep -qE 'panic\(|Kernel Panic|Kernel panic|Debugger called:' "$OUT/serial-$a-boot1.log"; then
        record_fail "$a Boot 1: kernel panic detected"
    fi

    # ---- Boot 2: Live Panic-Safe A/B Slot Rollback (corrupt Slot B -> Slot A) ----
    cp "$base_img" "$img2"
    kernel_tmp="$OUT/kernel-$a.bin"
    rm -f "$kernel_tmp"
    if MTOOLS_SKIP_CHECK=1 mcopy -i "$img2@@$esp_off" ::/EFI/KERNEL "$kernel_tmp" 2>/dev/null; then
        MTOOLS_SKIP_CHECK=1 mdel -i "$img2@@$esp_off" ::/EFI/KERNEL
    elif MTOOLS_SKIP_CHECK=1 mcopy -i "$img2@@$esp_off" ::/BOOT/KERNEL "$kernel_tmp" 2>/dev/null; then
        MTOOLS_SKIP_CHECK=1 mdel -i "$img2@@$esp_off" ::/BOOT/KERNEL
    else
        record_fail "$a Boot 2: could not extract kernel from ESP"
        return 0
    fi
    MTOOLS_SKIP_CHECK=1 mmd -i "$img2@@$esp_off" ::/EFI/EDEN 2>/dev/null || true
    MTOOLS_SKIP_CHECK=1 mmd -i "$img2@@$esp_off" ::/EFI/EDEN/slot-A 2>/dev/null || true
    MTOOLS_SKIP_CHECK=1 mmd -i "$img2@@$esp_off" ::/EFI/EDEN/slot-B 2>/dev/null || true
    MTOOLS_SKIP_CHECK=1 mcopy -o -i "$img2@@$esp_off" "$kernel_tmp" ::/EFI/EDEN/slot-A/kernelcache
    printf 'CORRUPT-SLOT-B-KERNELCACHE-FOR-ROLLBACK-TEST\n' > "$OUT/corrupt-$a.bin"
    MTOOLS_SKIP_CHECK=1 mcopy -o -i "$img2@@$esp_off" "$OUT/corrupt-$a.bin" ::/EFI/EDEN/slot-B/kernelcache
    cat > "$OUT/EdenBoot-$a.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>ActiveSlot</key><string>A</string>
  <key>PendingSlot</key><string>B</string>
  <key>TriesRemaining</key><integer>1</integer>
  <key>SlotAUUID</key><string></string>
  <key>SlotBUUID</key><string></string>
  <key>DataUUID</key><string></string>
  <key>DefaultBootArgs</key><string></string>
  <key>BootMenuOnce</key><false/>
  <key>LastFailedSlot</key><string></string>
</dict>
</plist>
PLIST
    MTOOLS_SKIP_CHECK=1 mcopy -o -i "$img2@@$esp_off" "$OUT/EdenBoot-$a.plist" ::/EFI/EDEN/EdenBoot.plist

    if [ "$a" = "arm64" ]; then
        qemu_args=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -smp "$SMP" -m 2048 -nographic -no-reboot
            -drive "if=pflash,format=raw,readonly=on,file=$fw"
            -drive "if=none,id=hd0,format=raw,file=$img2"
            -device virtio-blk-pci,drive=hd0
            -device ramfb)
    else
        qemu_args=(qemu-system-x86_64 -M q35 -cpu Penryn -accel tcg
            -smp "$SMP" -m 2048 -nographic -no-reboot
            -drive "if=pflash,format=raw,readonly=on,file=$fw"
            -drive "if=none,id=hd0,format=raw,file=$img2"
            -device ahci,id=ahci -device ide-hd,drive=hd0,bus=ahci.0)
    fi

    local guest_cmd2='BA=$(sysctl -n kern.bootargs); echo "BOOTARGS=$BA"; echo "$BA" | grep -q "eden_slot=A" && echo "$BA" | grep -q "eden_rollback_from=B" && echo P8HW1-BOOT2-OK'

    echo "=== Phase 2 ($a): Boot 2 (Live A/B Rollback B -> A) ==="
    acquire_bootslot
    if ! run_qemu_boot "$OUT/serial-$a-boot2.log" "$OUT/qemu-$a-boot2.err" "$guest_cmd2" "P8HW1-BOOT2-OK" "$timeout_s" "${qemu_args[@]}"; then
        record_fail "$a Boot 2 (A/B rollback) failed"
    fi
    release_bootslot

    # Verify EdenBoot.plist on ESP persisted LastFailedSlot=B and cleared PendingSlot
    rm -f "$OUT/EdenBoot-$a-after.plist"
    if MTOOLS_SKIP_CHECK=1 mcopy -i "$img2@@$esp_off" ::/EFI/EDEN/EdenBoot.plist "$OUT/EdenBoot-$a-after.plist"; then
        if python3 - "$OUT/EdenBoot-$a-after.plist" <<'PY'
import re, sys
txt = open(sys.argv[1], "r", encoding="utf-8").read()
def get_val(k, tag):
    m = re.search(rf"<key>{k}</key>\s*<{tag}>(.*?)</{tag}>", txt, re.S)
    return m.group(1) if m else None
assert get_val("ActiveSlot", "string") == "A", f"ActiveSlot={get_val('ActiveSlot', 'string')!r}"
assert get_val("PendingSlot", "string") == "", f"PendingSlot={get_val('PendingSlot', 'string')!r}"
assert get_val("TriesRemaining", "integer") == "0", f"TriesRemaining={get_val('TriesRemaining', 'integer')!r}"
assert get_val("LastFailedSlot", "string") == "B", f"LastFailedSlot={get_val('LastFailedSlot', 'string')!r}"
PY
        then
            echo "PASS ($a): ESP EdenBoot.plist persisted rollback (ActiveSlot=A, LastFailedSlot=B, PendingSlot='', TriesRemaining=0)"
        else
            record_fail "$a Boot 2: ESP EdenBoot.plist did not persist rollback state"
            cat "$OUT/EdenBoot-$a-after.plist" >&2
        fi
    else
        record_fail "$a Boot 2: could not read updated EdenBoot.plist from ESP"
    fi

    if grep -qE 'panic\(|Kernel Panic|Kernel panic|Debugger called:' "$OUT/serial-$a-boot2.log"; then
        record_fail "$a Boot 2: kernel panic detected"
    fi

    echo "=== Phase 2 ($a): COMPLETE ==="
}

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch_gate arm64
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch_gate amd64
fi

echo "=== HB-P8-HW-1 SUMMARY: FAILS=$FAILS (arch=$ARCH) ==="
exit "$FAILS"
