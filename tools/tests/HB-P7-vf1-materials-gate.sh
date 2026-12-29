#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf1-materials-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for Phase 7 P7-VF1 SkyLight Visual Materials:
#   1. API_ROUNDTRIP & SHADOW_ABI: SLSWindowSet/GetBackdropMaterial +
#      SLSSet/GetWindowShadowAndRimParameters (preserving unknown wid=0 ABI)
#   2. REAL_BLUR_ATTENUATION: High-frequency wallpaper stripe variance drops >=60%
#      behind frosted glass while preserving color vibrancy (non-grey chroma)
#   3. LIGHT_DARK_TINT_DELTA: Light vs Dark glass luma delta >= 45
#   4. TWO_LAYER_SHADOW_HALO: Measurable soft shadow darkening outside window
#      bounds with smooth monotonic falloff
#   5. AA_ROUNDED_CORNERS: Clean 16pt AA rounded corners (no square bleed, no
#      black corner halo)
#   6. PERFORMANCE & HYGIENE: p99 dirty-rect frame time <16ms on arm64 HVF,
#      0 kernel panics, 0 ReportCrash corpses
#
# Usage:
#   sh tools/tests/HB-P7-vf1-materials-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64-H10.sdk"
[ -d "$SDK" ] || SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-vf1-materials-gate"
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
    *) echo "HB-P7-VF1 FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF1 FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-vf1 %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF1 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-vf1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-vf1: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-vf1: 1/4 verifying staged SkyLightServer & SkyLight.framework ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _rel in \
        usr/local/bin/SkyLightServer \
        System/Library/CoreServices/SkyLightServer \
        System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight \
        System/Library/Frameworks/SkyLight.framework/Versions/A/SkyLight; do
        _p="$_sr/$_rel"
        [ -f "$_p" ] || { echo "FAIL: missing $_p" >&2; exit 1; }
        _la=$(lipo -archs "$_p")
        [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_p arch=$_la want=$_want_arch" >&2; exit 1; }
        if otool -L "$_p" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local'; then
            echo "FAIL: forbidden homebrew/usr/local link in $_p" >&2; exit 1
        fi
    done
    _id=$(otool -D "$_sr/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight" | tail -n 1)
    [ "$_id" = "/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight" ] || {
        echo "FAIL: bad SkyLight install_name '$_id'" >&2; exit 1
    }
    echo "  [$_a] SkyLightServer + SkyLight.framework lipo/otool check: PASS"
done

echo "=== HB-P7-vf1: 2/4 compiling HB-P7-vf1-materials-probe (SkyLight-only, zero AppKit) ==="
PROBE_SRC="$ROOT/tools/tests/HB-P7-vf1-materials-probe.m"
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -I"$ROOT/Frameworks/SkyLight" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -c "$PROBE_SRC" -o "$WORK/vf1-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/vf1-probe-$_carch.o" \
        -framework SkyLight -framework CoreFoundation -framework IOSurface -framework CoreGraphics \
        -o "$WORK/vf1-probe-$_carch"
    [ "$(lipo -archs "$WORK/vf1-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/vf1-probe-$_carch" | tail -n +2 | grep -q "AppKit"; then
        echo "FAIL: probe must NOT link AppKit" >&2; exit 1
    fi
    echo "  [$_a] compiled vf1-probe-$_carch (no AppKit): PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-vf1: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/vf1-probe-$_carch" "$_sysroot/usr/local/bin/hb-p7-vf1-materials-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p7-vf1-materials-probe"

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

    echo "=== HB-P7-vf1: 4/4 [$_arch] cold-booting QEMU + QMP Light/Dark screenshot verification ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-vf1 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P7_TIMEOUT_ARM64:-180}"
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
        TIMEOUT_S="${P7_TIMEOUT_AMD64:-420}"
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
import json, math, os, re, select, struct, subprocess, sys, time, zlib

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

def run_cmd(sh_cmd, tag, max_s=45):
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
    w, h, maxv = int(tokens[1]), int(tokens[2]), int(tokens[3])
    # Single whitespace byte after maxv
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
    ppm = os.path.join(out, f"vf1-{tag}.ppm")
    png = os.path.join(out, f"vf1-{tag}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    w, h, rgb = load_ppm(ppm)
    save_png(png, w, h, rgb)
    if keep_pngs:
        os.makedirs(keep_pngs, exist_ok=True)
        save_png(os.path.join(keep_pngs, f"vf1-{arch}-{tag}.png"), w, h, rgb)
    try:
        os.unlink(ppm)
    except OSError:
        pass
    return w, h, rgb, png

def px_at(rgb, w, x, y):
    o = (y * w + x) * 3
    return rgb[o], rgb[o+1], rgb[o+2]

def luma_at(rgb, w, x, y):
    r, g, b = px_at(rgb, w, x, y)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b

def region_stats(rgb, w, x0, y0, x1, y1):
    lumas = []
    chromas = []
    grad_sq = []
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px_at(rgb, w, x, y)
            l = 0.2126 * r + 0.7152 * g + 0.0722 * b
            lumas.append(l)
            chromas.append(max(r, g, b) - min(r, g, b))
            if x + 1 < x1:
                r2, g2, b2 = px_at(rgb, w, x + 1, y)
                l2 = 0.2126 * r2 + 0.7152 * g2 + 0.0722 * b2
                grad_sq.append((l2 - l) ** 2)
    mean_l = sum(lumas) / max(1, len(lumas))
    mean_c = sum(chromas) / max(1, len(chromas))
    mean_g = sum(grad_sq) / max(1, len(grad_sq))
    return mean_l, mean_c, mean_g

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
    boot_dl = time.monotonic() + (90 if is_arm else 260)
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

    # Dismiss loginwindow so desktop session & Menu Bar are active
    if wait_for("LOGINWINDOW: login screen ready", time.monotonic() + (25 if is_arm else 80)):
        if b"LOGINWINDOW: desktop session ready" not in sbuf:
            pump(0.4 if is_arm else 1.2)
            for ch in "edenpass":
                qmp_tap(ch)
            qmp_tap("ret")
            wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (30 if is_arm else 90))
            pump(1.2 if is_arm else 3.0)

    # Ensure SkyLightServer is running cleanly
    rc, txt = run_cmd("ps aux | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/sky.log 2>&1 & sleep 2); ps aux | grep -q '[S]kyLightServer'", "wait_sls", 30 if is_arm else 60)
    check("SKYLIGHTSERVER_RUNNING", rc == 0, f"SkyLightServer active rc={rc}")

    # Close any default desktop apps so our probe scene is clean
    run_cmd("killall Dock Finder SystemUIServer 2>/dev/null || true; sleep 0.5", "clean_desktop", 15 if is_arm else 45)

    # 1. Self-test (API round-trip + shadow ABI + p99 latency)
    st_cmd = "/usr/local/bin/hb-p7-vf1-materials-probe --self-test" + ("" if is_arm else " --flushes 8")
    rc, txt = run_cmd(st_cmd, "selftest", 45 if is_arm else 150)
    m_st = re.search(r"VF1_SELF_TEST:PASS frames=(\d+) p99_us=(\d+)", txt)
    check("API_ROUNDTRIP_AND_SHADOW_ABI", rc == 0 and m_st is not None,
          f"rc={rc} match={m_st.group(0) if m_st else 'none'}")
    p99_us = int(m_st.group(2)) if m_st else 999999
    if is_arm:
        check("COMPOSITOR_P99_LATENCY", p99_us < 16000, f"p99_us={p99_us} (<16000us)")
    else:
        print(f"  [{arch}] INFO COMPOSITOR_P99_LATENCY (TCG): p99_us={p99_us}")

    # 2. Capture Light appearance scene
    wait_iters = 40 if is_arm else 120
    scene_tmo = 45 if is_arm else 180
    stop_tmo = 15 if is_arm else 45
    rc, _ = run_cmd(f"rm -f /tmp/vf1.ready; /usr/local/bin/hb-p7-vf1-materials-probe --scene light --hold 120 --ready-file /tmp/vf1.ready >/tmp/vf1-light.log 2>&1 & echo $! >/tmp/vf1.pid; i=0; while [ $i -lt {wait_iters} ]; do [ -f /tmp/vf1.ready ] && break; sleep 1; i=$((i+1)); done; cat /tmp/vf1.ready", "light_start", scene_tmo)
    pump(0.4 if is_arm else 2.0)
    w_l, h_l, rgb_l, png_l = screendump_png("light")
    run_cmd("kill $(cat /tmp/vf1.pid) 2>/dev/null || true; sleep 1", "light_stop", stop_tmo)

    # 3. Capture Dark appearance scene
    rc, _ = run_cmd(f"rm -f /tmp/vf1.ready; /usr/local/bin/hb-p7-vf1-materials-probe --scene dark --hold 120 --ready-file /tmp/vf1.ready >/tmp/vf1-dark.log 2>&1 & echo $! >/tmp/vf1.pid; i=0; while [ $i -lt {wait_iters} ]; do [ -f /tmp/vf1.ready ] && break; sleep 1; i=$((i+1)); done; cat /tmp/vf1.ready", "dark_start", scene_tmo)
    pump(0.4 if is_arm else 2.0)
    w_d, h_d, rgb_d, png_d = screendump_png("dark")
    run_cmd("kill $(cat /tmp/vf1.pid) 2>/dev/null || true; sleep 1", "dark_stop", stop_tmo)

    print(f"  [{arch}] Captured screenshots: {png_l} ({w_l}x{h_l}), {png_d} ({w_d}x{h_d})")

    # --- Quantitative Visual Verification ---
    # Unoccluded high-contrast stripe strip on wallpaper: x=[940..1080], y=[160..260]
    wl_l, wc_l, wg_l = region_stats(rgb_l, w_l, 940, 160, 1080, 260)
    # Same vertical stripe band seen through frosted HUD glass (wid_hud x=[330..670], y=[290..480]):
    # Sample pure-glass lower-right quadrant of HUD: x=[480..620], y=[340..420]
    gl_l, gc_l, gg_l = region_stats(rgb_l, w_l, 480, 340, 620, 420)
    gl_d, gc_d, gg_d = region_stats(rgb_d, w_d, 480, 340, 620, 420)

    atten_l = 1.0 - (gg_l / max(1.0, wg_l))
    atten_d = 1.0 - (gg_d / max(1.0, wg_l))
    check("REAL_BLUR_ATTENUATION_LIGHT", wg_l > 50.0 and atten_l >= 0.60,
          f"wall_grad={wg_l:.1f} glass_grad={gg_l:.1f} atten={atten_l*100:.1f}%")
    check("REAL_BLUR_ATTENUATION_DARK", wg_l > 50.0 and atten_d >= 0.60,
          f"wall_grad={wg_l:.1f} glass_grad={gg_d:.1f} atten={atten_d*100:.1f}%")
    check("VIBRANCY_NON_GREY_CHROMA", gc_l >= 8.0 and gc_d >= 6.0,
          f"light_chroma={gc_l:.1f} dark_chroma={gc_d:.1f}")
    check("LIGHT_VS_DARK_TINT_DELTA", (gl_l - gl_d) >= 45.0,
          f"light_luma={gl_l:.1f} dark_luma={gl_d:.1f} delta={gl_l - gl_d:.1f}")

    # Menu Bar Light vs Dark frosted glass check (y in [4..20], x in [450..650])
    mbl_l, _, _ = region_stats(rgb_l, w_l, 450, 4, 650, 20)
    mbl_d, _, _ = region_stats(rgb_d, w_d, 450, 4, 650, 20)
    check("MENUBAR_LIGHT_VS_DARK_DELTA", (mbl_l - mbl_d) >= 50.0,
          f"menubar_light={mbl_l:.1f} menubar_dark={mbl_d:.1f} delta={mbl_l - mbl_d:.1f}")

    # Two-layer soft shadow check under floating Dock pill (dock_y = h - 192, dock_h = 68 -> bottom = h - 124)
    # Linearly interpolate unshadowed wallpaper luma symmetrically outside the dock shadow
    # so the measurement works cleanly over the live diagonal aurora gradient.
    dock_x = (w_l - 480) // 2
    dock_y = h_l - 68 - 124
    dock_bot = h_l - 124
    dock_cx = w_l // 2
    ref_lx = max(10, dock_x - 64)
    ref_rx = min(w_l - 11, dock_x + 480 + 64)
    def wall_ref_luma(y):
        return 0.5 * (luma_at(rgb_l, w_l, ref_lx, y) + luma_at(rgb_l, w_l, ref_rx, y))
    sh_near_d = wall_ref_luma(dock_bot + 3) - luma_at(rgb_l, w_l, dock_cx, dock_bot + 3)
    sh_mid_d  = wall_ref_luma(dock_bot + 10) - luma_at(rgb_l, w_l, dock_cx, dock_bot + 10)
    sh_far_d  = wall_ref_luma(dock_bot + 20) - luma_at(rgb_l, w_l, dock_cx, dock_bot + 20)
    check("TWO_LAYER_SHADOW_HALO", sh_near_d >= 6.0 and sh_near_d > sh_mid_d and sh_mid_d >= sh_far_d,
          f"delta@+3px={sh_near_d:.1f} @+10px={sh_mid_d:.1f} @+20px={sh_far_d:.1f}")

    # AA Rounded Corner check on Dock pill top-left corner (dock_x, dock_y), r=16
    c_out = luma_at(rgb_l, w_l, dock_x + 1, dock_y + 1)
    c_ref = luma_at(rgb_l, w_l, dock_x - 30, dock_y + 1)
    check("AA_ROUNDED_CORNER_NO_BLEED", abs(c_out - c_ref) < 35.0 and c_out > 40.0,
          f"corner_out_luma={c_out:.1f} ref_wall_luma={c_ref:.1f}")

    # 4. Zero panics & zero ReportCrash corpses
    rc, crash_txt = run_cmd("N=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -iE 'SkyLight|vf1' | wc -l | tr -d ' '); printf '\\nCRASH_COUNT=%s\\n' \"$N\"", "crashes", 30 if is_arm else 60)
    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf)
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

print(f"=== HB-P7-vf1 [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    release_bootslot
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P7-vf1-materials-gate ($ARCH_MODE): FAILS=0 PASS ==="
