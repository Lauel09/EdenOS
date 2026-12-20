#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# P8-MEDIA-1-kernel-audio-gate.sh -- Cold QEMU dual-arch (arm64 + amd64) gate for
# Multi-Instance IOAudioFamily, IOVirtIOSound (virtio-snd), and EdenIntelHDA RT fixes.
set -euo pipefail

ARCH="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:-both}"; shift 2 ;;
        --arch=*) ARCH="${1#*=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_ROOT="$(cd "$ROOT/../build" && pwd)"
COORD="$(cd "$ROOT/../coord" && pwd)"
LOCK="$COORD/buildlock"
TC="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
CC_WRAP="$ROOT/out/audio-ccache/clang"
CXX_WRAP="$ROOT/out/audio-ccache/clang++"
OUT="$ROOT/out/p8-media-1"
mkdir -p "$OUT" "$ROOT/out/audio-ccache" "$BUILD_ROOT/ccache"
export PATH="/opt/homebrew/bin:$PATH"

cat > "$CC_WRAP" <<EOF
#!/bin/sh
export CCACHE_DIR="$BUILD_ROOT/ccache"
exec /opt/homebrew/bin/ccache "$TC/usr/bin/clang" "\$@"
EOF
cat > "$CXX_WRAP" <<EOF
#!/bin/sh
export CCACHE_DIR="$BUILD_ROOT/ccache"
exec /opt/homebrew/bin/ccache "$TC/usr/bin/clang++" "\$@"
EOF
chmod +x "$CC_WRAP" "$CXX_WRAP"

acquire_lock() {
    while ! mkdir "$LOCK" 2>/dev/null; do sleep 1; done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT
}
release_lock() { rmdir "$LOCK" 2>/dev/null || true; trap - EXIT; }

verify_arch() {
    local want="$1"; shift
    for bin in "$@"; do
        local archs
        archs="$(lipo -archs "$bin" 2>&1 || true)"
        echo "  lipo -archs $(basename "$bin"): $archs"
        echo "$archs" | grep -qw "$want" || { echo "FAIL: cross-arch contamination in $bin (expected $want, got $archs)"; exit 1; }
    done
}

