#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# p1_live58_hda_spinlock_gate.sh -- P1-LIVE-58 regression gate for EdenIntelHDA
# MMIO-under-spinlock and arm64 virtualized LOCK_PANIC_TIMEOUT.
#
# Boots arm64 HVF (-smp 4) with ich9-intel-hda + hda-duplex + virtio-gpu-pci,
# runs multi-thread /dev/edenaudio0 stress inside the guest while firing rapid
# QMP screendumps concurrently to contend on QEMU's BQL, and asserts FAILS=0
# and zero kernel panics / spinlock timeouts / SIGSEGV / corpses.
#
# Usage:
#   sh tools/tests/unittests/kernel/p1_live58_hda_spinlock_gate.sh [--arch arm64] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/p1_live58_hda_spinlock_stress}"
    DURATION="${STRESS_DURATION:-18}"
    OUT="/tmp/p1-live58-hda-spinlock.out"
    ERR="/tmp/p1-live58-hda-spinlock.err"

    if [ ! -x "$PROBE" ]; then
        echo "P1-LIVE-58-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" "$DURATION" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'p1_live58|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^P1-LIVE-58-STRESS-DONE$" "$OUT"; then
        echo "P1-LIVE-58-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "P1-LIVE-58-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "P1-LIVE-58-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/../../lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-P1-LIVE-58"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "P1-LIVE-58-hda-spinlock" "$@"

PROBE_SRC="$SCRIPT_DIR/p1_live58_hda_spinlock_stress.c"
AUDIO_HDR_DIR="$GATE_ROOT/Kernel/Extensions/IOAudioFamily"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing stress source: $PROBE_SRC"
[ -f "$AUDIO_HDR_DIR/IOAudioTypes.h" ] || gate_die "Missing IOAudioTypes.h in $AUDIO_HDR_DIR"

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

run_qemu_stress() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _qmp_pipe="$_outdir/qmp"
    _ppm="$_outdir/screendump.ppm"

    rm -f "${_qmp_pipe}.in" "${_qmp_pipe}.out" "$_ppm"

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_qmp_pipe" "$_ppm" "$_timeout" <<'PY'
import json
import os
import re
import select
import subprocess
import sys
import threading
import time

(arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path,
 qmp_pipe, ppm_path, timeout_s) = sys.argv[1:12]
timeout = float(timeout_s)

qmp_in_path = f"{qmp_pipe}.in"
qmp_out_path = f"{qmp_pipe}.out"
for p in (qmp_in_path, qmp_out_path):
    if os.path.exists(p):
        os.unlink(p)
os.mkfifo(qmp_in_path)
os.mkfifo(qmp_out_path)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "4",
        "-bios", bios,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-device", "virtio-gpu-pci",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-chardev", f"pipe,id=qmp0,path={qmp_pipe}",
        "-mon", "chardev=qmp0,mode=control",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-smp", "4", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-device", "virtio-gpu-pci",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-chardev", f"pipe,id=qmp0,path={qmp_pipe}",
        "-mon", "chardev=qmp0,mode=control",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/p1_live58_hda_spinlock_gate.sh --guest",
    "echo P1_LIVE_58_END_RC=$?",
]

qmp_stop = threading.Event()
qmp_start = threading.Event()
qmp_stats = {"dumps": 0, "errors": 0}


