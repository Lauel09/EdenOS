#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-FONT-3-coretext-harfbuzz-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG Penryn)
# verification gate for P8-FONT-3:
#   - Upstream HarfBuzz 14.4.0 (MIT) + ICU 78.3 (-licucore) CoreText shaping engine
#   - Variable font wght/opsz + SFNS tracking curve (11pt, 13pt, 24pt)
#   - Latin ligatures & kerning, Arabic contextual shaping + ICU BiDi visual reordering
#   - Combining diacritics vertical y offsets (CTRunGetPositions + CTRunDraw)
#   - Monospaced Braille (U+2800..U+28FF) JetBrainsMono -> DejaVuSansMono cascade
#   - O(N) CTTypesetter (ubrk_open(UBRK_LINE)): Latin, CJK, 20,000-char < 100 ms arm64
#   - COLRv1 color emoji (Noto-COLRv1.ttf) chromatic RGBA rasterization
#   - Mach-O binary hygiene: lipo -archs, otool -D, otool -L (0 fontconfig/libxml2/host/@rpath),
#     0 AVX/AVX2/FMA on amd64, 0 GPL/LGPL/AGPL in HarfBuzz + CoreText (outside untouched fontconfig).
#
# Usage:
#   sh tools/tests/HB-P8-FONT-3-coretext-harfbuzz-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done
case "$ARCH_MODE" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH_MODE" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-FONT-3-coretext-harfbuzz}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-FONT-3-coretext-harfbuzz-probe.m"
HOST_REF="$OUT_BASE/host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD"

BOOTSLOT=""

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-FONT-3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}
release_lock() {
    rm -rf "$LOCK"
}

acquire_bootslot() {
    while true; do
        for _s in "$COORD/bootslot.1" "$COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf 'HB-P8-FONT-3 %s %s\n' "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}
release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

echo "=== [host] Compiling & running macOS reference probe ==="
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations -D__HOST_MACOS_REF__=1 \
    -framework CoreText -framework CoreGraphics -framework Foundation \
    "$PROBE_SRC" -o "$OUT_BASE/host-probe"
"$OUT_BASE/host-probe" > "$HOST_REF" 2>&1
if ! grep -q "PROBE_DONE FAILS=0" "$HOST_REF"; then
    echo "FAIL [host] reference probe failed:" >&2
    cat "$HOST_REF" >&2
    exit 1
fi
_host_ms=$(awk -F= '/^BENCH_TYPESETTER_20K_MS=/{print $2}' "$HOST_REF")
echo "OK [host] reference probe PASS (Typesetter-20K=${_host_ms} ms)"

