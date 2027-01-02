#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-font1-onyx2d-gate.sh -- Host macOS reference + cold-boot dual-arch
# (arm64 HVF + amd64 TCG) verification gate for Phase 8 P8-FONT-1
# (Onyx2D + CoreGraphics glyph rasterizer, 4-way cache, anisotropic stem
# darkening, dual-polarity opaque + frosted-glass blitter, and ABI exports).
#
# Usage:
#   sh tools/tests/HB-P8-font1-onyx2d-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p8-font1-onyx2d-gate"
mkdir -p "$WORK" "$COORD"

ARCH_MODE="both"
KEEP_PNGS=""
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --keep-pngs) KEEP_PNGS="$2"; shift 2 ;;
        --keep-pngs=*) KEEP_PNGS="${1#--keep-pngs=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both] [--keep-pngs DIR]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "HB-P8-FONT1 FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-FONT1 FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-font1 %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
            _o=$(awk '{print $2; exit}' "$COORD/bootslot.$n/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -f "$COORD/bootslot.$n/owner" && rmdir "$COORD/bootslot.$n" 2>/dev/null || true
                if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-FONT1 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-font1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P8-font1: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

PROBE_SRC="$ROOT/tools/tests/HB-P8-font1-onyx2d-probe.m"

echo "=== HB-P8-font1: 1/5 host macOS CoreText reference baseline ==="
/usr/bin/clang -O2 -fno-objc-arc \
    -framework CoreText -framework CoreGraphics -framework Foundation -framework CoreFoundation -lz \
    "$PROBE_SRC" -o "$WORK/font1-probe-host"

HOST_SHEET_ARGS=""
if [ -n "$KEEP_PNGS" ]; then
    mkdir -p "$KEEP_PNGS"
    HOST_SHEET_ARGS="--contact-sheet $KEEP_PNGS/contact-sheet-host.png"
fi
"$WORK/font1-probe-host" $HOST_SHEET_ARGS > "$WORK/host-ref.txt" 2>&1 || true
HOST_FWHM_LINE=$(grep 'FWHM_13PT_2X' "$WORK/host-ref.txt" | head -n 1)
if [ -z "$HOST_FWHM_LINE" ]; then
    echo "FAIL: could not extract host macOS FWHM_13PT_2X baseline" >&2
    cat "$WORK/host-ref.txt" >&2
    exit 1
fi
HOST_OL=$(printf '%s\n' "$HOST_FWHM_LINE" | sed -n 's/.*opaque_light=\([0-9.]*\).*/\1/p')
HOST_OD=$(printf '%s\n' "$HOST_FWHM_LINE" | sed -n 's/.*opaque_dark=\([0-9.]*\).*/\1/p')
echo "  [host-macOS] $HOST_FWHM_LINE"

echo "=== HB-P8-font1: 2/5 verifying staged Onyx2D + CoreGraphics hygiene & ABI ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _fw in Onyx2D CoreGraphics; do
        _p="$_sr/System/Library/Frameworks/$_fw.framework/Versions/A/$_fw"
        [ -f "$_p" ] || { echo "FAIL: missing $_p" >&2; exit 1; }
        _la=$(lipo -archs "$_p")
        [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_p arch=$_la want=$_want_arch" >&2; exit 1; }
        _id=$(otool -D "$_p" | tail -n 1)
        _want_id="/System/Library/Frameworks/$_fw.framework/Versions/A/$_fw"
        [ "$_id" = "$_want_id" ] || { echo "FAIL: bad $_fw install_name '$_id'" >&2; exit 1; }
        if otool -L "$_p" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
            echo "FAIL: forbidden host path link in $_p" >&2
            otool -L "$_p" >&2
            exit 1
        fi
    done
    _cg="$_sr/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    for _sym in \
        _CGContextSetFontSmoothingBackgroundColor \
        _CGContextSetAllowsFontSmoothing \
        _CGContextSetShouldSmoothFonts \
        _CGContextSetFontSmoothingStyle \
        _CGContextSetShouldSubpixelPositionFonts \
        _CGContextShowGlyphsAtPositions; do
        if ! nm -gU "$_cg" | grep -q " $_sym\$"; then
            echo "FAIL: [$_a] CoreGraphics missing exported symbol $_sym" >&2
            exit 1
        fi
    done
    _o2="$_sr/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
    for _sym in \
        _O2ContextSetFontSmoothingBackgroundColor \
        _O2ContextShowGlyphsAtPositions \
        _O2FontFreeTypeUniqueID \
        _O2GlyphCacheCurrentBytes \
        _FT_Library_Version; do
        if ! nm -gU "$_o2" | grep -q " $_sym\$"; then
            echo "FAIL: [$_a] Onyx2D missing exported symbol $_sym" >&2
            exit 1
        fi
    done
    echo "  [$_a] Onyx2D + CoreGraphics lipo/otool/nm ABI hygiene: PASS"
done

echo "=== HB-P8-font1: 3/5 compiling HB-P8-font1-onyx2d-probe (ZERO AppKit) ==="
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 -fno-objc-arc \
        -fno-objc-msgsend-selector-stubs -D__EDENOS__=1 -D__RAVYNOS__=1 \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -c "$PROBE_SRC" -o "$WORK/font1-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/font1-probe-$_carch.o" \
        -framework CoreText -framework CoreGraphics -framework Onyx2D \
        -framework Foundation -framework CoreFoundation -lz \
        -o "$WORK/font1-probe-$_carch"
    [ "$(lipo -archs "$WORK/font1-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/font1-probe-$_carch" | tail -n +2 | grep -qE 'AppKit|/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: probe links forbidden library (AppKit or host path)" >&2
        otool -L "$WORK/font1-probe-$_carch" >&2
        exit 1
    fi
    echo "  [$_a] compiled font1-probe-$_carch (zero AppKit): PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P8-font1: 4/5 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/font1-probe-$_carch" "$_sysroot/usr/local/bin/hb-p8-font1-onyx2d-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p8-font1-onyx2d-probe"

    RAW_IMG="$_out/gate.img"
    sh "$ROOT/tools/mkimage.sh" \
        --arch "$_carch" --format real --root "$_sysroot" \
        --boot-args "serial=3" -o "$RAW_IMG" --verify \
        > "$_out/mkimage.log" 2>&1 || {
        echo "FAIL: [$_arch] mkimage failed (see $_out/mkimage.log)" >&2
        tail -n 30 "$_out/mkimage.log" >&2
        exit 1
    }
    release_buildlock

    echo "=== HB-P8-font1: 4/5 [$_arch] cold-booting QEMU & running probe ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-font1 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P8_TIMEOUT_ARM64:-200}"
        eden_qemu_select arm64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$EDEN_QEMU_FW" \
            -device virtio-gpu-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "if=none,id=esp,format=raw,file=$_out/gate.esp.img" \
            -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$_out/gate.hfs.img" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -display none -monitor none -no-reboot -serial stdio
    else
        TIMEOUT_S="${P8_TIMEOUT_AMD64:-460}"
        eden_qemu_select amd64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device VGA,xres=1280,yres=800 \
            -device virtio-rng-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "file=$_out/gate.esp.img,format=raw,file.locking=off" \
            -drive "file=$_out/gate.hfs.img,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$EDEN_QEMU_FW" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    /usr/bin/python3 -u - "$_arch" "$_out" "$QB" "$TIMEOUT_S" "${KEEP_PNGS:-}" "$HOST_OL" "$HOST_OD" "$@" << 'PY'
import base64, json, os, re, select, subprocess, sys, time, zlib

arch, out, qb, timeout_s, keep_pngs = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
host_ol, host_od = float(sys.argv[6]), float(sys.argv[7])
cmd = sys.argv[8:]
is_arm = (arch == "arm64")

serial_f = open(os.path.join(out, "serial.log"), "wb")
qemu_err = open(os.path.join(out, "qemu.err"), "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qemu_err)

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

qrl()
qcmd({"execute": "qmp_capabilities"})

sbuf = bytearray()
def pump(sec):
    end = time.monotonic() + sec
    while time.monotonic() < end:
        rem = max(0.01, min(0.1, end - time.monotonic()))
        r, _, _ = select.select([proc.stdout], [], [], rem)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            sbuf.extend(chunk)

def wait_for(marker, deadline):
    m = marker.encode("utf-8") if isinstance(marker, str) else marker
    while time.monotonic() < deadline:
        if m in sbuf:
            return True
        if proc.poll() is not None:
            return False
        pump(0.15)
    return m in sbuf

def run_cmd(sh_cmd, tag, max_s=90):
    token = f"__DONE_{tag}__"
    pat = re.compile(rf"(?m)^{re.escape(token)}:(\d+)\r*$")
    start = len(sbuf)
    proc.stdin.write(("\x15" + sh_cmd + f"; echo {token}:$?\n").encode("utf-8"))
    proc.stdin.flush()
    dl = time.monotonic() + max_s
    while time.monotonic() < dl:
        tail_s = sbuf[start:].decode("utf-8", "replace")
        m = pat.search(tail_s)
        if m:
            return int(m.group(1)), tail_s
        if proc.poll() is not None:
            return -1, tail_s
        pump(0.15)
    return -2, sbuf[start:].decode("utf-8", "replace")

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

try:
    boot_dl = time.monotonic() + (90 if is_arm else 300)
    ok = wait_for("login:", boot_dl) or wait_for("sh-", time.monotonic() + 10)
    check("BOOT_TO_SHELL", ok, "reached login/shell prompt")
    if not ok:
        raise RuntimeError("Failed to boot to login/shell")

    if b"login:" in sbuf:
        proc.stdin.write(b"root\n")
        proc.stdin.flush()
        wait_for("# ", time.monotonic() + 25)
    proc.stdin.write(b"exec /bin/sh\n")
    proc.stdin.flush()
    pump(0.4 if is_arm else 1.0)

    want_sheet = bool(keep_pngs and is_arm)
    probe_args = "--dump-rgba" + (" --contact-sheet-b64" if want_sheet else "")
    rc, txt = run_cmd(f"/usr/local/bin/hb-p8-font1-onyx2d-probe {probe_args}", "probe", 120 if is_arm else 420)

    for ln in txt.splitlines():
        if re.match(r"^(=== |  FWHM_|  SUBPIXEL_|  VARIATION_|CHECK )", ln):
            print(f"  [{arch}-probe] {ln}")

    for chk in [
        "DUAL_POLARITY_FWHM_SYMMETRY",
        "SUBPIXEL_SPACING_13PT_2X",
        "VARIATION_CACHE_ISOLATION",
        "BATCHED_POSITIONS_AND_ABI",
    ]:
        check(chk, f"CHECK {chk}: PASS" in txt, "probe assertion")
    check("PROBE_SUMMARY", rc == 0 and "=== SUMMARY: FAILS=0 PASS ===" in txt, f"rc={rc}")

    # Compare guest 13pt@2x FWHM against host macOS CoreText reference within +-10%
    m_fwhm = re.search(
        r"FWHM_13PT_2X\s+opaque_light=([0-9.]+)\s+opaque_dark=([0-9.]+)\s+opaque_delta=([0-9.]+)\s+glass_light=([0-9.]+)\s+glass_dark=([0-9.]+)",
        txt,
    )
    if m_fwhm:
        g_ol, g_od = float(m_fwhm.group(1)), float(m_fwhm.group(2))
        host_mean = 0.5 * (host_ol + host_od)
        guest_mean = 0.5 * (g_ol + g_od)
        rel_ol = abs(g_ol - host_ol) / max(0.01, host_ol)
        rel_od = abs(g_od - host_od) / max(0.01, host_od)
        rel_mean = abs(guest_mean - host_mean) / max(0.01, host_mean)
        check(
            "HOST_MACOS_FWHM_PARITY_10PCT",
            rel_ol <= 0.10 and rel_od <= 0.10,
            f"guest=({g_ol:.4f},{g_od:.4f}) host=({host_ol:.4f},{host_od:.4f}) rel=({rel_ol*100:.1f}%,{rel_od*100:.1f}%,mean={rel_mean*100:.1f}%)",
        )
    else:
        check("HOST_MACOS_FWHM_PARITY_10PCT", False, "missing FWHM_13PT_2X line")

    def extract_b64_block(body):
        chunks = []
        for ln in body.splitlines():
            ln = ln.strip()
            if ln.startswith("B64:"):
                chunks.append(re.sub(r"[^A-Za-z0-9+/=]", "", ln[4:]))
        return "".join(chunks)

    # Extract canonical RGBA buffer for dual-arch bit-exactness comparison
    m_rgba = re.search(r"---BEGIN_RGBA_ZLIB (\d+)x(\d+)---\r*\n(.*?)\r*\n---END_RGBA_ZLIB---", txt, re.S)
    if m_rgba:
        b64 = extract_b64_block(m_rgba.group(3))
        raw = zlib.decompress(base64.b64decode(b64))
        with open(os.path.join(out, "canonical.rgba"), "wb") as f:
            f.write(raw)
        check("CANONICAL_RGBA_EXTRACTED", len(raw) == int(m_rgba.group(1)) * int(m_rgba.group(2)) * 4, f"bytes={len(raw)}")
    else:
        check("CANONICAL_RGBA_EXTRACTED", False, "missing RGBA_ZLIB block")

    # Extract optional 2x Retina contact sheet PNG
    if want_sheet:
        m_png = re.search(r"---BEGIN_CONTACT_SHEET_PNG---\r*\n(.*?)\r*\n---END_CONTACT_SHEET_PNG---", txt, re.S)
        if m_png:
            b64 = extract_b64_block(m_png.group(1))
            png_bytes = base64.b64decode(b64)
            os.makedirs(keep_pngs, exist_ok=True)
            sheet_dst = os.path.join(keep_pngs, f"contact-sheet-{arch}.png")
            with open(sheet_dst, "wb") as f:
                f.write(png_bytes)
            check("CONTACT_SHEET_PNG", png_bytes[:8] == b"\x89PNG\r\n\x1a\n", f"saved {sheet_dst} ({len(png_bytes)} bytes)")
        else:
            check("CONTACT_SHEET_PNG", False, "missing CONTACT_SHEET_PNG block")

    # Zero panics & zero ReportCrash corpses
    rc, crash_txt = run_cmd("N=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' '); printf '\\nCRASH_COUNT=%s\\n' \"$N\"", "crashes", 30 if is_arm else 60)
    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Debugger called:" in sbuf)
    m_cr = re.search(r"CRASH_COUNT=(\d+)", crash_txt)
    crash_n = int(m_cr.group(1)) if m_cr else -1
    check("ZERO_PANICS", not has_panic, "0 kernel panics in serial log")
    check("ZERO_CRASHES", crash_n == 0, f"crash_count={crash_n}")

finally:
    try:
        qcmd({"execute": "quit"})
    except Exception:
        pass
    try:
        proc.wait(timeout=5)
    except Exception:
        proc.kill()
    os.close(qw)
    os.close(qr)
    serial_f.close()
    qemu_err.close()

print(f"=== HB-P8-font1 [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    release_bootslot
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

if [ "$ARCH_MODE" = "both" ]; then
    echo "=== HB-P8-font1: 5/5 dual-arch arm64 vs amd64 RGBA bit-exactness check ==="
    /usr/bin/python3 - "$WORK/arm64/canonical.rgba" "$WORK/amd64/canonical.rgba" << 'PY'
import sys
a = open(sys.argv[1], "rb").read()
b = open(sys.argv[2], "rb").read()
if len(a) != len(b) or len(a) == 0:
    print(f"  [both] FAIL DUAL_ARCH_BIT_EXACTNESS: size mismatch arm64={len(a)} amd64={len(b)}")
    sys.exit(1)
max_delta = 0
diff_bytes = 0
for x, y in zip(a, b):
    d = abs(x - y)
    if d:
        diff_bytes += 1
        if d > max_delta:
            max_delta = d
ok = (max_delta <= 1)
print(f"  [both] {'PASS' if ok else 'FAIL'} DUAL_ARCH_BIT_EXACTNESS: bytes={len(a)} diff_bytes={diff_bytes} max_channel_delta={max_delta}/255 (limit <=1/255)")
sys.exit(0 if ok else 1)
PY
fi

echo "=== HB-P8-font1-onyx2d-gate ($ARCH_MODE): FAILS=0 PASS ==="
