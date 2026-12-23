#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-57-gpu-refresh-restore-gate.sh -- P1-LIVE-57 verification gate:
#   1. Selector 21 (kVirtIOGPUSelectorSetRefreshSuppression) suppresses the
#      20 Hz IOVirtIOGPU refresh timer while the owning client is alive.
#   2. Non-owner clear/takeover is rejected with kIOReturnExclusiveAccess.
#   3. Killing the owning client (and killing live SkyLightServer) triggers
#      IOVirtIOGPU::cleanupClient(), restores the refresh timer, and visibly
#      publishes /dev/fb updates to the display again (verified via QMP).
#
# Usage:
#   sh tools/tests/HB-P1-LIVE-57-gpu-refresh-restore-gate.sh --arch arm64
#   sh tools/tests/HB-P1-LIVE-57-gpu-refresh-restore-gate.sh --arch amd64  (compile-only)

set -eu

SCRIPT_DIR=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "HB-P1-LIVE-57" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/gpu/p1_live57_refresh_restore_test.c"
[ -f "$PROBE_SRC" ] || gate_die "missing probe source: $PROBE_SRC"

SLOT=""
cleanup_all() {
    gate_release_lock
    if [ -n "$SLOT" ]; then
        rm -f "$GATE_COORD/bootslot.$SLOT/owner"
        rmdir "$GATE_COORD/bootslot.$SLOT" 2>/dev/null || true
        SLOT=""
    fi
}
trap cleanup_all EXIT INT TERM

acquire_bootslot() {
    mkdir -p "$GATE_COORD"
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            _sd="$GATE_COORD/bootslot.$n"
            if mkdir "$_sd" 2>/dev/null; then
                SLOT="$n"
                break
            fi
            _opid=$(awk '{print $2; exit}' "$_sd/owner" 2>/dev/null || true)
            if [ -n "$_opid" ] && ! kill -0 "$_opid" 2>/dev/null; then
                rm -rf "$_sd"
                if mkdir "$_sd" 2>/dev/null; then
                    SLOT="$n"
                    break
                fi
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || gate_die "no bootslot available within 600s"
        sleep 2
    done
    printf 'HB-P1-LIVE-57 %s boot\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"
    gate_info "acquired bootslot.$SLOT"
}

find_edk2_fd() {
    _name="$1"
    _qdir=$(dirname -- "$2")
    for _cand in \
        "$_qdir/../share/qemu/$_name" \
        "/usr/local/share/qemu/$_name" \
        "/usr/share/qemu/$_name" \
        "/usr/share/AAVMF/$_name"; do
        if [ -f "$_cand" ]; then
            printf '%s\n' "$_cand"
            return 0
        fi
    done
    gate_die "EDK2 firmware $_name not found"
}

gate_info "1/4 static hygiene check"
gate_verify_code \
    "$GATE_ROOT/Kernel/Extensions/IOVirtIOGPU/IOVirtIOGPU.cpp" \
    "$GATE_ROOT/CoreServices/SkyLightServer/CARenderServerCore.c" \
    "$PROBE_SRC"

