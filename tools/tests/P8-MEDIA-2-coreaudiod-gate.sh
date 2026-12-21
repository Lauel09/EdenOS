#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# P8-MEDIA-2-coreaudiod-gate.sh -- Host macOS baseline + Static ABI/Hygiene +
# Dual-arch (arm64 HVF + amd64 TCG) cold QEMU gate for coreaudiod, CoreAudio.framework,
# and upstream speexdsp 1.2.1.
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
EDEN_CC="$TC/usr/bin/clang"
OUT="$ROOT/out/p8-media-2"
mkdir -p "$OUT"
export PATH="/opt/homebrew/bin:$PATH"

acquire_lock() {
    while ! mkdir "$LOCK" 2>/dev/null; do sleep 1; done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT
}
release_lock() { rmdir "$LOCK" 2>/dev/null || true; trap - EXIT; }

TOTAL_FAILS=0

# ============================================================================
# 1. Host macOS Baseline
# ============================================================================
echo "=== [HOST] Building & running CoreAudio probe on real macOS host ==="
HOST_SDK="$(xcrun --show-sdk-path)"
clang -isysroot "$HOST_SDK" -std=c11 -O2 -Wall -Wextra -Wno-four-char-constants \
    "$ROOT/tools/tests/P8-MEDIA-2-coreaudiod-probe.c" \
    -framework CoreAudio -framework CoreFoundation -lm -lpthread \
    -o "$OUT/P8-MEDIA-2-host-probe"
if ! "$OUT/P8-MEDIA-2-host-probe" --host | tee "$OUT/host-probe.log"; then
    echo "FAIL: [HOST] baseline failed"
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

# Generate RT-safety interposer source in $OUT (tests 0 malloc/free/pthread_mutex_lock on RT thread)
cat > "$OUT/ca_rt_audit.c" <<'EOF'
/* SPDX-License-Identifier: MPL-2.0 */
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>

static _Atomic uintptr_t g_rt_tid    = 0;
static _Atomic int       g_rt_active = 0;
static _Atomic uint64_t  g_malloc_n  = 0;
static _Atomic uint64_t  g_free_n    = 0;
static _Atomic uint64_t  g_mutex_n   = 0;

__attribute__((visibility("default")))
void ca_rt_audit_set(pthread_t tid, int active) {
    atomic_store_explicit(&g_rt_tid, (uintptr_t)tid, memory_order_release);
    atomic_store_explicit(&g_rt_active, active, memory_order_release);
}

__attribute__((visibility("default")))
void ca_rt_audit_get(uint64_t *om, uint64_t *of, uint64_t *ol) {
    if (om) *om = atomic_load_explicit(&g_malloc_n, memory_order_acquire);
    if (of) *of = atomic_load_explicit(&g_free_n, memory_order_acquire);
    if (ol) *ol = atomic_load_explicit(&g_mutex_n, memory_order_acquire);
}

static inline int is_audited_rt(void) {
    return atomic_load_explicit(&g_rt_active, memory_order_acquire) &&
           (uintptr_t)pthread_self() == atomic_load_explicit(&g_rt_tid, memory_order_relaxed);
}

static void *audit_malloc(size_t sz) {
    if (is_audited_rt()) atomic_fetch_add_explicit(&g_malloc_n, 1ULL, memory_order_relaxed);
    return malloc(sz);
}
static void audit_free(void *p) {
    if (is_audited_rt()) atomic_fetch_add_explicit(&g_free_n, 1ULL, memory_order_relaxed);
    free(p);
}
static int audit_pthread_mutex_lock(pthread_mutex_t *m) {
    if (is_audited_rt()) atomic_fetch_add_explicit(&g_mutex_n, 1ULL, memory_order_relaxed);
    return pthread_mutex_lock(m);
}

typedef struct { const void *replacement; const void *replacee; } interpose_t;
__attribute__((used, section("__DATA,__interpose")))
static const interpose_t g_interposers[] = {
    { (const void *)audit_malloc,             (const void *)malloc },
    { (const void *)audit_free,               (const void *)free },
    { (const void *)audit_pthread_mutex_lock, (const void *)pthread_mutex_lock },
};
EOF

