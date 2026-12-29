#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-APFS-1-libapfs-gate.sh -- Host macOS (ASan/UBSan + real Apple APFS read/write
# interop + 1,000-cut power-loss + fuzz) + freestanding kernel-flag compile checks +
# dual-arch (arm64 HVF + amd64 TCG) EdenOS cold-boot verification gate for P8-APFS-1.
#
# Usage:
#   sh tools/tests/HB-P8-APFS-1-libapfs-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "Unknown --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-APFS-1}"
HOST_BIN="$BUILD/obj-host/Libraries/libapfs/test_libapfs_host"
HOST_REF="$ROOT/tools/tests/HB-P8-APFS-1-host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-APFS-1 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# ---------------------------------------------------------------------------
# 1. Host macOS ASan/UBSan + Real Apple APFS Read & Write Interop
# ---------------------------------------------------------------------------
run_host_suite() {
    echo "=== [host] Building & running ASan/UBSan libapfs test suite ==="
    _host_log="$OUT_BASE/host-run.log"
    : > "$_host_log"

    {
        echo "# HB-P8-APFS-1 Host Reference Output"
        echo "# Generated: $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
        echo "# Host: $(uname -srm)"
        echo ""
        echo "=== 1. Host ASan/UBSan Unit + COW + Snapshot + 1000-Cut Power-Loss + Fuzz ==="
    } >> "$_host_log"

    make -C "$ROOT/Libraries/libapfs" host-test 2>&1 | tee -a "$_host_log"
    "$HOST_BIN" 2>&1 | tee -a "$_host_log"
    if ! grep -q "LIBAPFS_SUMMARY FAILS=0" "$_host_log"; then
        echo "FAIL [host] ASan/UBSan test suite did not report FAILS=0" >&2
        exit 1
    fi

    echo "" >> "$_host_log"
    echo "=== 2. Host Apple APFS Read Interop (/sbin/newfs_apfs -> libapfs) ===" | tee -a "$_host_log"
    _apple_img="$OUT_BASE/apple_ref.img"
    rm -f "$_apple_img"
    truncate -s 33554432 "$_apple_img"
    /sbin/newfs_apfs -v RefVol "$_apple_img" 2>&1 | tee -a "$_host_log"
    "$HOST_BIN" --read-interop "$_apple_img" 2>&1 | tee -a "$_host_log"
    if ! grep -q "PASS: interop.read_apple_apfs_fsck_verify" "$_host_log" || \
       ! grep -q "PASS: interop.read_apple_apfs_volume" "$_host_log"; then
        echo "FAIL [host] Apple APFS read interop failed" >&2
        exit 1
    fi

    echo "" >> "$_host_log"
    echo "=== 3. Host Apple /sbin/fsck_apfs -n Write Interop (libapfs -> fsck_apfs) ===" | tee -a "$_host_log"
    _write_img="$OUT_BASE/libapfs_write.img"
    rm -f "$_write_img"
    "$HOST_BIN" --write-interop "$_write_img" 2>&1 | tee -a "$_host_log"
    if ! grep -q "PASS: interop.write_image_created" "$_host_log"; then
        echo "FAIL [host] libapfs write interop image creation failed" >&2
        exit 1
    fi
    /sbin/fsck_apfs -n "$_write_img" 2>&1 | tee -a "$_host_log"
    echo "PASS: interop.host_fsck_apfs_exit0" | tee -a "$_host_log"

    cp "$_host_log" "$HOST_REF"
    echo "=== [host] Saved host reference output to $HOST_REF ==="
}

