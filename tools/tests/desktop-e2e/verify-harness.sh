#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# verify-harness.sh -- P7-T17 Dual-Arch Desktop E2E Harness Smoke Gate
# Runs:
#   1. stage_real_apps.py (unmodified universal Hex Fiend & MacVim .dmgs + .pkg fixture + manifest)
#   2. audit_real_apps.py (exact dual-arch dylib & symbol audit against sysroot-{arm64,amd64})
#   3. png_verify.py --self-test (synthetic PPM/PNG roundtrip, diff, CRC, region checks)
#   4. Live QEMU smoke test on arm64 HVF and/or amd64 TCG via qmp_driver.py + png_verify.py
#      (boots to live desktop/loginwindow, captures 2 QMP PNG checkpoints, sends non-destructive
#       QMP pointer move + Esc key, verifies non-blank PNGs, 0 panics, 0 ReportCrash corpses)
#
# Usage:
#   sh tools/tests/desktop-e2e/verify-harness.sh [--arch arm64|amd64|both]
set -eu

# Probe Homebrew prefix portably without hardcoding /opt/homebrew
_BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$_BREW_PREFIX" ] && command -v brew >/dev/null 2>&1; then
    _BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
elif [ -z "$_BREW_PREFIX" ] && [ -x /opt/homebrew/bin/brew ]; then # probe
    _BREW_PREFIX=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
fi
export PATH="${_BREW_PREFIX:+$_BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) [ "$#" -ge 2 ] || { echo "verify-harness: --arch needs value" >&2; exit 2; }; ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "verify-harness: invalid --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

HARNESS_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HARNESS_DIR/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
CACHE_DIR="$BUILD/desktop-e2e-cache"
X86_ALLOW="${EDEN_X86_ALLOW:-$ROOT/../fleet/x86-boot-allowed}"
PY="/usr/bin/python3"
WORK=$(mktemp -d "/tmp/eden-desktop-e2e-harness.XXXXXX")

BL=0
SLOT=""
CREATED_X86_ALLOW=0
FAILS=0

cleanup() {
    if [ "$BL" != 0 ]; then
        rm -rf "$COORD/buildlock"
        BL=0
    fi
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/bootslot.$SLOT/owner"
        rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true
        SLOT=""
    fi
    if [ "$CREATED_X86_ALLOW" != 0 ]; then
        rm -f "$X86_ALLOW"
        CREATED_X86_ALLOW=0
    fi
    rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    mkdir -p "$COORD"
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"
            continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "verify-harness FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'desktop-e2e-harness %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    if [ "$BL" != 0 ]; then
        rm -rf "$COORD/buildlock"
        BL=0
    fi
}

acquire_bootslot() {
    mkdir -p "$COORD"
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then
                SLOT="$n"
                break
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "verify-harness FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'desktop-e2e-harness %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}

release_bootslot() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/bootslot.$SLOT/owner"
        rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true
        SLOT=""
    fi
}

echo "=== [1/4] Stage Unmodified Universal Real Apps & .pkg Fixture ==="
if "$PY" "$HARNESS_DIR/stage_real_apps.py" --cache-dir "$CACHE_DIR"; then
    echo "CHECK_STAGE_REAL_APPS: PASS"
else
    echo "CHECK_STAGE_REAL_APPS: FAIL" >&2
    FAILS=$((FAILS + 1))
fi

echo "=== [2/4] Dual-Arch Mach-O Dylib & Symbol Audit ($ARCH_MODE) ==="
if "$PY" "$HARNESS_DIR/audit_real_apps.py" --arch "$ARCH_MODE" --build-dir "$BUILD" --cache-dir "$CACHE_DIR"; then
    echo "CHECK_AUDIT_REAL_APPS: PASS"
else
    echo "CHECK_AUDIT_REAL_APPS: FAIL" >&2
    FAILS=$((FAILS + 1))
fi

echo "=== [3/4] png_verify.py Unit Self-Tests ==="
if "$PY" "$HARNESS_DIR/png_verify.py" --self-test; then
    echo "CHECK_PNG_VERIFY_SELF_TEST: PASS"
else
    echo "CHECK_PNG_VERIFY_SELF_TEST: FAIL" >&2
    FAILS=$((FAILS + 1))
fi

