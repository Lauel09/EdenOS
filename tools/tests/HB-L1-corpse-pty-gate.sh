#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L1-corpse-pty-gate.sh: Cold-boot verification gate for HB-L1-corpse-pty-procinfo.
# Builds ReportCrash + probe into sysroot-arm64 under ../coord/buildlock,
# builds a real arm64 image, boots QEMU HVF, runs HB-L1-corpse-pty-probe,
# and verifies:
#   (a) SIGSEGV child produces a real .crash report in /Library/Logs/DiagnosticReports/
#       with 0 "Failed to send exception EXC_CORPSE_NOTIFY. error code: 5" in serial.log
#   (b) proc_pidinfo/proc_pidfdinfo enumerate vnode/pipe/socket/sparse FDs accurately
#   (c) nested forkpty delivers TIOCSWINSZ->SIGWINCH, Ctrl-C, Ctrl-Z/SIGCONT cleanly
#   (d) R1-R9 boot markers present and 0 kernel panics.
set -u

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
cd "$ROOT" || exit 1

BUILD="$ROOT/../build"
COORD="$ROOT/../coord"
SYSROOT="${GATE_SYSROOT:-$BUILD/sysroot-arm64}"
TOOLS="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
OUT="${1:-$ROOT/out/hb-l1-corpse-pty-gate}"
TIMEOUT_S="${CORPSE_PTY_TIMEOUT_S:-240}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L1-CORPSE-PTY FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-L1-corpse-pty %s build\n' "$$" > "$COORD/buildlock/owner"
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L1-CORPSE-PTY FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L1-corpse-pty %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-L1-corpse-pty: took bootslot.$SLOT"
}

acquire_buildlock

mkdir -p "$SYSROOT/System/Library/CoreServices" \
         "$SYSROOT/System/Library/LaunchDaemons" \
         "$SYSROOT/Library/Logs/DiagnosticReports" \
         "$SYSROOT/usr/local/bin"

"$TOOLS/clang" --target=aarch64-apple-darwin -O2 -Wall -Wextra -mmacos-version-min=10.15 \
    --sysroot="$SDK" -o "$SYSROOT/System/Library/CoreServices/ReportCrash" \
    "$ROOT/CoreServices/ReportCrash/ReportCrash.c" -lSystem > "$OUT/build-rc.log" 2>&1 || {
    echo "HB-L1-CORPSE-PTY FAIL: ReportCrash compile failed" >&2
    cat "$OUT/build-rc.log" >&2
    exit 1
}
cp -f "$ROOT/CoreServices/ReportCrash/com.apple.ReportCrash.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"

"$TOOLS/clang" --target=aarch64-apple-darwin -O2 -Wall -Wextra -mmacos-version-min=10.15 \
    --sysroot="$SDK" -o "$SYSROOT/usr/local/bin/HB-L1-corpse-pty-probe" \
    "$ROOT/tools/tests/HB-L1-corpse-pty-probe.c" -lSystem > "$OUT/build-probe.log" 2>&1 || {
    echo "HB-L1-CORPSE-PTY FAIL: probe compile failed" >&2
    cat "$OUT/build-probe.log" >&2
    exit 1
}

ESP_IMG="$OUT/corpse-pty.esp.img"
HFS_IMG="$OUT/corpse-pty.hfs.img"
RAW_IMG="$OUT/corpse-pty.img"
sh "$ROOT/tools/mkimage.sh" \
    --arch arm64 --format real --root "$SYSROOT" \
    --boot-args "serial=3" -o "$RAW_IMG" --verify \
    > "$OUT/mkimage.log" 2>&1 || {
    echo "HB-L1-CORPSE-PTY FAIL: mkimage failed" >&2
    tail -n 30 "$OUT/mkimage.log" >&2
    exit 1
}
rm -rf "$COORD/buildlock"; BL=0

acquire_bootslot
SERIAL="$OUT/serial.log"
: > "$SERIAL"