build_and_promote() {
    local arch="$1" karch="$2" triple="$3" sdk="$4" sr="$5" objdir="$6"
    local stage="$OUT/stage-$arch"
    rm -rf "$stage"; mkdir -p "$stage"
    echo "=== [$arch] Building IOAudioFamily + IOVirtIOSound + EdenIntelHDA kexts (ccache) ==="

    local common_bmake=(
        TARGET_ARCH="$karch" CpuArch="$karch" DARWIN_MAJOR=21
        ROOT_SOURCE_DIR="$ROOT" ROOT_BINARY_DIR="$BUILD_ROOT"
        XNU_SOURCE_DIR="$ROOT/Kernel/xnu" KEXT_SOURCE_DIR="$ROOT/Kernel/Extensions"
        EDEN_SDKROOT="$sdk" SYSROOT_DIR="$sr" MAKEOBJDIRPREFIX="$objdir"
        CC="$CC_WRAP" CXX="$CXX_WRAP" TARGET_CLANG="$CC_WRAP" TARGET_CLANGXX="$CXX_WRAP"
        TOOLCHAIN="$TC" TOOLS="$TC/usr/bin"
    )
    for kext in IOAudioFamily IOVirtIOSound EdenIntelHDA; do
        local kdir="$ROOT/Kernel/Extensions/$kext"
        local kobj="$objdir$kdir"
        rm -rf "$kdir/$kext.kext" "$kdir/kmod_info.c" "$kdir"/*.o "$kobj/$kext.kext"
        if ! bmake -m "$ROOT/BSD/share/mk" -C "$kdir" "${common_bmake[@]}" all > "$OUT/${arch}-${kext}.build.log" 2>&1; then
            echo "FAIL: [$arch] $kext build failed. Tail of log:"
            tail -n 60 "$OUT/${arch}-${kext}.build.log"
            exit 1
        fi
        if [ -d "$kobj/$kext.kext" ]; then
            cp -Rf "$kobj/$kext.kext" "$stage/$kext.kext"
        else
            cp -Rf "$kdir/$kext.kext" "$stage/$kext.kext"
        fi
        rm -rf "$kdir/$kext.kext" "$kdir/kmod_info.c" "$kdir"/*.o
    done

    echo "=== [$arch] Building P8-MEDIA-1-kernel-audio-probe (ccache) ==="
    "$CC_WRAP" -target "$triple" -isysroot "$sdk" -mmacos-version-min=10.15 \
        -std=c11 -O2 -Wall -Wextra \
        -I"$ROOT/Kernel/Extensions/IOAudioFamily" \
        "$ROOT/tools/tests/P8-MEDIA-1-kernel-audio-probe.c" \
        -lm -lSystem \
        -o "$stage/P8-MEDIA-1-kernel-audio-probe"

    verify_arch "$karch" \
        "$stage/IOAudioFamily.kext/Contents/MacOS/IOAudioFamily" \
        "$stage/IOVirtIOSound.kext/Contents/MacOS/IOVirtIOSound" \
        "$stage/EdenIntelHDA.kext/Contents/MacOS/EdenIntelHDA" \
        "$stage/P8-MEDIA-1-kernel-audio-probe"

    echo "=== [$arch] Promoting into $sr ==="
    [ "$arch" = "arm64" ] && acquire_lock
    mkdir -p "$sr/System/Library/Extensions" "$sr/usr/local/bin"
    for kext in IOAudioFamily IOVirtIOSound EdenIntelHDA; do
        rm -rf "$sr/System/Library/Extensions/$kext.kext"
        cp -Rf "$stage/$kext.kext" "$sr/System/Library/Extensions/$kext.kext"
    done
    cp -f "$stage/P8-MEDIA-1-kernel-audio-probe" "$sr/usr/local/bin/P8-MEDIA-1-kernel-audio-probe"
    chmod +x "$sr/usr/local/bin/P8-MEDIA-1-kernel-audio-probe"

    if [ "$arch" = "arm64" ]; then
        /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
            --kernel "$sr/System/Library/Kernels/kernel" \
            --kext-dir "$sr/System/Library/Extensions" \
            --manifest "$sr/System/Library/Kernels/kernelcache.manifest.json" \
            --out "$sr/System/Library/Kernels/kernelcache" > "$OUT/arm64-kcgen.log" 2>&1
        release_lock
    fi
}

run_qemu_gate() {
    local arch="$1" sr="$2" fw="$3" timeout_s="$4"
    local img="$OUT/eden-p8-media1-$arch.img"
    local ser="$OUT/$arch-serial.log"
    local err="$OUT/$arch-qemu.stderr"
    local mkarch="$arch"; [ "$arch" = "amd64" ] && mkarch="x86_64"

    local img_root="$sr"
    if [ "$arch" = "arm64" ]; then
        img_root="$OUT/root-arm64"; rm -rf "$img_root"
        cp -cR "$sr" "$img_root" 2>/dev/null || cp -a "$sr" "$img_root"
        rm -rf "$img_root/System/Library/Extensions/IO80211Family.kext"
        /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
            --kernel "$img_root/System/Library/Kernels/kernel" --kext-dir "$img_root/System/Library/Extensions" \
            --manifest "$img_root/System/Library/Kernels/kernelcache.manifest.json" \
            --out "$img_root/System/Library/Kernels/kernelcache" > "$OUT/arm64-stage-kcgen.log" 2>&1
    fi

    echo "=== [$arch] Building disk image ==="
    rm -f "$img" "$OUT/eden-p8-media1-$arch.esp.img" "$OUT/eden-p8-media1-$arch.hfs.img" "$ser" "$err"
    sh "$ROOT/tools/mkimage.sh" --arch "$mkarch" --format real --hfs-free-mb 64 \
        --root "$img_root" -o "$img" > "$OUT/$arch-mkimage.log" 2>&1

    if [ "$arch" = "arm64" ] && [ -f "$img" ]; then
        /usr/bin/python3 - "$img" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446); e1 = f.read(16); e2 = f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446); f.write(e2 + e1)
PY
    fi

    echo "=== [$arch] Booting cold QEMU with virtio-sound-pci + intel-hda + running probe ==="
    /usr/bin/python3 - "$arch" "$ser" "$err" "$timeout_s" "$fw" \
        "$OUT/eden-p8-media1-$arch.esp.img" "$OUT/eden-p8-media1-$arch.hfs.img" <<'PY'
import os, re, select, subprocess, sys, time
arch, ser_path, err_path, timeout_s, fw, esp, hfs = sys.argv[1:8]
deadline = time.time() + float(timeout_s)
if arch == "arm64":
    argv = ["qemu-system-aarch64", "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf",
            "-cpu", "host", "-m", "2G", "-smp", "2", "-bios", fw,
            "-drive", f"if=none,id=esp,format=raw,file={esp}", "-device", "virtio-blk-device,drive=esp",
            "-device", "ahci,id=ahci0", "-drive", f"if=none,id=root,format=raw,file={hfs}",
            "-device", "ide-hd,drive=root,bus=ahci0.0", "-device", "virtio-rng-device",
            "-audiodev", "none,id=aud0", "-device", "virtio-sound-pci,audiodev=aud0",
            "-audiodev", "none,id=aud1", "-device", "intel-hda", "-device", "hda-duplex,audiodev=aud1",
            "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot"]
else:
    argv = ["qemu-system-x86_64", "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
            "-device", "virtio-rng-pci",
            "-audiodev", "none,id=aud0", "-device", "virtio-sound-pci,audiodev=aud0",
            "-audiodev", "none,id=aud1", "-device", "intel-hda", "-device", "hda-duplex,audiodev=aud1",
            "-drive", f"file={esp},format=raw,file.locking=off",
            "-drive", f"file={hfs},format=raw,file.locking=off",
            "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
            "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio"]

ser_f, err_f = open(ser_path, "wb"), open(err_path, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(w=0.0):
    r, _, _ = select.select([proc.stdout], [], [], w)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c: ser_f.write(c); ser_f.flush(); buf.extend(c); return len(c)
        except BlockingIOError: pass
    return 0

def send(t):
    for ch in t:
        proc.stdin.write(ch.encode()); proc.stdin.flush(); pump(0.0); time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data): return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data:
            t_end = time.time() + 2.0
            while time.time() < t_end: pump(0.1)
            print(f"[{arch}] SERIAL-FAIL: kernel panic", flush=True); return -2
        if proc.poll() is not None:
            pump(0.0)
            return len(buf) if re.search(pat, bytes(buf[start:])) else -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0: print(f"[{arch}] SERIAL-FAIL: no login prompt ({pos})", flush=True); rc = 1
    else:
        time.sleep(0.5); send("root\n")
        t_end = min(deadline, time.time() + 30.0); logged = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail): logged = True; break
        if not logged:
            send("echo AUD-SH-$((6*7))\n")
            if wait_for(rb"AUD-SH-42", pos) < 0: rc = 1
    if rc == 0:
        time.sleep(0.5); c0 = len(buf)
        send("ls -la /dev/edenaudio*\n")
        send("/usr/local/bin/P8-MEDIA-1-kernel-audio-probe; echo PROBE-RC=$?\n")
        pos = wait_for(rb"PROBE-RC=[0-9]+", c0)
        if pos < 0 or b"P8-MEDIA-1-PROBE-PASS" not in bytes(buf[c0:]):
            print(f"[{arch}] SERIAL-FAIL: P8-MEDIA-1 probe failed (pos={pos})", flush=True); rc = 1
        else:
            print(f"[{arch}] SERIAL-OK: P8-MEDIA-1-PROBE-PASS", flush=True)
    if rc == 0:
        c1 = len(buf)
        send("if [ -x /usr/local/bin/HB-L6-audio-probe ]; then /usr/local/bin/HB-L6-audio-probe; echo HBL6-RC=$?; else echo HBL6-RC=SKIP; fi\n")
        pos = wait_for(rb"HBL6-RC=([0-9]+|SKIP)", c1)
        tail = bytes(buf[c1:])
        if pos < 0 or (b"HBL6-RC=SKIP" not in tail and b"HB-L6-AUDIO-PROBE-PASS" not in tail):
            print(f"[{arch}] SERIAL-FAIL: HB-L6 regression check failed (pos={pos})", flush=True); rc = 1
        else:
            print(f"[{arch}] SERIAL-OK: HB-L6 regression check passed", flush=True)
finally:
    try: proc.terminate(); proc.wait(timeout=5)
    except Exception:
        try: proc.kill()
        except Exception: pass
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
    local py_rc=$?

    local fails=0
    check_log() {
        local pat="$1" desc="$2"
        if grep -Eq "$pat" "$ser"; then
            echo "  [$arch] PASS: $desc"
        else
            echo "  [$arch] FAIL: $desc"
            fails=$((fails + 1))
        fi
    }
    check_absent() {
        local pat="$1" desc="$2"
        if grep -Eq "$pat" "$ser"; then
            echo "  [$arch] FAIL: $desc"
            fails=$((fails + 1))
        else
            echo "  [$arch] PASS: $desc"
        fi
    }

    echo "=== [$arch] Gate Assertions ==="
    check_log "IOVirtIOSound: ready" "R1: IOVirtIOSound driver initialized"
    check_log "EdenIntelHDA: ready" "R2: EdenIntelHDA driver initialized"
    check_log "/dev/edenaudio0" "R3: /dev/edenaudio0 registered"
    check_log "/dev/edenaudio1" "R4: /dev/edenaudio1 registered"
    check_log "P8-MEDIA-1-PROBE-PASS" "R5: P8-MEDIA-1-kernel-audio-probe passed"
    check_absent "panic\(|Kernel Panic|Corpse" "R6: 0 panics / 0 corpses"
    if [ "$py_rc" -ne 0 ]; then
        echo "  [$arch] FAIL: QEMU harness returned $py_rc"
        fails=$((fails + 1))
    fi
    echo "=== [$arch] FAILS=$fails ==="
    return "$fails"
}

TOTAL_FAILS=0

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    build_and_promote arm64 arm64 arm64-apple-darwin19 \
        "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
        "$BUILD_ROOT/sysroot-arm64" "$BUILD_ROOT/out/arm64-obj"
    if ! run_qemu_gate arm64 "$BUILD_ROOT/sysroot-arm64" \
        "/opt/homebrew/share/qemu/edk2-aarch64-code.fd" 180; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
fi

if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    build_and_promote amd64 x86_64 x86_64-apple-darwin19 \
        "$ROOT/out/amd64-sdk" \
        "$BUILD_ROOT/sysroot-amd64" "$BUILD_ROOT/out/amd64-obj"
    if ! run_qemu_gate amd64 "$BUILD_ROOT/sysroot-amd64" \
        "/opt/homebrew/share/qemu/edk2-x86_64-code.fd" 300; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
fi

echo "========================================"
echo "P8-MEDIA-1-KERNEL-AUDIO-GATE TOTAL_FAILS=$TOTAL_FAILS"
echo "========================================"
exit "$TOTAL_FAILS"