def qmp_screendump_loop():
    fd_in = None
    fd_out = None
    try:
        # Open FIFOs so QEMU's chardev pipe open does not block boot.
        # QEMU opens .in for RDWR/RDONLY and .out for WRONLY/RDWR.
        fd_in = os.open(qmp_in_path, os.O_RDWR)
        fd_out = os.open(qmp_out_path, os.O_RDWR)
        # Drain QMP greeting
        buf = b""
        t_greet = time.monotonic()
        while b"\n" not in buf and time.monotonic() - t_greet < 15.0:
            r, _, _ = select.select([fd_out], [], [], 0.2)
            if r:
                chunk = os.read(fd_out, 4096)
                if not chunk:
                    break
                buf += chunk
        os.write(fd_in, b'{"execute":"qmp_capabilities"}\n')
        t_cap = time.monotonic()
        buf = b""
        while b"\n" not in buf and time.monotonic() - t_cap < 5.0:
            r, _, _ = select.select([fd_out], [], [], 0.2)
            if r:
                chunk = os.read(fd_out, 4096)
                if not chunk:
                    break
                buf += chunk

        if not qmp_start.wait(timeout=timeout):
            return

        req = (json.dumps({
            "execute": "screendump",
            "arguments": {"filename": ppm_path},
        }) + "\n").encode("utf-8")
        while not qmp_stop.is_set():
            os.write(fd_in, req)
            line = b""
            t_req = time.monotonic()
            while b"\n" not in line and not qmp_stop.is_set() and time.monotonic() - t_req < 5.0:
                r, _, _ = select.select([fd_out], [], [], 0.1)
                if r:
                    chunk = os.read(fd_out, 4096)
                    if not chunk:
                        break
                    line += chunk
            if not line:
                break
            qmp_stats["dumps"] += 1
            time.sleep(0.015)
    except Exception:
        qmp_stats["errors"] += 1
    finally:
        for fd in (fd_in, fd_out):
            if fd is not None:
                try:
                    os.close(fd)
                except Exception:
                    pass


qmp_thread = threading.Thread(target=qmp_screendump_loop, daemon=True)
qmp_thread.start()

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
panic_seen = False
end_re = re.compile(r"P1_LIVE_58_END_RC=(\d+)")
panic_re = re.compile(r"panic\(cpu|Spinlock timeout|Debugger called", re.IGNORECASE)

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
                qmp_start.set()
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    qmp_stop.set()
    qmp_start.set()
    qmp_thread.join(timeout=3.0)
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()
    for p in (qmp_in_path, qmp_out_path, ppm_path):
        try:
            if os.path.exists(p):
                os.unlink(p)
        except Exception:
            pass

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

for line in clean.splitlines():
    if line.startswith(("CHECK ", "FAILS=", "P1-LIVE-58-")):
        print(f"  [{arch}] {line}")

elapsed = time.monotonic() - start
print(f"  [{arch}] qmp_screendumps={qmp_stats['dumps']} qmp_errors={qmp_stats['errors']} elapsed={elapsed:.1f}s")

if panic_seen or panic_re.search(clean):
    print(f"P1-LIVE-58-GATE-FAIL [{arch}] reason=kernel_panic elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if not done:
    print(f"P1-LIVE-58-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "P1-LIVE-58-PASS" not in clean or "P1_LIVE_58_END_RC=0" not in clean:
    print(f"P1-LIVE-58-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"P1-LIVE-58-QEMU-PASS [{arch}] qmp_dumps={qmp_stats['dumps']} elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/p1_live58_hda_spinlock_stress"

    gate_info "[$_arch] Cross-compiling p1_live58_hda_spinlock_stress"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -I"$AUDIO_HDR_DIR" -O2 -Wall -Wextra $_cc_extra \
        -Wl,-no_data_const -lpthread \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging stress binary & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/p1_live58_hda_spinlock_stress"
    cp -f "$SCRIPT_DIR/p1_live58_hda_spinlock_gate.sh" "$EDEN_SYSROOT/usr/local/bin/p1_live58_hda_spinlock_gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/p1_live58_hda_spinlock_stress" \
        "$EDEN_SYSROOT/usr/local/bin/p1_live58_hda_spinlock_gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
    [ "$_arch" = "amd64" ] && _timeout=420

    gate_info "[$_arch] Building cold boot image"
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

    gate_info "[$_arch] Booting QEMU (-smp 4 + ich9-intel-hda + QMP screendump) and running HDA stress"
    run_qemu_stress "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
