#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-font-visual-diff-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for Phase 7 P7-T16 CoreText + CoreGraphics 2x Retina
# Typography Craft, Dark-Mode Stem Darkening & Visual Audit.
#
# Usage:
#   sh tools/tests/HB-P7-font-visual-diff-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-font-visual-diff-gate"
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
    *) echo "HB-P7-FONT-DIFF FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-FONT-DIFF FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-font-diff %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-FONT-DIFF FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-font-diff %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-font-diff: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-font-visual-diff: 1/4 verifying staged Onyx2D, CoreGraphics, CoreText ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _fw in Onyx2D CoreGraphics CoreText; do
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
    echo "  [$_a] Onyx2D + CoreGraphics + CoreText lipo/otool hygiene: PASS"
done

echo "=== HB-P7-font-visual-diff: 2/4 compiling HB-P7-font-visual-diff-probe (ZERO AppKit) ==="
PROBE_SRC="$ROOT/tools/tests/HB-P7-font-visual-diff-probe.m"
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 -fno-objc-arc \
        -fno-objc-msgsend-selector-stubs -D__RAVYNOS__=1 \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -I"$ROOT/Frameworks/SkyLight" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -c "$PROBE_SRC" -o "$WORK/font-diff-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/font-diff-probe-$_carch.o" \
        -framework CoreText -framework CoreGraphics -framework CoreFoundation \
        -framework IOSurface -framework SkyLight \
        -o "$WORK/font-diff-probe-$_carch"
    [ "$(lipo -archs "$WORK/font-diff-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/font-diff-probe-$_carch" | tail -n +2 | grep -qE 'AppKit|/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: probe links forbidden library (AppKit or host path)" >&2
        otool -L "$WORK/font-diff-probe-$_carch" >&2
        exit 1
    fi
    echo "  [$_a] compiled font-diff-probe-$_carch (zero AppKit): PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-font-visual-diff: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/font-diff-probe-$_carch" "$_sysroot/usr/local/bin/hb-p7-font-visual-diff-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p7-font-visual-diff-probe"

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

    echo "=== HB-P7-font-visual-diff: 4/4 [$_arch] cold-booting QEMU + QMP 2x Retina Light/Dark audit ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-font-diff %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P7_TIMEOUT_ARM64:-200}"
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
        TIMEOUT_S="${P7_TIMEOUT_AMD64:-460}"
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

    /usr/bin/python3 -u - "$_arch" "$_out" "$QB" "$TIMEOUT_S" "${KEEP_PNGS:-}" "$@" << 'PY'
import json, os, re, select, struct, subprocess, sys, time, zlib

arch, out, qb, timeout_s, keep_pngs = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
cmd = sys.argv[6:]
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

def run_cmd(sh_cmd, tag, max_s=60):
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

def load_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    i = 0
    tokens = []
    while len(tokens) < 4:
        while i < len(data) and data[i] in b" \t\r\n":
            i += 1
        if data[i:i+1] == b"#":
            while i < len(data) and data[i:i+1] != b"\n":
                i += 1
            continue
        j = i
        while j < len(data) and data[j] not in b" \t\r\n":
            j += 1
        tokens.append(data[i:j].decode("ascii"))
        i = j
    if tokens[0] != "P6":
        raise RuntimeError(f"Unsupported PPM magic: {tokens[0]}")
    w, h = int(tokens[1]), int(tokens[2])
    i += 1
    rgb = data[i:i + w * h * 3]
    return w, h, rgb

def save_png(path, w, h, rgb):
    def chunk(tag, payload):
        c = tag + payload
        return struct.pack(">I", len(payload)) + c + struct.pack(">I", zlib.crc32(c) & 0xffffffff)
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y*stride:(y+1)*stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

def screendump_png(tag):
    ppm = os.path.join(out, f"font-diff-{tag}.ppm")
    png = os.path.join(out, f"font-diff-{tag}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    w, h, rgb = load_ppm(ppm)
    save_png(png, w, h, rgb)
    if keep_pngs:
        os.makedirs(keep_pngs, exist_ok=True)
        save_png(os.path.join(keep_pngs, f"font-diff-{arch}-{tag}.png"), w, h, rgb)
    try:
        os.unlink(ppm)
    except OSError:
        pass
    return w, h, rgb, png

def half_luma(rgb, w, x0, x1, y0, y1):
    s = 0.0
    n = 0
    for y in range(y0, y1, 2):
        row = y * w * 3
        for x in range(x0, x1, 2):
            o = row + x * 3
            s += 0.2126 * rgb[o] + 0.7152 * rgb[o+1] + 0.0722 * rgb[o+2]
            n += 1
    return s / max(1, n)

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

def qmp_tap(key):
    qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": key}]}})
    time.sleep(0.06 if is_arm else 0.14)

try:
    boot_dl = time.monotonic() + (90 if is_arm else 280)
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

    if wait_for("LOGINWINDOW: login screen ready", time.monotonic() + (25 if is_arm else 80)):
        if b"LOGINWINDOW: desktop session ready" not in sbuf:
            pump(0.4 if is_arm else 1.2)
            for ch in "edenpass":
                qmp_tap(ch)
            qmp_tap("ret")
            wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (30 if is_arm else 90))
            pump(1.2 if is_arm else 3.0)

    rc, _ = run_cmd("ps aux | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/sky.log 2>&1 & sleep 2); ps aux | grep -q '[S]kyLightServer'", "wait_sls", 30 if is_arm else 90)
    check("SKYLIGHTSERVER_RUNNING", rc == 0, f"SkyLightServer active rc={rc}")

    # 1. Quantitative CoreText + CoreGraphics self-test
    rc, txt = run_cmd("/usr/local/bin/hb-p7-font-visual-diff-probe --self-test", "selftest", 90 if is_arm else 420)
    for ln in txt.splitlines():
        if re.match(r"^(=== |  WEIGHT |CHECK )", ln):
            print(f"  [{arch}-probe] {ln}")
    for chk in [
        "WEIGHT_MONOTONIC_400_700",
        "DARK_LIGHT_STROKE_BALANCE",
        "FONT_SMOOTHING_STYLE",
        "HIDPI_2X_SOBEL_SHARPNESS",
        "ZERO_NOTDEF_GLYPHS",
        "CENTERING_AND_DESCENDERS",
        "OPTICAL_KERNING",
    ]:
        check(chk, f"CHECK {chk}: PASS" in txt, "probe quantitative assertion")
    check("SELF_TEST_SUMMARY", rc == 0 and "=== SELF_TEST SUMMARY: FAILS=0 PASS ===" in txt, f"rc={rc}")

    # 2. Render & capture 2x Retina side-by-side Light + Dark specimen sheet
    wait_iters = 40 if is_arm else 240
    scene_tmo = 60 if is_arm else 240
    stop_tmo = 15 if is_arm else 60

    rc, _ = run_cmd(f"rm -f /tmp/fdiff.ready; /usr/local/bin/hb-p7-font-visual-diff-probe --scene side-by-side --hold 120 --ready-file /tmp/fdiff.ready >/tmp/fdiff.log 2>&1 & echo $! >/tmp/fdiff.pid; i=0; while [ \"$i\" -lt {wait_iters} ]; do [ -f /tmp/fdiff.ready ] && break; sleep 0.5; i=$((i+1)); done; cat /tmp/fdiff.ready", "scene_sbs", scene_tmo)
    pump(0.8 if is_arm else 3.0)
    w_s, h_s, rgb_s, png_s = screendump_png("side-by-side-2x")
    run_cmd("kill $(cat /tmp/fdiff.pid) 2>/dev/null || true; sleep 0.5", "stop_sbs", stop_tmo)

    l_left  = half_luma(rgb_s, w_s, 40, w_s // 2 - 40, 80, h_s - 40)
    l_right = half_luma(rgb_s, w_s, w_s // 2 + 40, w_s - 40, 80, h_s - 40)
    check("SIDE_BY_SIDE_LIGHT_DARK_RENDERED",
          w_s >= 1280 and h_s >= 800 and l_left > 180.0 and l_right < 80.0 and (l_left - l_right) > 120.0,
          f"dim={w_s}x{h_s} light_luma={l_left:.1f} dark_luma={l_right:.1f}")
    print(f"  [{arch}] Captured 2x Retina specimen: {png_s} ({w_s}x{h_s})")

    # 3. Zero panics & zero ReportCrash corpses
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

print(f"=== HB-P7-font-visual-diff [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    release_bootslot
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P7-font-visual-diff-gate ($ARCH_MODE): FAILS=0 PASS ==="