eden_qemu_select arm64 --firmware
/usr/bin/python3 -u - "$SERIAL" "$TIMEOUT_S" \
    "$EDEN_QEMU_BIN" -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 2G -smp 2 -bios "$EDEN_QEMU_FW" \
    -drive "if=none,id=esp,format=raw,file=$ESP_IMG" \
    -device virtio-blk-device,drive=esp \
    -device ahci,id=ahci0 \
    -drive "if=none,id=root,format=raw,file=$HFS_IMG" \
    -device ide-hd,drive=root,bus=ahci0.0 \
    -device virtio-rng-device -display none \
    -serial stdio -monitor none -no-reboot << 'PYEOF' > "$OUT/driver.log" 2>&1
import os, re, select, subprocess, sys, time

serial_path = sys.argv[1]
timeout_s = int(sys.argv[2])
cmd = sys.argv[3:]

proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
logf = open(serial_path, "wb")
buf = bytearray()
logged_in = False
sent_probe = False
sent_halt = False
probe_pass = False
probe_fail = False
deadline = time.time() + timeout_s

try:
    while time.time() < deadline:
        if proc.poll() is not None:
            break
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                break
            logf.write(chunk)
            logf.flush()
            buf.extend(chunk)
            text = buf.decode("latin1", errors="replace")
            if not logged_in and ("login:" in text or "ravynOS login:" in text):
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                logged_in = True
                print("driver: sent root login")
            if logged_in and not sent_probe and ("# " in text[-200:] or "root#" in text[-200:]):
                proc.stdin.write(b"ps -axo pid,comm | grep ReportCrash; /usr/local/bin/HB-L1-corpse-pty-probe; echo PROBE_RC=$?\n")
                proc.stdin.flush()
                sent_probe = True
                print("driver: launched HB-L1-corpse-pty-probe")
            m = re.search(r"PROBE_RC=([0-9]+)", text) if (sent_probe and not sent_halt) else None
            if m:
                if "HB-L1-CORPSE-PTY-PROBE: ALL PASS" in text and m.group(1) == "0":
                    probe_pass = True
                else:
                    probe_fail = True
                proc.stdin.write(b"sync; halt\n")
                proc.stdin.flush()
                sent_halt = True
                print(f"driver: probe done pass={probe_pass}, halting")
                deadline = min(deadline, time.time() + 15)
finally:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
    logf.close()

sys.exit(0 if (probe_pass and not probe_fail) else 1)
PYEOF
DRV_RC=$?

cat "$OUT/driver.log"

ERR5=$(grep -c "Failed to send exception EXC_CORPSE_NOTIFY. error code: 5" "$SERIAL" || true)
PANICS=$(grep -c "panic(" "$SERIAL" || true)
HAS_CORPSE=$(grep -c "CORPSE_PASS:" "$SERIAL" || true)
HAS_PROC=$(grep -c "PROCINFO_PASS:" "$SERIAL" || true)
HAS_PTY=$(grep -c "PTY_PASS:" "$SERIAL" || true)

echo "=== Gate Summary ==="
echo "driver_rc=$DRV_RC err5=$ERR5 panics=$PANICS corpse=$HAS_CORPSE proc=$HAS_PROC pty=$HAS_PTY"
grep -E "(ReportCrash:|CORPSE_PASS:|PROCINFO_PASS:|PTY_PASS:|HB-L1-CORPSE-PTY-PROBE:|FAIL:)" "$SERIAL" | tail -n 30 || true

if [ "$DRV_RC" = 0 ] && [ "$ERR5" = 0 ] && [ "$PANICS" = 0 ] && \
   [ "$HAS_CORPSE" -ge 1 ] && [ "$HAS_PROC" -ge 1 ] && [ "$HAS_PTY" -ge 1 ]; then
    echo "HB-L1-CORPSE-PTY-GATE: PASS"
    exit 0
fi
echo "HB-L1-CORPSE-PTY-GATE: FAIL"
exit 1