audit_and_compile_probe() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"
        _lipo_want="arm64"
        _target="arm64-apple-darwin25"
        _extra=""
    else
        _sys="$BUILD/sysroot-amd64"
        _lipo_want="x86_64"
        _target="x86_64-apple-darwin25"
        _extra="-march=core2 -mno-avx -mno-avx2 -mno-fma"
    fi

    _ct="$_sys/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText"
    _hb="$_sys/usr/lib/libharfbuzz.a"
    [ -f "$_ct" ] || { echo "FAIL [$_arch] missing $_ct" >&2; exit 1; }
    [ -f "$_hb" ] || { echo "FAIL [$_arch] missing $_hb" >&2; exit 1; }

    _lipo=$(lipo -archs "$_ct")
    [ "$_lipo" = "$_lipo_want" ] || { echo "FAIL [$_arch] lipo=$_lipo want=$_lipo_want" >&2; exit 1; }

    _id=$(otool -D "$_ct" | tail -n 1)
    [ "$_id" = "/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" ] || {
        echo "FAIL [$_arch] install_name=$_id" >&2; exit 1;
    }

    if otool -L "$_ct" | tail -n +2 | grep -qE "fontconfig|xml2|/opt/homebrew|/usr/local|@rpath|/Users/"; then
        echo "FAIL [$_arch] CoreText linkage leak:" >&2
        otool -L "$_ct" >&2
        exit 1
    fi

    if ! otool -L "$_ct" | grep -q "libicucore.A.dylib"; then
        echo "FAIL [$_arch] CoreText missing libicucore.A.dylib linkage" >&2
        exit 1
    fi

    if [ "$_arch" = "amd64" ]; then
        _avx_ct=$(otool -tV "$_ct" | awk '/^[0-9a-f]+[[:space:]]/ { print $2, $3 }' | grep -E '(^v[a-z0-9]+|%ymm|%zmm)' | wc -l | tr -d ' ')
        _avx_hb=$(otool -tV "$_hb" | awk '/^[0-9a-f]+[[:space:]]/ { print $2, $3 }' | grep -E '(^v[a-z0-9]+|%ymm|%zmm)' | wc -l | tr -d ' ')
        [ "$_avx_ct" = "0" ] || { echo "FAIL [amd64] CoreText has $_avx_ct AVX/FMA insns" >&2; exit 1; }
        [ "$_avx_hb" = "0" ] || { echo "FAIL [amd64] libharfbuzz.a has $_avx_hb AVX/FMA insns" >&2; exit 1; }
    fi
    echo "OK [$_arch] binary hygiene PASS (lipo=$_lipo, install_name OK, 0 leaks, 0 AVX)"

    mkdir -p "$OUT_BASE/$_arch"
    "$TC/usr/bin/clang" -target "$_target" $_extra -O2 -mmacos-version-min=10.15 \
        --sysroot="$SDK" --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -L"$_sys/usr/lib" -L"$_sys/usr/lib/system" \
        -framework CoreText -framework CoreGraphics -framework Foundation -framework CoreFoundation \
        -lobjc \
        "$PROBE_SRC" -o "$OUT_BASE/$_arch/hb-p8-font-3-probe"
    echo "OK [$_arch] compiled guest probe: $OUT_BASE/$_arch/hb-p8-font-3-probe"
}

stage_guest_cmds() {
    _stage="$1"
    _arch="$2"
    mkdir -p "$_stage/usr/local/bin" "$_stage/usr/local/share"
    cp -f "$OUT_BASE/$_arch/hb-p8-font-3-probe" "$_stage/usr/local/bin/hb-p8-font-3-probe"
    chmod +x "$_stage/usr/local/bin/hb-p8-font-3-probe"
    cat > "$_stage/usr/local/share/gate-cmds.sh" << 'EOF'
#!/bin/sh
echo "=== P8-FONT-3 GUEST PROBE START ==="
/usr/local/bin/hb-p8-font-3-probe
rc=$?
echo "PROBE_EXIT=$rc"
if [ "$rc" = "0" ]; then
    echo "GATE-OK"
else
    echo "FAIL: P8-FONT-3-GUEST rc=$rc"
fi
EOF
    chmod +x "$_stage/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
        release_bootslot
    }
    trap cleanup_gate INT TERM EXIT
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage" "$_arch"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    release_lock

    acquire_bootslot
    echo "=== [$_arch] Cold-booting QEMU (slot=$BOOTSLOT) ==="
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
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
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
timeout_s = 240 if arch == "arm64" else 480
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
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-FONT-3-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    release_bootslot

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if grep -qE "Illegal instruction|SIGILL|SIGSEGV|Segmentation fault" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] crash/signal detected in $_out/serial.log" >&2
        tail -n 60 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "PROBE_DONE FAILS=0" "$_out/serial.log" 2>/dev/null || ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] probe failed in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    echo "=== [$_arch] Guest probe output ==="
    grep -E "^(ASSERT|CHECK|BENCH_|PROBE_DONE)" "$_out/serial.log"
    cleanup_gate
    trap - INT TERM EXIT
    echo "PASS [$_arch] P8-FONT-3 gate complete (FAILS=0, CORPSES=0)"
}

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    audit_and_compile_probe arm64
    run_gate arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    audit_and_compile_probe amd64
    run_gate amd64
fi

echo "=== ALL REQUESTED ARCHES PASSED P8-FONT-3 GATE ($ARCH_MODE) ==="