check_hygiene() {
    local arch="$1" karch="$2" sr="$3"
    local fails=0
    local bins=(
        "$sr/usr/lib/libspeexdsp.1.dylib"
        "$sr/usr/sbin/coreaudiod"
        "$sr/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio"
    )
    echo "=== [$arch] Static ABI & Binary Hygiene ==="
    for b in "${bins[@]}"; do
        local la
        la="$(lipo -archs "$b" 2>&1 || true)"
        echo "  lipo -archs $(basename "$b"): $la"
        if ! echo "$la" | grep -qw "$karch"; then
            echo "  FAIL: arch mismatch in $b (want $karch, got $la)"
            fails=$((fails + 1))
        fi
        local ol
        ol="$(otool -L "$b" 2>&1 | tail -n +2 || true)"
        if echo "$ol" | grep -Eq "/opt/homebrew|/usr/local|/Users/"; then
            echo "  FAIL: host path leak in $b:"
            echo "$ol"
            fails=$((fails + 1))
        fi
    done
    local ca_id
    ca_id="$(otool -D "$sr/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio" | tail -n 1)"
    echo "  CoreAudio otool -D: $ca_id"
    if [ "$ca_id" != "/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio" ]; then
        echo "  FAIL: bad CoreAudio install_name: $ca_id"
        fails=$((fails + 1))
    fi
    if [ ! -f "$sr/System/Library/LaunchDaemons/com.apple.audio.coreaudiod.plist" ]; then
        echo "  FAIL: missing com.apple.audio.coreaudiod.plist"
        fails=$((fails + 1))
    fi
    return "$fails"
}

build_and_stage() {
    local arch="$1" karch="$2" triple="$3" aflags="$4" sdk="$5" sr="$6"
    echo "=== [$arch] Building speexdsp + coreaudiod + CoreAudio.framework + probe ==="
    make -C "$ROOT/contrib/speexdsp" ARCH="$arch" CC="$EDEN_CC" install > "$OUT/$arch-speexdsp.log" 2>&1
    make -C "$ROOT/Services/coreaudiod" ARCH="$arch" EDEN_CC="$EDEN_CC" install > "$OUT/$arch-coreaudiod.log" 2>&1

    # Build & stage CoreAudio.framework
    local obj="$BUILD_ROOT/obj/CoreAudio-$arch"
    local fw="$obj/CoreAudio.framework"
    rm -rf "$obj"
    mkdir -p "$fw/Versions/A/Headers" "$fw/Versions/A/Resources"
    "$EDEN_CC" -target "$triple" $aflags -isysroot "$sdk" -mmacos-version-min=10.15 \
        -std=c11 -O2 -fPIC -fblocks -Wall -Wextra -Wno-four-char-constants \
        -I"$ROOT/Frameworks/CoreAudio" -I"$ROOT/Services/coreaudiod" \
        -dynamiclib \
        "$ROOT/Frameworks/CoreAudio/AudioHardware.c" \
        "$ROOT/Frameworks/CoreAudio/HALEngine.c" \
        -F"$sr/System/Library/Frameworks" -framework CoreFoundation -lm -lpthread -lSystem \
        -Wl,-install_name,/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio \
        -Wl,-current_version,5.0 -Wl,-compatibility_version,1.0 \
        -o "$fw/Versions/A/CoreAudio"
    cp -f "$ROOT/Frameworks/CoreAudio/CoreAudio.h" "$ROOT/Frameworks/CoreAudio/AudioHardware.h" "$fw/Versions/A/Headers/"
    cp -f "$ROOT/Frameworks/CoreAudio/Info.plist" "$fw/Versions/A/Resources/"
    ln -sfn A "$fw/Versions/Current"
    ln -sfn Versions/Current/CoreAudio "$fw/CoreAudio"
    ln -sfn Versions/Current/Headers "$fw/Headers"
    ln -sfn Versions/Current/Resources "$fw/Resources"

    [ "$arch" = "arm64" ] && acquire_lock
    for dest in "$sr/System/Library/Frameworks" "$sdk/System/Library/Frameworks"; do
        mkdir -p "$dest"
        rm -rf "$dest/CoreAudio.framework"
        cp -Rf "$fw" "$dest/CoreAudio.framework"
    done

    # Build probe & RT-audit interposer dylib
    mkdir -p "$sr/usr/local/bin" "$sr/usr/local/lib"
    "$EDEN_CC" -target "$triple" $aflags -isysroot "$sdk" -mmacos-version-min=10.15 \
        -std=c11 -O2 -Wall -Wextra -Wno-four-char-constants -DEDEN_GUEST_PROBE=1 \
        -I"$ROOT/Services/coreaudiod" \
        "$ROOT/tools/tests/P8-MEDIA-2-coreaudiod-probe.c" \
        -F"$sr/System/Library/Frameworks" -framework CoreAudio -framework CoreFoundation \
        -lm -lpthread -lSystem \
        -o "$sr/usr/local/bin/P8-MEDIA-2-coreaudiod-probe"
    chmod 0755 "$sr/usr/local/bin/P8-MEDIA-2-coreaudiod-probe"

    "$EDEN_CC" -target "$triple" $aflags -isysroot "$sdk" -mmacos-version-min=10.15 \
        -std=c11 -O2 -dynamiclib \
        "$OUT/ca_rt_audit.c" -lpthread -lSystem \
        -Wl,-install_name,/usr/local/lib/libca_rt_audit.dylib \
        -o "$sr/usr/local/lib/libca_rt_audit.dylib"
    [ "$arch" = "arm64" ] && release_lock

    check_hygiene "$arch" "$karch" "$sr"
}

