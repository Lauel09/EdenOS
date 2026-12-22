#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-W4-corpus-tui-10-gate.sh -- Wave 4 CORPUS-TUI-10 dual-arch (arm64 + amd64)
# cold-boot gate for 10 real unmodified macOS TUI binaries + ncurses/libedit/terminfo/PTY parity.
#
# Usage:
#   tools/tests/HB-W4-corpus-tui-10-gate.sh [--host-only] [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
    elif [ -x /usr/local/bin/brew ]; then
        BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
    fi
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
FLEET_DIR="${EDEN_FLEET_DIR:-$(dirname "$ROOT")/fleet}"
CORPUS_DIR="$ROOT/tools/tests/corpus-tui-10"
HOST_SDK="${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}"

ARCH_MODE="both"
HOST_ONLY=0
OUT="/tmp/hb-w4-corpus-tui-10-gate"

while [ $# -gt 0 ]; do
    case "$1" in
        --host-only) HOST_ONLY=1; shift ;;
        --arch) ARCH_MODE="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--host-only] [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH_MODE" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH_MODE" >&2; exit 2 ;; esac

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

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
    printf 'HB-W4-corpus-tui-10 %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-W4-corpus-tui-10 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

FAILS=0
pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

verify_sysroot_isolation() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD/sysroot-$arch"
    echo "=== Sysroot isolation & terminfo check ($arch) ==="
    for f in libncurses.5.4.dylib libncurses.dylib libcurses.dylib libtermcap.dylib libpanel.5.4.dylib libpanel.dylib libedit.3.dylib libedit.dylib; do
        local p="$sysroot/usr/lib/$f"
        if [ ! -e "$p" ]; then
            fail "[$arch] missing $p"
            continue
        fi
        local got
        got=$(lipo -archs "$p" 2>/dev/null || echo "unknown")
        if [ "$got" = "$expect_lipo" ]; then
            pass "[$arch] $f lipo=$got"
        else
            fail "[$arch] $f lipo=$got (expected $expect_lipo)"
        fi
    done
    for ti in 78/xterm 78/xterm-256color 73/screen-256color 74/tmux-256color 76/vt100 64/dumb 61/ansi; do
        if [ -f "$sysroot/usr/share/terminfo/$ti" ]; then
            pass "[$arch] /usr/share/terminfo/$ti present"
        else
            fail "[$arch] /usr/share/terminfo/$ti missing"
        fi
    done
}

HOST_TPUT_LINE=""
run_host_phase() {
    echo "=== Host macOS CORPUS-TUI-10 Reference ==="
    local hdir="$OUT/host"
    mkdir -p "$hdir"
    /usr/bin/clang -O2 -Wall -Wextra -isysroot "$HOST_SDK" \
        "$CORPUS_DIR/ncurses-pty-probe.c" -lncurses -o "$hdir/ncurses-pty-probe"
    /usr/bin/clang -O2 -Wall -Wextra -isysroot "$HOST_SDK" \
        "$CORPUS_DIR/tui-pty-runner.c" -o "$hdir/tui-pty-runner"
    "$hdir/tui-pty-runner" --bin-dir /usr/bin --probe "$hdir/ncurses-pty-probe" \
        > "$hdir/host.out" 2>&1 || true
    sed 's/^/  [host] /' "$hdir/host.out"
    HOST_TPUT_LINE=$(grep '^TUI10 05-tput PASS ' "$hdir/host.out" | head -n 1 || true)
    if [ -n "$HOST_TPUT_LINE" ]; then
        pass "[host] tput golden captured"
    else
        fail "[host] tput golden missing"
    fi
    if grep -q '^TUI10-SUMMARY pass=10 fail=0 total=10$' "$hdir/host.out"; then
        pass "[host] CORPUS-TUI-10 10/10 PASS"
    else
        fail "[host] CORPUS-TUI-10 did not reach 10/10"
    fi
}

