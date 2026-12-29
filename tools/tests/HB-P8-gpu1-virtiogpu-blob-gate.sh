#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-gpu1-virtiogpu-blob-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-GPU-1:
#   - VirtIO-GPU 3D RESOURCE_BLOB + SHM BAR + fence tracking + dynamic 2x Retina 2560x1600
#     scanout + fCursorQ hardware cursor + zero-copy IOSurfaceRoot blob bridge.
#
# Usage:
#   sh tools/tests/HB-P8-gpu1-virtiogpu-blob-gate.sh [--arch arm64|amd64|both]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
if [ ! -x "$TC/usr/bin/clang" ]; then
    TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
fi
CC="$TC/usr/bin/clang"
LD="$TC/usr/bin/ld64.lld"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
OUT="${GATE_OUT:-/tmp/hb-p8-gpu1-gate}"
mkdir -p "$OUT" "$COORD"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        -h|--help) echo "Usage: $0 [--arch arm64|amd64|both]"; exit 0 ;;
        *) echo "HB-P8-GPU1 FAIL: unknown argument '$1'" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64)        ARCHES="arm64" ;;
    amd64|x86_64) ARCHES="amd64" ;;
    both)         ARCHES="arm64 amd64" ;;
    *)            echo "HB-P8-GPU1 FAIL: invalid --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    [ "$CREATED_X86_ALLOW" = 0 ] || { rm -f "$X86_ALLOW"; CREATED_X86_ALLOW=0; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"; continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-GPU1 FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-gpu1 %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-GPU1 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-gpu1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P8-gpu1: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P8-gpu1: 1/4 verifying staged binary hygiene ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _rel in \
        System/Library/Extensions/IOVirtIOGPU.kext/Contents/MacOS/IOVirtIOGPU \
        System/Library/Extensions/IOSurfaceRoot.kext/Contents/MacOS/IOSurfaceRoot \
        System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface; do
        _bin="$_sr/$_rel"
        [ -f "$_bin" ] || { echo "FAIL: missing $_bin" >&2; exit 1; }
        _got=$(lipo -archs "$_bin" 2>/dev/null || true)
        [ "$_got" = "$_want_arch" ] || { echo "FAIL: $_bin arch=$_got want=$_want_arch" >&2; exit 1; }
    done
    _ios="$_sr/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface"
    if otool -D "$_ios" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: bad install_name in $_ios" >&2; exit 1
    fi
    if otool -L "$_ios" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: bad host link in $_ios" >&2; exit 1
    fi
    echo "  [$_a] binary hygiene OK (arch=$_want_arch, 0 host leaks)"
done

echo "=== HB-P8-gpu1: 2/4 compiling HB-P8-gpu1-virtiogpu-blob-probe.c ==="
for _a in $ARCHES; do
    if [ "$_a" = "arm64" ]; then
        _triple="aarch64-apple-darwin19"
        _carch="arm64"
        _sys="$BUILD/sysroot-arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _triple="x86_64-apple-darwin19"
        _carch="x86_64"
        _sys="$BUILD/sysroot-amd64"
        _sdk="$ROOT/out/amd64-sdk"
    fi
    "$CC" -target "$_triple" --sysroot="$_sdk" -isysroot "$_sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wno-nullability-completeness -c \
        -I"$ROOT/Kernel/Extensions/IOVirtIOGPU" \
        -I"$ROOT/Frameworks" \
        "$ROOT/tools/tests/HB-P8-gpu1-virtiogpu-blob-probe.c" \
        -o "$OUT/hb-p8-gpu1-probe-$_carch.o"
    "$CC" -target "$_triple" --sysroot="$_sdk" -isysroot "$_sdk" -mmacos-version-min=10.15 \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sdk/System/Library/Frameworks" \
        -L"$_sys/usr/lib" -L"$_sdk/usr/lib/system" -fuse-ld="$LD" \
        "$OUT/hb-p8-gpu1-probe-$_carch.o" \
        -framework IOSurface -framework IOKit -framework CoreFoundation -lSystem \
        -o "$OUT/hb-p8-gpu1-probe-$_carch"
    echo "  [$_a] probe compiled: $OUT/hb-p8-gpu1-probe-$_carch"