gate_info "2/4 building probe and verifying staged binaries ($GATE_ARCHES)"
for _a in $GATE_ARCHES; do
    gate_arch_vars "$_a"
    _probe_bin="$EDEN_SYSROOT/usr/local/bin/p1_live57_refresh_restore_test"
    mkdir -p "$(dirname -- "$_probe_bin")"
    _sdk="$EDEN_SDK"
    if [ "$_a" = "amd64" ] && [ -d "$GATE_ROOT/out/amd64-sdk" ]; then
        _sdk="$GATE_ROOT/out/amd64-sdk"
    fi
    _extra_cflags=""
    if [ "$_a" = "amd64" ]; then
        _extra_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    _probe_obj="$GATE_OUT/p1_live57_probe_${_a}.o"
    mkdir -p "$GATE_OUT"
    "$GATE_TC/usr/bin/clang" -O2 -Wall -Wextra \
        --target="$EDEN_TRIPLE" $_extra_cflags \
        --sysroot="$_sdk" -isysroot "$_sdk" \
        -mmacos-version-min=10.15 \
        -Wno-nullability-completeness \
        -I"$GATE_ROOT/Frameworks" \
        -I"$GATE_ROOT/include" \
        -I"$EDEN_SYSROOT/usr/include" \
        -I"$GATE_ROOT/Kernel/Extensions/IOVirtIOGPU" \
        -c "$PROBE_SRC" \
        -o "$_probe_obj"
    "$GATE_TC/usr/bin/clang" \
        --target="$EDEN_TRIPLE" $_extra_cflags \
        --sysroot="$_sdk" -isysroot "$_sdk" \
        -mmacos-version-min=10.15 \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$_sdk/System/Library/Frameworks" \
        -L"$_sdk/usr/lib/system" \
        -L"$EDEN_SYSROOT/usr/lib" \
        --ld-path="$GATE_TC/usr/bin/ld64" \
        -o "$_probe_bin" \
        "$_probe_obj" \
        -framework IOKit -framework CoreFoundation -lSystem
    chmod 755 "$_probe_bin"

    gate_verify_bin "$_a" "$_probe_bin"
    gate_verify_bin "$_a" "$EDEN_SYSROOT/System/Library/CoreServices/SkyLightServer"
    gate_verify_bin "$_a" "$EDEN_SYSROOT/System/Library/Extensions/IOVirtIOGPU.kext/Contents/MacOS/IOVirtIOGPU"
done

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "host-only mode complete (FAILS=0)"
    exit 0
fi

# Policy: amd64 is compile-only; runtime HVF verification runs on arm64 only.
_run_arm64=0
for _a in $GATE_ARCHES; do
    if [ "$_a" = "arm64" ]; then
        _run_arm64=1
    else
        gate_info "[$_a] compile-only + binary hygiene verified (VM boot skipped by policy)"
    fi
done

if [ "$_run_arm64" = "0" ]; then
    gate_info "P1-LIVE-57 GATE PASS (compile-only, FAILS=0)"
    exit 0
fi

gate_arch_vars "arm64"
_out="$GATE_OUT/arm64"
mkdir -p "$_out"
_img="$_out/gate.img"
_esp="${_img%.img}.esp.img"
_hfs="${_img%.img}.hfs.img"

gate_info "3/4 rebuilding arm64 kernelcache and disk image"
gate_acquire_lock
/usr/bin/python3 "$GATE_ROOT/tools/image/kcgen.py" \
    --format coalesced \
    --kernel "$EDEN_SYSROOT/System/Library/Kernels/kernel" \
    --kext-dir "$EDEN_SYSROOT/System/Library/Extensions" \
    --out "$EDEN_SYSROOT/System/Library/Kernels/kernelcache" \
    > "$_out/kcgen.log" 2>&1 || {
        tail -n 25 "$_out/kcgen.log" >&2
        gate_die "kcgen.py failed (see $_out/kcgen.log)"
    }

sh "$GATE_ROOT/tools/mkimage.sh" \
    --arch arm64 \
    --format real \
    --hfs-free-mb 128 \
    --root "$EDEN_SYSROOT" \
    --boot-args "serial=3" \
    -o "$_img" > "$_out/mkimage.log" 2>&1 || {
        tail -n 30 "$_out/mkimage.log" >&2
        gate_die "mkimage.sh failed (see $_out/mkimage.log)"
    }
gate_release_lock
trap cleanup_all EXIT INT TERM

QEMU_BIN=$(command -v qemu-system-aarch64 || true)
[ -x "$QEMU_BIN" ] || gate_die "qemu-system-aarch64 not found on PATH"
EDK2_FD=$(find_edk2_fd "edk2-aarch64-code.fd" "$QEMU_BIN")

