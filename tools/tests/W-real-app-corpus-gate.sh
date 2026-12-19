#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# W-real-app-corpus-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) cold-boot
# verification gate for W-real-app-corpus (CORPUS-APP-10): 10 real unmodified
# stock-SDK macOS .app bundles with host-vs-guest behavioral parity and 0 crashes.
#
# Usage:
#   tools/tests/W-real-app-corpus-gate.sh [--host-only] [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
FLEET_DIR="/Users/ariya/eden-os/fleet"
CORPUS_DIR="$ROOT/tools/tests/corpus-app-10"
HOST_REF="$CORPUS_DIR/corpus.host.txt"
HOST_SDK="${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}"

ARCH_MODE="both"
HOST_ONLY=0
SKIP_HOST=0
OUT="/tmp/w-real-app-corpus-gate"

while [ $# -gt 0 ]; do
    case "$1" in
        --host-only) HOST_ONLY=1; shift ;;
        --skip-host) SKIP_HOST=1; shift ;;
        --arch) ARCH_MODE="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        -h|--help)
            echo "Usage: $0 [--host-only] [--skip-host] [--arch arm64|amd64|both] [--out DIR]"
            exit 0
            ;;
        *) echo "Usage: $0 [--host-only] [--skip-host] [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH_MODE" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH_MODE" >&2; exit 2 ;; esac

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"