build_guest_bins() {
    local arch="$1" outdir="$2"
    local clang_arch="$arch"
    [ "$arch" = "amd64" ] && clang_arch="x86_64"
    local sysroot="$BUILD/sysroot-$arch"
    /usr/bin/clang -arch "$clang_arch" -mmacosx-version-min=10.15 -O2 -Wall -Wextra \
        -isysroot "$HOST_SDK" -Wl,-syslibroot,"$sysroot" -L"$sysroot/usr/lib" \
        "$CORPUS_DIR/ncurses-pty-probe.c" -lncurses -o "$outdir/ncurses-pty-probe"
    /usr/bin/clang -arch "$clang_arch" -mmacosx-version-min=10.15 -O2 -Wall -Wextra \
        -isysroot "$HOST_SDK" -Wl,-syslibroot,"$sysroot" -L"$sysroot/usr/lib" \
        "$CORPUS_DIR/tui-pty-runner.c" -o "$outdir/tui-pty-runner"
    codesign -f -s - "$outdir/ncurses-pty-probe" "$outdir/tui-pty-runner" >/dev/null 2>&1
    [ "$(lipo -archs "$outdir/ncurses-pty-probe")" = "$clang_arch" ]
    [ "$(lipo -archs "$outdir/tui-pty-runner")" = "$clang_arch" ]
}