QB="$_out/qmp"
rm -f "${QB}.in" "${QB}.out"
mkfifo "${QB}.in" "${QB}.out"

TIMEOUT_S="${P1_LIVE57_TIMEOUT_ARM64:-240}"

acquire_bootslot
gate_info "4/4 running arm64 HVF live verification (timeout=${TIMEOUT_S}s)"

/usr/bin/python3 -u - "$_out" "$QB" "$TIMEOUT_S" \
    "$QEMU_BIN" \
    -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
    -bios "$EDK2_FD" \
    -device virtio-gpu-pci \
    -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
    -drive "if=none,id=esp,format=raw,file=$_esp" \
    -device virtio-blk-device,drive=esp \
    -device ahci,id=ahci0 \
    -drive "if=none,id=root,format=raw,file=$_hfs" \
    -device ide-hd,drive=root,bus=ahci0.0 \
    -display none -monitor none -no-reboot -serial stdio << 'PY'
import json
import os
import re
import select
import subprocess
import sys
import time

out, qb, timeout_s = sys.argv[1], sys.argv[2], float(sys.argv[3])
cmd = sys.argv[4:]

ser_path = os.path.join(out, "serial.log")
err_path = os.path.join(out, "qemu.err")
ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
proc = subprocess.Popen(
    cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0
)
fd = proc.stdout.fileno()
buf = bytearray()
deadline = time.monotonic() + timeout_s

qw = os.open(qb + ".in", os.O_RDWR)
qr = os.open(qb + ".out", os.O_RDWR)
qbuf = b""


def qrl():
    global qbuf
    while b"\n" not in qbuf:
        chunk = os.read(qr, 4096)
        if not chunk:
            raise RuntimeError("QMP EOF")
        qbuf += chunk
    line, qbuf = qbuf.split(b"\n", 1)
    return json.loads(line.decode("utf-8", "replace"))


def qcmd(obj):
    os.write(qw, (json.dumps(obj) + "\n").encode("utf-8"))
    while True:
        m = qrl()
        if "return" in m:
            return m["return"]
        if "error" in m:
            raise RuntimeError(f"QMP error: {m['error']}")


def read_ppm_center_rgb(ppm_path):
    with open(ppm_path, "rb") as f:
        data = f.read()
    # Parse binary P6 PPM header (skip whitespace and # comments)
    idx = 0
    tokens = []
    n = len(data)
    while len(tokens) < 4 and idx < n:
        while idx < n and data[idx] in b" \t\r\n":
            idx += 1
        if idx < n and data[idx] == ord("#"):
            while idx < n and data[idx] != ord("\n"):
                idx += 1
            continue
        start = idx
        while idx < n and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    if len(tokens) < 4 or tokens[0] != b"P6":
        raise RuntimeError(f"unexpected PPM header in {ppm_path}: {tokens[:4]}")
    w = int(tokens[1])
    h = int(tokens[2])
    # Single whitespace byte separates maxval from raw RGB pixels
    px_off = idx + 1
    cx, cy = w // 2, h // 2
    off = px_off + (cy * w + cx) * 3
    if off + 3 > n:
        raise RuntimeError(f"truncated PPM {ppm_path} ({w}x{h})")
    return (w, h, data[off], data[off + 1], data[off + 2])


def screendump_center(stem):
    ppm_path = os.path.join(out, f"{stem}.ppm")
    if os.path.exists(ppm_path):
        os.unlink(ppm_path)
    qcmd({"execute": "screendump", "arguments": {"filename": ppm_path}})
    return read_ppm_center_rgb(ppm_path)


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


def wait_for(pat, start=0, local_timeout=None):
    limit = deadline if local_timeout is None else min(deadline, time.monotonic() + local_timeout)
    while time.monotonic() < limit:
        pump(0.05)
        data = bytes(buf[start:])
        m = re.search(pat, data)
        if m:
            return len(buf), m
        if b"panic(" in data or b"Kernel Panic" in data or b"Debugger called:" in data:
            time.sleep(0.5)
            pump(0.1)
            raise SystemExit("FAIL [arm64]: kernel panic detected in serial log")
        if proc.poll() is not None:
            raise SystemExit(f"FAIL [arm64]: QEMU exited early rc={proc.returncode}")
    raise SystemExit(f"FAIL [arm64]: timed out waiting for {pat!r}")


