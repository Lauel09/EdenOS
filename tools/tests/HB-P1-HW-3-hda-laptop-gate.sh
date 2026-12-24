#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-HW-3-hda-laptop-gate.sh -- P1-HW-3 regression gate for Intel Ice Lake
# HDA (8086:34C8, class 0401) + Realtek ALC256 matching and real-hardware
# controller/codec initialization, plus live arm64 HVF ich9-intel-hda +
# hda-duplex audio probe verification.
#
# Usage:
#   sh tools/tests/HB-P1-HW-3-hda-laptop-gate.sh [--arch arm64|amd64|both] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-P1-HW-3"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "P1-HW-3-hda-laptop" "$@"

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/kernel/p1_hw3_hda_match_test.c"
PLIST_SRC="$GATE_ROOT/Kernel/Extensions/EdenIntelHDA/Info.plist"

[ -f "$UNIT_SRC" ] || gate_die "Missing unit test source: $UNIT_SRC"
[ -f "$PLIST_SRC" ] || gate_die "Missing Info.plist: $PLIST_SRC"

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

gate_info "[host] Running ASan/UBSan Info.plist & HDA real-hardware helper unit test"
gate_verify_code --asan "$UNIT_SRC"

HOST_UNIT_BIN="$GATE_OUT/p1_hw3_hda_match_test_host"
clang -O2 -Wall -Wextra -Werror -std=c11 "$UNIT_SRC" -o "$HOST_UNIT_BIN"

run_qemu_hda_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_timeout" <<'PY'
import os
import re
import select
import subprocess
import sys
import time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, timeout_s = sys.argv[1:10]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", bios,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-smp", "2", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "ls -la /dev/edenaudio*",
    "/usr/local/bin/HB-L6-audio-probe; echo P1_HW_3_AUDIO_RC=$?",
    "CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE '\\.(crash|ips)$' || true); echo P1_HW_3_CRASHES=$CRASHES",
    "printf 'P1_HW_3_%s=1\\n' DONE",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
panic_seen = False
done_re = re.compile(r"P1_HW_3_DONE=1")
panic_re = re.compile(r"panic\(cpu|Kernel Panic|Spinlock timeout|Debugger called", re.IGNORECASE)

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if panic_re.search(text[-4000:]):
                panic_seen = True
                time.sleep(1.0)
                break
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and (
                "root@localhost" in text[login_pos:]
                or "~ #" in text[login_pos:]
                or "~#" in text[login_pos:]
            ):
                sent_cmds = True
                time.sleep(0.5)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and done_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

for line in clean.splitlines():
    if any(k in line for k in ("EdenIntelHDA:", "/dev/edenaudio", "HB-L6-AUDIO", "PASS", "FAIL", "P1_HW_3_")):
        print(f"  [{arch}] {line}")

elapsed = time.monotonic() - start
if panic_seen or panic_re.search(clean):
    print(f"P1-HW-3-GATE-FAIL [{arch}] reason=kernel_panic elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if not done:
    print(f"P1-HW-3-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "EdenIntelHDA: ready" not in clean:
    print(f"P1-HW-3-GATE-FAIL [{arch}] reason=hda_not_ready elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-L6-AUDIO-PROBE-PASS" not in clean or "P1_HW_3_AUDIO_RC=0" not in clean:
    print(f"P1-HW-3-GATE-FAIL [{arch}] reason=audio_probe_failed elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "P1_HW_3_CRASHES=0" not in clean:
    print(f"P1-HW-3-GATE-FAIL [{arch}] reason=crash_reports_present elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"P1-HW-3-QEMU-PASS [{arch}] FAILS=0 crashes=0 elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _kext_bin="$EDEN_SYSROOT/System/Library/Extensions/EdenIntelHDA.kext/Contents/MacOS/EdenIntelHDA"
    _kext_plist="$EDEN_SYSROOT/System/Library/Extensions/EdenIntelHDA.kext/Contents/Info.plist"
    [ -f "$_kext_bin" ] || gate_die "[$_arch] Staged EdenIntelHDA kext missing: $_kext_bin"
    [ -f "$_kext_plist" ] || gate_die "[$_arch] Staged EdenIntelHDA Info.plist missing: $_kext_plist"

    gate_info "[$_arch] Verifying staged EdenIntelHDA.kext binary & Info.plist"
    gate_verify_bin "$_arch" "$_kext_bin"
    "$HOST_UNIT_BIN" "$_kext_plist"

    if [ "$GATE_HOST_ONLY" -eq 1 ]; then
        gate_info "[$_arch] --host-only PASS"
        return 0
    fi

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
    [ "$_arch" = "amd64" ] && _timeout=420

    gate_info "[$_arch] Building cold boot image"
    gate_acquire_lock
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    gate_release_lock

    gate_info "[$_arch] Booting QEMU (ich9-intel-hda + hda-duplex) and running audio probe"
    run_qemu_hda_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

echo "FAILS=0"
gate_info "ALL PASS (arches=$GATE_ARCHES)"