stage_corpus_into_clone() {
    local arch="$1" clone="$2" bindir="$3"
    local tdir="$clone/opt/tui10/bin"
    mkdir -p "$tdir" "$clone/usr/local/bin"
    cp -f "$bindir/ncurses-pty-probe" "$clone/usr/local/bin/ncurses-pty-probe"
    cp -f "$bindir/tui-pty-runner" "$clone/usr/local/bin/tui-pty-runner"
    chmod 755 "$clone/usr/local/bin/ncurses-pty-probe" "$clone/usr/local/bin/tui-pty-runner"

    # Stage real unmodified universal macOS binaries into /opt/tui10/bin
    for b in vim less mg tput sqlite3 bc infocmp clear more ul; do
        cp -f "/usr/bin/$b" "$tdir/$b"
        chmod 755 "$tdir/$b"
    done
    cp -f "/bin/bash" "$tdir/bash"
    chmod 755 "$tdir/bash"
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmd="$3" marker="$4" timeout_s="$5"
    shift 5
    rm -f "$serial" "$qerr"
    python3 -u - "$serial" "$qerr" "$cmd" "$marker" "$timeout_s" "$@" <<'PY'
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
        t_end = min(deadline, time.time() + 40.0); ok = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send_paced("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail): ok = True; break
        if not ok:
            send_paced("echo TUI10-SHELL-42\n")
            if wait_for(rb"TUI10-SHELL-42", pos) < 0:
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
    local dir="$OUT/$arch"
    mkdir -p "$dir"
    local sysroot="$BUILD/sysroot-$arch"
    local base="$sysroot"
    if [ "$arch" = "arm64" ] && [ -d "$BUILD/sysroot-arm64-good" ]; then
        base="$BUILD/sysroot-arm64-good"
    fi

    echo "=== Cold-Boot EdenOS $arch CORPUS-TUI-10 ==="
    build_guest_bins "$arch" "$dir"

    local clone="$dir/sysroot-clone"
    rm -rf "$clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"

    # Overlay our freshly staged ncurses/panel/libedit/terminfo from sysroot-$arch
    mkdir -p "$clone/usr/lib" "$clone/usr/share"
    for f in libncurses.5.4.dylib libpanel.5.4.dylib libedit.3.dylib; do
        cp -f "$sysroot/usr/lib/$f" "$clone/usr/lib/$f"
    done
    ln -sfn libncurses.5.4.dylib "$clone/usr/lib/libncurses.dylib"
    ln -sfn libncurses.5.4.dylib "$clone/usr/lib/libcurses.dylib"
    ln -sfn libncurses.5.4.dylib "$clone/usr/lib/libtermcap.dylib"
    ln -sfn libpanel.5.4.dylib "$clone/usr/lib/libpanel.dylib"
    ln -sfn libedit.3.dylib "$clone/usr/lib/libedit.dylib"
    rm -rf "$clone/usr/share/terminfo"
    cp -R "$sysroot/usr/share/terminfo" "$clone/usr/share/terminfo"

    stage_corpus_into_clone "$arch" "$clone" "$dir"

    local img_base="$dir/eden-$arch"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    acquire_buildlock
    if [ "$arch" = "arm64" ]; then
        ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --hfs-free-mb 256 --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$dir/mkimage.log" 2>&1
    else
        ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --hfs-free-mb 256 --root "$clone" -o "${img_base}.img" ) > "$dir/mkimage.log" 2>&1
    fi
    release_buildlock

    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local ser="$dir/serial.log"
    local qerr="$dir/qemu.stderr"
    local guest_cmd="uname -a; /usr/local/bin/tui-pty-runner --bin-dir /opt/tui10/bin --probe /usr/local/bin/ncurses-pty-probe; printf 'CORPUS-TUI10-%s-DONE\n' '$arch'"

    acquire_bootslot
    if [ "$arch" = "arm64" ]; then
        local qbin_arm64="${EDEN_QEMU_ARM64:-$(command -v qemu-system-aarch64 2>/dev/null || printf '%s' "${BREW_PREFIX:-/usr/local}/bin/qemu-system-aarch64")}"
        local fw_arm64="${LADDER_FW:-${BREW_PREFIX:-/usr/local}/share/qemu/edk2-aarch64-code.fd}"
        run_qemu_serial_gate "$ser" "$qerr" "$guest_cmd" "CORPUS-TUI10-arm64-DONE" "${ARM64_TIMEOUT:-240}" \
            "$qbin_arm64" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 2 \
            -bios "$fw_arm64" \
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
        local qbin_amd64="${EDEN_QEMU_AMD64:-$(command -v qemu-system-x86_64 2>/dev/null || printf '%s' "${BREW_PREFIX:-/usr/local}/bin/qemu-system-x86_64")}"
        local fw_amd64="${OVMF_CODE:-${BREW_PREFIX:-/usr/local}/share/qemu/edk2-x86_64-code.fd}"
        run_qemu_serial_gate "$ser" "$qerr" "$guest_cmd" "CORPUS-TUI10-amd64-DONE" "${AMD64_TIMEOUT:-420}" \
            "$qbin_amd64" -M q35 -cpu Penryn -m 2G -smp 2 -accel tcg \
            -device virtio-rng-pci \
            -drive "file=$esp,format=raw,file.locking=off" \
            -drive "file=$hfs,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$fw_amd64" \
            -snapshot -display none -monitor none \
            -no-reboot -no-shutdown -serial stdio || true
        rm -f "$FLEET_DIR/x86-boot-allowed"
        X86_FLAG=0
    fi
    release_bootslot

    local clean="$dir/clean.log"
    python3 - "$ser" "$clean" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    echo "--- [$arch] Guest Output ---"
    grep -E "^(Darwin |TUI10 |TUI10-SUMMARY|DIAG |dyld:|Library not loaded:|Symbol not found:|CORPUS-TUI10-)" "$clean" | sed "s/^/  [$arch] /" || true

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

    for id in 01-vim 02-less 03-mg 04-bash-winch 05-tput 06-sqlite3 07-bc 08-infocmp-clear 09-more-ul 10-ncurses-probe; do
        if grep -q "^TUI10 $id PASS " "$clean"; then
            pass "[$arch] $id"
        else
            fail "[$arch] $id"
        fi
    done

    local guest_tput
    guest_tput=$(grep '^TUI10 05-tput PASS ' "$clean" | head -n 1 || true)
    if [ -n "$HOST_TPUT_LINE" ] && [ "$guest_tput" = "$HOST_TPUT_LINE" ]; then
        pass "[$arch] tput byte-for-byte parity vs host macOS"
    else
        fail "[$arch] tput mismatch vs host (guest='$guest_tput' host='$HOST_TPUT_LINE')"
    fi

    if grep -q "^TUI10-SUMMARY pass=10 fail=0 total=10$" "$clean"; then
        pass "[$arch] CORPUS-TUI-10 10/10 PASS"
    else
        fail "[$arch] CORPUS-TUI-10 did not reach 10/10"
    fi
}

run_host_phase
if [ "$HOST_ONLY" = 1 ]; then
    echo "=== HB-W4-corpus-tui-10-gate HOST-ONLY DONE (fails=$FAILS) ==="
    exit 0
fi

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_sysroot_isolation arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_sysroot_isolation amd64
fi

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arch amd64
fi

echo "=== HB-W4-corpus-tui-10-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