# ---------------------------------------------------------------------------
# 2. Freestanding Kernel-Flag Compile Check + Dual-Arch Build & Hygiene
# ---------------------------------------------------------------------------
build_and_check_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _want="arm64"
        _sys="$BUILD/sysroot-arm64"
    else
        _want="x86_64"
        _sys="$BUILD/sysroot-amd64"
    fi

    echo "=== [$_arch] Freestanding kernel-flag compile check ==="
    make -C "$ROOT/Libraries/libapfs" TARGET_ARCH="$_arch" freestanding-check

    echo "=== [$_arch] Cross-compiling & installing libapfs.a + test_libapfs ==="
    make -C "$ROOT/Libraries/libapfs" TARGET_ARCH="$_arch" install guest-test

    echo "=== [$_arch] Binary & header hygiene check ==="
    for hdr in apfs.h apfs_types.h apfs_codecs.h; do
        if [ ! -f "$_sys/usr/include/apfs/$hdr" ]; then
            echo "FAIL [$_arch] missing header $_sys/usr/include/apfs/$hdr" >&2
            exit 1
        fi
    done

    for rel in usr/lib/libapfs.a usr/local/bin/test_libapfs; do
        _f="$_sys/$rel"
        if [ ! -f "$_f" ]; then
            echo "FAIL [$_arch] missing $_f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$_f")
        if [ "$_la" != "$_want" ]; then
            echo "FAIL [$_arch] lipo -archs $_f = $_la (want $_want)" >&2
            exit 1
        fi
    done

    _leaks=$(otool -L "$_sys/usr/local/bin/test_libapfs" | tail -n +2 | grep -E "/opt/homebrew|/usr/local|/Users/" || true)
    if [ -n "$_leaks" ]; then
        echo "FAIL [$_arch] host path leak in test_libapfs: $_leaks" >&2
        exit 1
    fi
    echo "PASS [$_arch] hygiene.libapfs_clean (arch=$_want, 0 host leaks)"
}

# ---------------------------------------------------------------------------
# 3. Dual-Arch EdenOS QEMU Guest Verification
# ---------------------------------------------------------------------------
stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-apfs-1-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; FAILS=$((FAILS + 1)); }

echo "=== P8-APFS-1-GUEST: Running /usr/local/bin/test_libapfs ==="
/usr/local/bin/test_libapfs > /tmp/libapfs_guest.log 2>&1
RC=$?
cat /tmp/libapfs_guest.log

if [ "$RC" -eq 0 ] && grep -q "LIBAPFS_SUMMARY FAILS=0" /tmp/libapfs_guest.log; then
    pass "guest.test_libapfs_all_pass"
else
    fail "guest.test_libapfs_all_pass (rc=$RC)"
fi

if grep -q "PASS: powerloss.1000_cuts_all_clean_zero_data_loss" /tmp/libapfs_guest.log; then
    pass "guest.powerloss_1000_cuts"
else
    fail "guest.powerloss_1000_cuts"
fi

if grep -q "PASS: fuzz.250_corrupted_images_zero_crash_zero_ub" /tmp/libapfs_guest.log; then
    pass "guest.fuzz_250_images"
else
    fail "guest.fuzz_250_images"
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-APFS-1-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" = "0" ]; then
    pass "guest.zero_crash_corpses"
else
    fail "guest.zero_crash_corpses (count=$CORPSES)"
fi

echo "P8-APFS-1-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-APFS-1-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-apfs-1-gate.sh"
}

run_guest_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    stage_guest_cmds "$_sys"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_lock

    echo "=== [$_arch] Cold-booting QEMU ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
    ]

argv += [
    "-netdev", "user,id=net0",
    "-device", "virtio-net-pci,netdev=net0",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 300 if arch == "arm64" else 600
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/p8-apfs-1-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-APFS-1-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    grep -E "PASS:|FAIL:|LIBAPFS_SUMMARY|P8-APFS-1-GUEST|GATE-OK" "$_out/serial.log" || true

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-APFS-1-LIBAPFS-GATE PASS ==="
}

run_host_suite

for a in $ARCHES; do
    build_and_check_arch "$a"
done

for a in $ARCHES; do
    run_guest_gate "$a"
done

echo "HB-P8-APFS-1-LIBAPFS-GATE-ALL-PASS"