def send_paced(s):
    for ch in s.encode():
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.012)


def run_cmd(cmd_str, marker, local_timeout=40.0):
    pos = len(buf)
    send_paced(f"{cmd_str}; echo {marker}=$?\n")
    end_pos, m = wait_for(
        (marker + r"=(\d+)").encode(), start=pos, local_timeout=local_timeout
    )
    rc = int(m.group(1))
    out_text = bytes(buf[pos:end_pos]).decode("utf-8", "replace")
    return rc, out_text


fails = 0


def assert_check(cond, label, detail):
    global fails
    if cond:
        print(f"  PASS {label}: {detail}")
    else:
        print(f"  FAIL {label}: {detail}")
        fails += 1


try:
    qrl()
    qcmd({"execute": "qmp_capabilities"})

    pos, _ = wait_for(rb"login:")
    time.sleep(0.3)
    send_paced("root\n")
    t_end = min(deadline, time.monotonic() + 45.0)
    while time.monotonic() < t_end:
        pump(0.1)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n")
            pos = len(buf)
        if re.search(rb"(# |\$ |root@)", tail):
            break
    time.sleep(0.3)

    # Phase A: Live SkyLightServer suppression & SIGKILL owner-death restore
    print("=== Phase A: Live SkyLightServer suppression & SIGKILL restore ===")
    _, out_a = run_cmd(
        "/usr/local/bin/p1_live57_refresh_restore_test check-prop; "
        "ps -ax | grep '[S]kyLightServer' || true",
        "PHASEA_START",
        local_timeout=30.0,
    )
    for line in out_a.splitlines():
        if "PROP_SUPPRESSED=" in line or "SkyLightServer" in line:
            print(f"    [guest] {line.strip()}")
    assert_check(
        re.search(r"(?m)^PROP_SUPPRESSED=1\s*$", out_a) is not None,
        "skylight_suppresses_timer",
        "VirtIOGPURefreshSuppressed=1 while SkyLightServer alive",
    )

    _, out_kill = run_cmd(
        "chmod 000 /usr/local/bin/SkyLightServer /System/Library/CoreServices/SkyLightServer 2>/dev/null || true; "
        "SPID=$(ps -ax | awk '/[S]kyLightServer/{print $1; exit}'); "
        "echo KILLING_SPID=$SPID; "
        "[ -n \"$SPID\" ] && kill -9 \"$SPID\" 2>/dev/null || true; "
        "sleep 1; "
        "/usr/local/bin/p1_live57_refresh_restore_test check-prop",
        "PHASEA_KILL",
        local_timeout=30.0,
    )
    for line in out_kill.splitlines():
        if "KILLING_SPID=" in line or "PROP_SUPPRESSED=" in line:
            print(f"    [guest] {line.strip()}")
    assert_check(
        re.search(r"(?m)^PROP_SUPPRESSED=0\s*$", out_kill) is not None,
        "skylight_sigkill_restores_prop",
        "cleanupClient restored VirtIOGPURefreshSuppressed=0 after SkyLightServer SIGKILL",
    )

    rc_g, _ = run_cmd(
        "/usr/local/bin/p1_live57_refresh_restore_test fb-paint 0 220 80",
        "PHASEA_PAINT",
    )
    assert_check(rc_g == 0, "fb_paint_green_after_skylight_kill", f"rc={rc_g}")
    time.sleep(0.4)
    w, h, r, g, b = screendump_center("after-skylight-kill")
    assert_check(
        r < 45 and g > 175 and b < 125,
        "display_updated_after_skylight_kill",
        f"center RGB=({r},{g},{b}) on {w}x{h} (expected green)",
    )

    # Phase B: Driver/IORegistry unit checks
    print("=== Phase B: IOVirtIOGPU selector 21 & ownership unit checks ===")
    rc_u, out_u = run_cmd(
        "/usr/local/bin/p1_live57_refresh_restore_test unit",
        "PHASEB_UNIT",
        local_timeout=30.0,
    )
    for line in out_u.splitlines():
        s = line.strip()
        if s.startswith("PASS ") or s.startswith("FAIL ") or "P1_LIVE57_UNIT" in s:
            print(f"    [guest] {s}")
    assert_check(
        rc_u == 0 and re.search(r"(?m)^P1_LIVE57_UNIT FAILS=0\s*$", out_u) is not None,
        "unit_probe_clean",
        f"rc={rc_u}",
    )

    # Phase C: Visual proof that selector 21 blocks 20 Hz /dev/fb flush, and SIGKILL restores it
    print("=== Phase C: Visual suppression + SIGKILL restore via QMP screendump ===")
    _, out_hold = run_cmd(
        "rm -f /tmp/p1_hold.log; "
        "/usr/local/bin/p1_live57_refresh_restore_test hold-suppress >/tmp/p1_hold.log 2>&1 & "
        "HPID=$!; sleep 1; cat /tmp/p1_hold.log; echo HPID=$HPID",
        "PHASEC_HOLD",
    )
    m_pid = re.search(r"(?m)^HOLD_SUPPRESS_READY pid=(\d+)", out_hold)
    assert_check(
        m_pid is not None,
        "hold_suppress_started",
        f"pid={m_pid.group(1)}" if m_pid else "HOLD_SUPPRESS_READY not seen",
    )

    rc_r, _ = run_cmd(
        "/usr/local/bin/p1_live57_refresh_restore_test fb-paint 230 30 30",
        "PHASEC_PAINT_RED",
    )
    assert_check(rc_r == 0, "fb_paint_red_while_suppressed", f"rc={rc_r}")
    time.sleep(0.45)
    w2, h2, r2, g2, b2 = screendump_center("while-suppressed")
    assert_check(
        r2 < 45 and g2 > 175 and b2 < 125,
        "display_frozen_while_suppressed",
        f"center RGB=({r2},{g2},{b2}) on {w2}x{h2} (still green, red NOT leaked)",
    )

    if m_pid:
        hpid = m_pid.group(1)
        run_cmd(f"kill -9 {hpid} 2>/dev/null || true", "PHASEC_KILL_HOLD")
        time.sleep(0.45)
        w3, h3, r3, g3, b3 = screendump_center("after-client-kill")
        assert_check(
            r3 > 180 and g3 < 60 and b3 < 60,
            "display_restored_after_client_sigkill",
            f"center RGB=({r3},{g3},{b3}) on {w3}x{h3} (red published by restored timer)",
        )

    # Phase D: DiagnosticReports (.ips) check
    print("=== Phase D: Crash / .ips check ===")
    _, out_ips = run_cmd(
        "IPS_CNT=$(ls /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); echo IPS_CNT=$IPS_CNT",
        "PHASED_IPS",
    )
    m_ips = re.search(r"IPS_CNT=(\d+)", out_ips)
    ips_cnt = int(m_ips.group(1)) if m_ips else -1
    assert_check(ips_cnt == 0, "zero_ips_crash_reports", f"IPS_CNT={ips_cnt}")

    time.sleep(0.2)
    pump(0.1)
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    try:
        os.close(qw)
        os.close(qr)
    except Exception:
        pass
    ser_f.close()
    err_f.close()

print(f"P1_LIVE57_ARM64_SUMMARY FAILS={fails}")
sys.exit(0 if fails == 0 else 1)
PY

gate_assert_serial_clean "$_out/serial.log"
gate_info "P1-LIVE-57 GATE PASS (FAILS=0) -- serial=$_out/serial.log"