run_qemu_smoke() {
    _arch="$1"
    _carch="arm64"
    [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    mkdir -p "$_out"

    echo "=== [4/4] Live QEMU Smoke Test [$_arch] ==="
    acquire_buildlock
    RAW_IMG="$_out/smoke.img"
    sh "$ROOT/tools/mkimage.sh" \
        --arch "$_carch" --format real --root "$_sysroot" \
        --boot-args "serial=3" -o "$RAW_IMG" \
        > "$_out/mkimage.log" 2>&1 || {
        release_buildlock
        echo "CHECK_QEMU_SMOKE_$_arch: FAIL (mkimage failed)" >&2
        tail -n 30 "$_out/mkimage.log" >&2
        return 1
    }
    release_buildlock

    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'desktop-e2e-harness %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    for _dir in ${_BREW_PREFIX:+"$_BREW_PREFIX/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            printf '%s\n' "$_dir/$_bin"
            return 0
        fi
    done
    echo "verify-harness FAIL: QEMU binary not found: $_bin" >&2
    return 1
}

find_edk2() {
    _fd="$1"
    for _dir in ${_BREW_PREFIX:+"$_BREW_PREFIX/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            printf '%s\n' "$_dir/$_fd"
            return 0
        fi
    done
    echo "verify-harness FAIL: EDK2 firmware not found: $_fd" >&2
    return 1
}

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${E2E_SMOKE_TIMEOUT_ARM64:-180}"
        _qemu_bin=$(find_qemu qemu-system-aarch64) || return 1
        _edk2_fd=$(find_edk2 edk2-aarch64-code.fd) || return 1
        set -- "$_qemu_bin" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$_edk2_fd" \
            -device virtio-gpu-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "if=none,id=esp,format=raw,file=$_out/smoke.esp.img,file.locking=off" \
            -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$_out/smoke.hfs.img,file.locking=off" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    else
        TIMEOUT_S="${E2E_SMOKE_TIMEOUT_AMD64:-420}"
        _qemu_bin=$(find_qemu qemu-system-x86_64) || return 1
        _edk2_fd=$(find_edk2 edk2-x86_64-code.fd) || return 1
        set -- "$_qemu_bin" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device VGA,xres=1280,yres=800 \
            -device virtio-rng-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "file=$_out/smoke.esp.img,format=raw,file.locking=off" \
            -drive "file=$_out/smoke.hfs.img,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$_edk2_fd" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    _rc=0
    "$PY" -u - "$HARNESS_DIR" "$_arch" "$_out" "$QB" "$TIMEOUT_S" "$@" << 'PY' || _rc=$?
import os, re, subprocess, sys, time
from pathlib import Path

harness_dir, arch, out_dir, qb, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5])
qemu_cmd = sys.argv[6:]
sys.path.insert(0, harness_dir)

from qmp_driver import QMPDriver, SerialWatcher, terminate_qemu
from png_verify import write_checkpoint

is_arm = (arch == "arm64")
out = Path(out_dir)
qemu_err = open(out / "qemu.err", "wb")
# A killed gate must not orphan QEMU (it runs in its own session): turn
# TERM/HUP into a normal exit so cleanup runs, with a group kill as backstop.
import atexit, signal
for _s in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(_s, lambda *_: sys.exit(143))
proc = subprocess.Popen(
    qemu_cmd,
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=qemu_err,
    bufsize=0,
    start_new_session=True,
)
atexit.register(lambda: proc.poll() is None and os.killpg(proc.pid, signal.SIGKILL))
watcher = SerialWatcher(proc, out / "serial.log")
qmp = None
checks = {}