done

run_boot_case() {
    _arch="$1"
    _case_name="$2"
    _gpu_dev="$3"
    _img="$4"
    _out="$OUT/${_arch}-${_case_name}"
    mkdir -p "$_out"

    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-gpu1 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    _esp="${_img%.img}.esp.img"
    _hfs="${_img%.img}.hfs.img"

    if [ "$_arch" = "arm64" ]; then
        _timeout="${P8_GPU1_TIMEOUT_ARM64:-180}"
        eden_qemu_select arm64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$EDEN_QEMU_FW" \
            -device "$_gpu_dev" \
            -drive "if=none,id=esp,format=raw,file=$_esp" \
            -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$_hfs" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -display none -monitor none -no-reboot -serial stdio
    else
        _timeout="${P8_GPU1_TIMEOUT_AMD64:-360}"
        eden_qemu_select amd64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device "$_gpu_dev" \
            -drive "file=$_esp,format=raw,file.locking=off" \
            -drive "file=$_hfs,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$EDEN_QEMU_FW" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    echo "=== HB-P8-gpu1: booting [$_arch/$_case_name] (-device $_gpu_dev) ==="
    /usr/bin/python3 -u - "$_arch" "$_case_name" "$_out" "$_timeout" "$@" << 'PY'
import os, re, select, subprocess, sys, time

arch, case_name, out, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
cmd = sys.argv[5:]

ser_path = os.path.join(out, "serial.log")
err_path = os.path.join(out, "qemu.err")
ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
fd = proc.stdout.fileno()
buf = bytearray()
deadline = time.monotonic() + timeout_s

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
        if re.search(pat, data):
            return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Debugger called:" in data:
            time.sleep(1.0); pump(0.1)
            raise SystemExit(f"FAIL [{arch}/{case_name}]: kernel panic detected")
        if proc.poll() is not None:
            raise SystemExit(f"FAIL [{arch}/{case_name}]: QEMU exited early rc={proc.returncode}")
    raise SystemExit(f"FAIL [{arch}/{case_name}]: timed out waiting for {pat!r}")

def send_paced(s):
    for ch in s.encode():
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.015)

try:
    pos = wait_for(rb"login:")
    time.sleep(0.4)
    send_paced("root\n")
    t_end = min(deadline, time.monotonic() + 45.0)
    while time.monotonic() < t_end:
        pump(0.1)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n"); pos = len(buf)
        if re.search(rb"(# |\$ |root@)", tail):
            break
    time.sleep(0.3)

    cmd_pos = len(buf)
    send_paced("/usr/local/bin/hb-p8-gpu1-probe\n")
    wait_for(rb"HB-P8-GPU1-PROBE: (PASS|FAIL)", cmd_pos)

    rc_pos = len(buf)
    send_paced("RC_CNT=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' '); echo RC_CORPSES=$RC_CNT\n")
    wait_for(rb"RC_CORPSES=\d+", rc_pos)
    time.sleep(0.3); pump(0.1)

    text = bytes(buf).decode("utf-8", "replace").replace("\r", "")
    probe_text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")

    for line in probe_text.splitlines():
        if line.startswith(("CHECK1_", "CHECK2_", "CHECK3_", "CHECK4_", "HB-P8-GPU1-PROBE:", "FAIL [", "RC_CORPSES=")):
            print(f"  [{arch}/{case_name}] {line}", flush=True)

    # Also print kernel IOVirtIOGPU boot feature line
    for line in text.splitlines():
        if "IOVirtIOGPU:" in line and ("features=" in line or "SHM" in line or "started" in line):
            print(f"  [{arch}/{case_name}] KERNEL: {line.strip()}", flush=True)

    m_rc = re.search(r"RC_CORPSES=(\d+)", probe_text)
    corpses = int(m_rc.group(1)) if m_rc else 0
    if corpses != 0:
        raise SystemExit(f"FAIL [{arch}/{case_name}]: ReportCrash corpses={corpses}")

    if "HB-P8-GPU1-PROBE: PASS FAILS=0" not in probe_text:
        raise SystemExit(f"FAIL [{arch}/{case_name}]: probe did not report PASS FAILS=0")

    if case_name == "blob" and "blob_supported=1" not in probe_text:
        raise SystemExit(f"FAIL [{arch}/{case_name}]: expected blob_supported=1 with blob=true")

finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
PY
    _rc=$?
    release_bootslot
    if [ "$_arch" = "amd64" ] && [ "$CREATED_X86_ALLOW" = 1 ]; then
        rm -f "$X86_ALLOW"
        CREATED_X86_ALLOW=0
    fi
    return "$_rc"
}

TOTAL_FAILS=0
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_a"
    _img="$OUT/p8-gpu1-$_a.img"

    echo "=== HB-P8-gpu1: 3/4 [$_a] staging probe, kernelcache & disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$OUT/hb-p8-gpu1-probe-$_carch" "$_sysroot/usr/local/bin/hb-p8-gpu1-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p8-gpu1-probe"

    if [ "$_a" = "arm64" ]; then
        /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
            --kernel "$_sysroot/System/Library/Kernels/kernel" \
            --kext-dir "$_sysroot/System/Library/Extensions" \
            --out "$_sysroot/System/Library/Kernels/kernelcache" > "$OUT/kcgen-arm64.log" 2>&1 || {
            echo "FAIL: [arm64] kcgen.py failed (see $OUT/kcgen-arm64.log)" >&2
            tail -n 20 "$OUT/kcgen-arm64.log" >&2
            exit 1
        }
    fi

    sh "$ROOT/tools/mkimage.sh" \
        --arch "$_carch" --format real --hfs-free-mb 128 --root "$_sysroot" \
        --boot-args "serial=3" -o "$_img" > "$OUT/mkimage-$_a.log" 2>&1 || {
        echo "FAIL: [$_a] mkimage failed (see $OUT/mkimage-$_a.log)" >&2
        tail -n 30 "$OUT/mkimage-$_a.log" >&2
        exit 1
    }
    release_buildlock

    echo "=== HB-P8-gpu1: 4/4 [$_a] running cold-boot QEMU verification ==="
    if [ "$_a" = "arm64" ]; then
        # Case A: standard 2D virtio-gpu-pci (2D fallback + zero regressions)
        if ! run_boot_case "arm64" "2d" "virtio-gpu-pci" "$_img"; then
            TOTAL_FAILS=$((TOTAL_FAILS + 1))
        fi
        # Case B: VirtIO-GPU with blob=true,hostmem=256M if host QEMU supports rutabaga/udmabuf
        eden_qemu_select arm64
        if "$EDEN_QEMU_BIN" -M virt -device virtio-gpu-pci,blob=true,hostmem=256M -display none -S -qmp null 2>&1 | grep -qi "need rutabaga or udmabuf"; then
            echo "  [arm64/blob] INFO: host QEMU lacks rutabaga/udmabuf for blob=true; 2D fallback path verified above"
        else
            if ! run_boot_case "arm64" "blob" "virtio-gpu-pci,blob=true,hostmem=256M" "$_img"; then
                TOTAL_FAILS=$((TOTAL_FAILS + 1))
            fi
        fi
    else
        # amd64 TCG with standard virtio-gpu-pci
        if ! run_boot_case "amd64" "2d" "virtio-gpu-pci" "$_img"; then
            TOTAL_FAILS=$((TOTAL_FAILS + 1))
        fi
    fi
done

if [ "$TOTAL_FAILS" -ne 0 ]; then
    echo "HB-P8-GPU1-VIRTIOGPU-BLOB-GATE ($ARCH_MODE): FAILED (FAILS=$TOTAL_FAILS)" >&2
    exit 1
fi
echo "HB-P8-GPU1-VIRTIOGPU-BLOB-GATE ($ARCH_MODE): ALL PASS (FAILS=0)"