run_qemu_gate() {
    local arch="$1" sr="$2" fw="$3" timeout_s="$4"
    local img="$OUT/eden-p8-media2-$arch.img"
    local ser="$OUT/$arch-serial.log"
    local err="$OUT/$arch-qemu.stderr"
    local mkarch="$arch"; [ "$arch" = "amd64" ] && mkarch="x86_64"

    local img_root="$sr"
    if [ "$arch" = "arm64" ]; then
        img_root="$OUT/root-arm64"; rm -rf "$img_root"
        acquire_lock
        cp -cR "$sr" "$img_root" 2>/dev/null || cp -a "$sr" "$img_root"
        release_lock
        rm -rf "$img_root/System/Library/Extensions/IO80211Family.kext"
        /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
            --kernel "$img_root/System/Library/Kernels/kernel" --kext-dir "$img_root/System/Library/Extensions" \
            --manifest "$img_root/System/Library/Kernels/kernelcache.manifest.json" \
            --out "$img_root/System/Library/Kernels/kernelcache" > "$OUT/arm64-stage-kcgen.log" 2>&1
    fi

    echo "=== [$arch] Building disk image ==="
    rm -f "$img" "$OUT/eden-p8-media2-$arch.esp.img" "$OUT/eden-p8-media2-$arch.hfs.img" "$ser" "$err"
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

    echo "=== [$arch] Booting cold QEMU with coreaudiod LaunchDaemon + running probe ==="
    /usr/bin/python3 - "$arch" "$ser" "$err" "$timeout_s" "$fw" \
        "$OUT/eden-p8-media2-$arch.esp.img" "$OUT/eden-p8-media2-$arch.hfs.img" <<'PY'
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
        send("/usr/local/bin/P8-MEDIA-2-coreaudiod-probe; echo PROBE-RC=$?\n")
        pos = wait_for(rb"PROBE-RC=[0-9]+", c0)
        if pos < 0 or b"P8-MEDIA-2-PROBE-PASS" not in bytes(buf[c0:]):
            print(f"[{arch}] SERIAL-FAIL: P8-MEDIA-2 probe failed (pos={pos})", flush=True); rc = 1
        else:
            print(f"[{arch}] SERIAL-OK: P8-MEDIA-2-PROBE-PASS", flush=True)
    if rc == 0:
        c1 = len(buf)
        send("DYLD_INSERT_LIBRARIES=/usr/local/lib/libca_rt_audit.dylib /usr/local/bin/P8-MEDIA-2-coreaudiod-probe --worker 440 48000 350 --rt-audit; echo AUDIT-RC=$?\n")
        pos = wait_for(rb"AUDIT-RC=[0-9]+", c1)
        tail = bytes(buf[c1:])
        if pos < 0 or b"AUDIT-RC=0" not in tail or b"malloc=0 free=0 pthread_mutex_lock=0" not in tail:
            print(f"[{arch}] SERIAL-FAIL: RT-audit failed (pos={pos})", flush=True); rc = 1
        else:
            print(f"[{arch}] SERIAL-OK: RT-AUDIT 0 malloc / 0 free / 0 pthread_mutex_lock", flush=True)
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
    check_log "coreaudiod: ready" "G1: coreaudiod LaunchDaemon checked in"
    check_log "P8-MEDIA-2-PROBE-PASS" "G2: 3-client mix + SRC + PLL + listeners passed"
    check_log "RT-AUDIT: .*malloc=0 free=0 pthread_mutex_lock=0" "G3: RT-safety audit (0 alloc / 0 mutex)"
    check_absent "panic\(|Kernel Panic|Corpse" "G4: 0 panics / 0 corpses"
    if [ "$py_rc" -ne 0 ]; then
        echo "  [$arch] FAIL: QEMU harness returned $py_rc"
        fails=$((fails + 1))
    fi
    echo "=== [$arch] FAILS=$fails ==="
    return "$fails"
}

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    if ! build_and_stage arm64 arm64 arm64-apple-darwin19 "-arch arm64" \
        "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
        "$BUILD_ROOT/sysroot-arm64"; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    elif ! run_qemu_gate arm64 "$BUILD_ROOT/sysroot-arm64" \
        "/opt/homebrew/share/qemu/edk2-aarch64-code.fd" 180; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
fi

if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    if ! build_and_stage amd64 x86_64 x86_64-apple-darwin19 "-arch x86_64 -msse2 -mno-avx -mno-avx2" \
        "$ROOT/out/amd64-sdk" \
        "$BUILD_ROOT/sysroot-amd64"; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    elif ! run_qemu_gate amd64 "$BUILD_ROOT/sysroot-amd64" \
        "/opt/homebrew/share/qemu/edk2-x86_64-code.fd" 300; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
fi

echo "========================================"
echo "P8-MEDIA-2-COREAUDIOD-GATE TOTAL_FAILS=$TOTAL_FAILS"
echo "========================================"
exit "$TOTAL_FAILS"