BL=0; SLOT=""; X86_FLAG=0
cleanup() {
    [ "$X86_FLAG" = 0 ] || { rm -f "$FLEET_DIR/x86-boot-allowed"; X86_FLAG=0; }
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
    printf 'W-real-app-corpus %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'W-real-app-corpus %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

FAILS=0
pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

APP_IDS="01-alacritty 02-nib-autolayout 03-doc-calayer 04-swift6-cocoa 05-metal-compute 06-opengl-fbo 07-graphics-imageio 08-audio-media 09-dmg-netsec 10-pkg-cocoa"

run_host_phase() {
    echo "=== Host macOS CORPUS-APP-10 Reference ==="
    local host_arch
    host_arch="$(uname -m)"
    local hdir="$OUT/host"
    mkdir -p "$hdir"

    /usr/bin/python3 "$CORPUS_DIR/build-corpus.py" \
        --arch "$host_arch" --out "$hdir" --sdk "$HOST_SDK" --repo-root "$ROOT"

    sh "$CORPUS_DIR/guest-runner.sh" \
        --mode host \
        --apps-dir "$hdir/apps" \
        --pkgs-dir "$hdir/packages" \
        --lsreg "$hdir/bin/corpus-lsreg" \
        > "$hdir/host.out" 2>&1 || true

    sed 's/^/  [host] /' "$hdir/host.out"

    if grep -q '^CORPUS-APP10-SUMMARY pass=10 fail=0 total=10$' "$hdir/host.out" && \
       grep -q '^CORPUS-APP10-CRASHES new=0$' "$hdir/host.out"; then
        grep -E '^CORPUS-APP10 ' "$hdir/host.out" > "$HOST_REF"
        pass "[host] CORPUS-APP-10 10/10 PASS (reference saved to corpus.host.txt)"
    else
        fail "[host] CORPUS-APP-10 did not reach 10/10"
    fi
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmd="$3" marker="$4" timeout_s="$5"
    shift 5
    rm -f "$serial" "$qerr"
    /usr/bin/python3 -u - "$serial" "$qerr" "$cmd" "$marker" "$timeout_s" "$@" <<'PY'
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
        proc.stdin.write(ch.encode("utf-8")); proc.stdin.flush(); pump(0.0); time.sleep(0.025)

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
            send_paced("echo APP10-SHELL-42\n")
            if wait_for(rb"APP10-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True); time.sleep(0.8); pump(0.0)
            proc.terminate()
            try: proc.wait(timeout=5)
            except subprocess.TimeoutExpired: proc.kill(); proc.wait()
finally:
    if proc.poll() is None: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
}

run_guest_arch() {
    local arch="$1"
    local clang_arch="$arch"
    [ "$arch" = "amd64" ] && clang_arch="x86_64"
    local dir="$OUT/$arch"
    mkdir -p "$dir"
    local sysroot="$BUILD/sysroot-$arch"

    echo "================================================================"
    echo "=== Cold-Boot EdenOS $arch CORPUS-APP-10 ==="
    echo "================================================================"

    /usr/bin/python3 "$CORPUS_DIR/build-corpus.py" \
        --arch "$clang_arch" --out "$dir/staged" --sdk "$HOST_SDK" --repo-root "$ROOT"

    local clone="$dir/sysroot-clone"
    local img_base="$dir/eden-$arch"

    acquire_buildlock
    rm -rf "$clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    rm -rf "$clone/System/Library/Kernels/kernel.dSYM"

    # Stage apps 01..08 into /Applications, and .dmg (09) + .pkg (10) into /var/tmp/corpus-app-10
    mkdir -p "$clone/Applications" "$clone/var/tmp/corpus-app-10" "$clone/usr/local/bin"
    for app in Alacritty.app CorpusNibApp.app CorpusDocLayerApp.app CorpusSwiftApp.app \
               CorpusMetalApp.app CorpusOpenGLApp.app CorpusGraphicsApp.app CorpusMediaApp.app; do
        rm -rf "$clone/Applications/$app"
        cp -R "$dir/staged/apps/$app" "$clone/Applications/$app"
    done
    rm -rf "$clone/Applications/CorpusNetSecApp.app" "$clone/Applications/CorpusPkgApp.app"
    cp -f "$dir/staged/packages/CorpusNetSecApp.dmg" "$clone/var/tmp/corpus-app-10/CorpusNetSecApp.dmg"
    cp -f "$dir/staged/packages/CorpusPkgApp.pkg" "$clone/var/tmp/corpus-app-10/CorpusPkgApp.pkg"
    cp -f "$dir/staged/bin/corpus-lsreg" "$clone/usr/local/bin/corpus-lsreg"
    cp -f "$CORPUS_DIR/guest-runner.sh" "$clone/usr/local/bin/corpus-app10-runner.sh"
    chmod 0755 "$clone/usr/local/bin/corpus-lsreg" "$clone/usr/local/bin/corpus-app10-runner.sh"

    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [$arch] Building cold boot image..."
    if [ "$arch" = "arm64" ]; then
        ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --hfs-free-mb 256 --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$dir/mkimage.log" 2>&1
    else
        ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --hfs-free-mb 640 --root "$clone" -o "${img_base}.img" ) > "$dir/mkimage.log" 2>&1
    fi
    rm -rf "$clone"
    release_buildlock

    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local ser="$dir/serial.log"
    local qerr="$dir/qemu.stderr"
    local guest_cmd="uname -a; /bin/sh /usr/local/bin/corpus-app10-runner.sh --mode guest; printf 'CORPUS-APP10-%s-DONE\n' '$arch'"

    acquire_bootslot
    if [ "$arch" = "arm64" ]; then
        run_qemu_serial_gate "$ser" "$qerr" "$guest_cmd" "CORPUS-APP10-arm64-DONE" "${ARM64_TIMEOUT:-300}" \
            /opt/homebrew/bin/qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 2 \
            -bios "${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}" \
            -device virtio-gpu-pci \
            -audiodev none,id=aud0 -device intel-hda -device hda-duplex,audiodev=aud0 \
            -drive "if=none,id=esp,format=raw,file=$esp" \
            -device virtio-blk-device,drive=esp \
            -device virtio-rng-device -display none -monitor none -no-reboot -no-shutdown \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$hfs" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -snapshot -serial stdio || true
    else
        mkdir -p "$FLEET_DIR"
        touch "$FLEET_DIR/x86-boot-allowed"
        X86_FLAG=1
        run_qemu_serial_gate "$ser" "$qerr" "$guest_cmd" "CORPUS-APP10-amd64-DONE" "${AMD64_TIMEOUT:-540}" \
            /opt/homebrew/bin/qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -smp 2 -accel tcg \
            -vga none -device virtio-gpu-pci \
            -audiodev none,id=aud0 -device intel-hda -device hda-duplex,audiodev=aud0 \
            -device virtio-rng-pci \
            -drive "file=$esp,format=raw,file.locking=off" \
            -drive "file=$hfs,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}" \
            -snapshot -display none -monitor none \
            -no-reboot -no-shutdown -serial stdio || true
        rm -f "$FLEET_DIR/x86-boot-allowed"
        X86_FLAG=0
    fi
    release_bootslot

    local clean="$dir/clean.log"
    /usr/bin/python3 - "$ser" "$clean" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    echo "--- [$arch] Guest Output ---"
    grep -E "^(Darwin |CORPUS-UNPACK |CORPUS-APP10|  \[err\] |  \[out\] |dyld:|Library not loaded:|Symbol not found:)" "$clean" | sed "s/^/  [$arch] /" || true

    if grep -qE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$clean"; then
        fail "[$arch] kernel panic detected"
    else
        pass "[$arch] zero kernel panics"
    fi
    if grep -qE "dyld:.*(Library not loaded|Symbol not found)|Symbol not found:" "$clean"; then
        fail "[$arch] unresolved dyld symbol or missing library"
    else
        pass "[$arch] zero unresolved dyld symbols"
    fi
    if grep -q "^CORPUS-APP10-CRASHES new=0$" "$clean"; then
        pass "[$arch] zero ReportCrash corpses"
    else
        fail "[$arch] ReportCrash corpses detected or missing check"
    fi

    for id in $APP_IDS; do
        local gline hline
        gline=$(grep "^CORPUS-APP10 $id PASS " "$clean" | head -n 1 || true)
        hline=""
        [ -f "$HOST_REF" ] && hline=$(grep "^CORPUS-APP10 $id PASS " "$HOST_REF" | head -n 1 || true)
        if [ -z "$gline" ]; then
            fail "[$arch] $id did not PASS"
        elif [ -z "$hline" ]; then
            pass "[$arch] $id (PASS; awaiting host ref)"
        elif [ "$gline" = "$hline" ]; then
            pass "[$arch] $id (exact host parity)"
        else
            fail "[$arch] $id parity mismatch (guest='$gline' host='$hline')"
        fi
    done

    if grep -q "^CORPUS-APP10-SUMMARY pass=10 fail=0 total=10$" "$clean"; then
        pass "[$arch] CORPUS-APP-10 10/10 PASS"
    else
        fail "[$arch] CORPUS-APP-10 did not reach 10/10"
    fi

    # Clean up heavy disk images after verification
    rm -f "${img_base}.img" "${img_base}.esp.img" "${img_base}.hfs.img"
}

if [ "$SKIP_HOST" = 0 ]; then
    run_host_phase
fi
if [ "$HOST_ONLY" = 1 ]; then
    echo "=== W-real-app-corpus-gate HOST-ONLY DONE (fails=$FAILS) ==="
    [ "$FAILS" -eq 0 ]
    exit $?
fi

if [ "$SKIP_HOST" = 0 ]; then
    [ -s "$HOST_REF" ] || { echo "FAIL: missing host reference $HOST_REF" >&2; exit 1; }
fi

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arch amd64
fi

echo "=== W-real-app-corpus-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
if [ "$FAILS" -eq 0 ]; then
    echo "CORPUS-APP-10-PASS"
    exit 0
else
    exit 1
fi