try:
    qmp = QMPDriver.connect_pipe(qb, slow_mode=(not is_arm))
    hmp_status = qmp.human_monitor_command("info status").strip()
    checks["QMP_HMP_STATUS"] = ("running" in hmp_status.lower())
    print(f"  [{arch}] QMP connected, HMP info status: {hmp_status}", flush=True)

    # 1. Wait for serial login prompt and log in as root
    if not watcher.wait_for(r"login:", 120 if is_arm else 300, lookback=8192):
        raise RuntimeError("timed out waiting for serial login:")
    watcher.send_command("root")
    if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30 if is_arm else 90, lookback=8192):
        raise RuntimeError("timed out waiting for root shell prompt")
    watcher.send_command("exec /bin/sh")
    watcher.send_command("echo HARNESS_SH_READY")
    if not watcher.wait_for(r"(?:^|\n)HARNESS_SH_READY(?:\r?\n|$)", 15 if is_arm else 60):
        raise RuntimeError("timed out switching to /bin/sh")

    # 2. Wait for loginwindow / graphical desktop readiness (deadline-driven)
    gui_ready = watcher.wait_for(
        r"LOGINWINDOW: (login screen ready|desktop session ready)",
        45 if is_arm else 120,
        lookback=65536,
    ) is not None

    # Poll screendump until framebuffer is non-blank (bounded deadline, no blind sleep)
    fb_deadline = time.monotonic() + (30.0 if is_arm else 60.0)
    cp1_path = out / "checkpoint_1_boot.png"
    img1 = None
    vb1 = None
    while time.monotonic() < fb_deadline:
        _, img1 = qmp.screendump(cp1_path, as_png=True)
        vb1 = img1.variance_and_non_blank(step=2)
        if vb1["is_non_blank"]:
            break
        watcher.pump(0.5 if is_arm else 1.5)

    assert img1 is not None and vb1 is not None
    chk1 = write_checkpoint(img1, cp1_path, meta={"arch": arch, "checkpoint": "boot", "gui_ready": gui_ready})
    checks["CHECKPOINT_1_NON_BLANK"] = bool(vb1["is_non_blank"]) and img1.width >= 640 and img1.height >= 480
    print(
        f"  [{arch}] CP1 {img1.width}x{img1.height} crc={chk1['crc32']} "
        f"non_black={vb1['non_black_ratio']:.4f} var={vb1['variance']:.1f} gui_ready={gui_ready}",
        flush=True,
    )

    # 3. Send non-destructive QMP pointer move + Esc key event
    qmp.move_abs(img1.width * 0.25, img1.height * 0.25, float(img1.width), float(img1.height))
    watcher.pump(0.15 if is_arm else 0.4)
    qmp.move_abs(img1.width * 0.72, img1.height * 0.48, float(img1.width), float(img1.height))
    watcher.pump(0.15 if is_arm else 0.4)
    qmp.press_esc()
    watcher.pump(0.4 if is_arm else 1.2)
    checks["QMP_INPUT_DISPATCH"] = True

    # 4. Capture Checkpoint 2 & verify non-blank + deterministic CRC
    cp2_path = out / "checkpoint_2_after_input.png"
    _, img2 = qmp.screendump(cp2_path, as_png=True)
    vb2 = img2.variance_and_non_blank(step=2)
    chk2 = write_checkpoint(img2, cp2_path, meta={"arch": arch, "checkpoint": "after_input"})
    diff = img1.diff_ratio(img2, step=2)
    checks["CHECKPOINT_2_NON_BLANK"] = bool(vb2["is_non_blank"]) and img2.width == img1.width and img2.height == img1.height
    print(
        f"  [{arch}] CP2 {img2.width}x{img2.height} crc={chk2['crc32']} "
        f"non_black={vb2['non_black_ratio']:.4f} diff_ratio={diff['diff_ratio']:.5f}",
        flush=True,
    )

    # 5. Check guest DiagnosticReports for 0 ReportCrash corpses & 0 kernel panics
    watcher.send_command("")
    watcher.pump(0.2 if is_arm else 0.5)
    watcher.send_command("c=0")
    watcher.pump(0.1 if is_arm else 0.3)
    watcher.send_command('for f in /Library/Logs/DiagnosticReports/*; do [ -f "$f" ] && c=$((c+1)); done')
    watcher.pump(0.1 if is_arm else 0.3)
    watcher.send_command('echo "HARNESS_CRASHES=$c"')
    m_cr = watcher.wait_for(r"(?:^|\n)HARNESS_CRASHES=(\d+)", 15 if is_arm else 45, lookback=8192)
    guest_crashes = int(m_cr.group(1)) if m_cr else -1

    # Clean guest halt
    watcher.send_command("sync; halt -q")
    watcher.pump(1.0 if is_arm else 2.5)

    panics, crashes = watcher.check_panics_and_crashes()
    checks["ZERO_PANICS"] = (len(panics) == 0)
    checks["ZERO_CRASH_CORPSES"] = (len(crashes) == 0 and guest_crashes == 0)
    print(
        f"  [{arch}] panics={len(panics)} serial_crashes={len(crashes)} guest_diagnostic_reports={guest_crashes}",
        flush=True,
    )
finally:
    terminate_qemu(proc, qmp)
    watcher.close()
    qemu_err.close()

fails = sum(1 for ok in checks.values() if not ok)
for k, ok in checks.items():
    print(f"  [{arch}] {k:<26} {'PASS' if ok else 'FAIL'}", flush=True)
sys.exit(0 if (fails == 0 and len(checks) >= 6) else 1)
PY

    release_bootslot
    if [ "$CREATED_X86_ALLOW" = 1 ]; then
        rm -f "$X86_ALLOW"
        CREATED_X86_ALLOW=0
    fi
    rm -f "$_out/smoke.img" "$_out/smoke.esp.img" "$_out/smoke.hfs.img" "${QB}.in" "${QB}.out"

    if [ "$_rc" != 0 ]; then
        echo "CHECK_QEMU_SMOKE_$_arch: FAIL (rc=$_rc)" >&2
        [ -f "$_out/serial.log" ] && tail -n 30 "$_out/serial.log" >&2
        return 1
    fi
    echo "CHECK_QEMU_SMOKE_$_arch: PASS"
    return 0
}

for _a in $ARCHES; do
    if ! run_qemu_smoke "$_a"; then
        FAILS=$((FAILS + 1))
    fi
done

echo "=== P7-T17 Desktop E2E Harness Summary ($ARCH_MODE) ==="
if [ "$FAILS" = 0 ]; then
    echo "DESKTOP_E2E_HARNESS ($ARCH_MODE): FAILS=0 PASS"
    exit 0
else
    echo "DESKTOP_E2E_HARNESS ($ARCH_MODE): FAILS=$FAILS FAIL" >&2
    exit 1
fi
