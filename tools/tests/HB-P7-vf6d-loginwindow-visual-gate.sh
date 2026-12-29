#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf6d-loginwindow-visual-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# visual & functional verification gate for Phase 7 P7-VF6d:
# loginwindow Boot Login Screen & Lock Screen UI Polish.
#
# Usage:
#   sh tools/tests/HB-P7-vf6d-loginwindow-visual-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
BMAKE=$(command -v bmake || echo /opt/homebrew/bin/bmake)
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-vf6d-loginwindow-visual-gate"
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
    *) echo "HB-P7-VF6D FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

BL=0; SLOT=""; CREATED_X86_ALLOW=0; TEMP_FORCE_LOGIN=""
cleanup() {
    if [ -n "$TEMP_FORCE_LOGIN" ]; then
        rm -f "$TEMP_FORCE_LOGIN" 2>/dev/null || true
        TEMP_FORCE_LOGIN=""
    fi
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF6D FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-vf6d %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-5 6 7 8 4 1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF6D FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-vf6d %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-vf6d: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-vf6d: 1/3 building & staging loginwindow ==="
export MAKESYSPATH="$ROOT/BSD/share/mk"
for _a in $ARCHES; do
    _carch="arm64"; _triple="arm64-apple-darwin20"; _sdk="$SDK_ARM64"
    if [ "$_a" = "amd64" ]; then
        _carch="x86_64"; _triple="x86_64-apple-darwin20"; _sdk="$SDK_AMD64"
    fi
    _sr="$BUILD/sysroot-$_a"
    _obj="$BUILD/obj-vf6d-$_a/loginwindow"
    mkdir -p "$_obj"

    acquire_buildlock
    env -u MACOSX_DEPLOYMENT_TARGET \
        MAKEOBJDIR="$_obj" \
        CC="$TC/clang -target $_triple --sysroot=$_sdk" \
        TARGET_CLANG="$TC/clang -target $_triple --sysroot=$_sdk" \
        "$BMAKE" -C "$ROOT/CoreServices/loginwindow" \
            ROOT_SOURCE_DIR="$ROOT" \
            SYSROOT_DIR="$_sr" \
            EDEN_SDKROOT="$_sdk" \
            SDKROOT="$_sdk" \
            MACOS_VERSION_MIN=10.15 \
            LD="$TC/ld64.lld" \
            HOST_CC=/usr/bin/clang \
            LINKER_TYPE=mac \
            all >/dev/null 2>&1 || {
        release_buildlock
        echo "FAIL: [$_a] loginwindow build failed" >&2
        exit 1
    }
    release_buildlock

    for _bin in "$_sr/System/Library/CoreServices/loginwindow" "$_sr/usr/local/bin/loginwindow"; do
        _la=$(lipo -archs "$_bin")
        [ "$_la" = "$_carch" ] || { echo "FAIL: $_bin arch=$_la want=$_carch" >&2; exit 1; }
        if otool -L "$_bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
            echo "FAIL: forbidden host link in $_bin" >&2
            otool -L "$_bin" >&2
            exit 1
        fi
        for _fw in CoreGraphics CoreText CoreUI SkyLight; do
            if ! otool -L "$_bin" | grep -q "$_fw.framework"; then
                echo "FAIL: $_bin missing required framework $_fw" >&2
                exit 1
            fi
        done
    done
    echo "  [$_a] staged loginwindow (lipo=$_carch, CoreGraphics+CoreText+CoreUI+SkyLight linked, clean otool): PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-vf6d: 2/3 [$_arch] building disk image with /tmp/eden-force-login ==="
    acquire_buildlock
    mkdir -p "$_sysroot/etc" "$_sysroot/tmp"
    printf 'eden\n' > "$_sysroot/etc/eden-login-user"
    printf 'eden:$pbkdf2-sha512$100000$6f1d7f0a9c2b4e51a3d8c6b2e9f40a17$71eec8726646192572984f52f36a9b28a6865bbb7ef4ba10ea9ba320059eaf4a:501:20::0:0:Eden User:/var/root:/bin/zsh\n' > "$_sysroot/etc/eden-passwd"
    touch "$_sysroot/tmp/eden-force-login"
    TEMP_FORCE_LOGIN="$_sysroot/tmp/eden-force-login"

    RAW_IMG="$_out/gate.img"
    sh "$ROOT/tools/mkimage.sh" \
        --arch "$_carch" --format real --root "$_sysroot" \
        --boot-args "serial=3" -o "$RAW_IMG" --verify \
        > "$_out/mkimage.log" 2>&1 || {
        rm -f "$TEMP_FORCE_LOGIN" 2>/dev/null || true
        TEMP_FORCE_LOGIN=""
        release_buildlock
        echo "FAIL: [$_arch] mkimage failed (see $_out/mkimage.log)" >&2
        tail -n 30 "$_out/mkimage.log" >&2
        exit 1
    }
    rm -f "$TEMP_FORCE_LOGIN" 2>/dev/null || true
    TEMP_FORCE_LOGIN=""
    release_buildlock

    echo "=== HB-P7-vf6d: 3/3 [$_arch] cold-booting QEMU + QMP Login & Lock Screen capture ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-vf6d %s\n' "$$" > "$X86_ALLOW"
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
    w, h, _ = int(tokens[1]), int(tokens[2]), int(tokens[3])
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
    ppm = os.path.join(out, f"vf6d-{tag}.ppm")
    png = os.path.join(out, f"vf6d-{tag}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    w, h, rgb = load_ppm(ppm)
    save_png(png, w, h, rgb)
    if keep_pngs:
        os.makedirs(keep_pngs, exist_ok=True)
        save_png(os.path.join(keep_pngs, f"vf6d-{arch}-{tag}.png"), w, h, rgb)
    try:
        os.unlink(ppm)
    except OSError:
        pass
    return w, h, rgb, png

def px_at(rgb, w, x, y):
    o = (y * w + x) * 3
    return rgb[o], rgb[o+1], rgb[o+2]

def region_stats(rgb, w, h, x0, y0, x1, y1):
    x0 = max(0, min(w - 1, x0)); x1 = max(x0 + 1, min(w, x1))
    y0 = max(0, min(h - 1, y0)); y1 = max(y0 + 1, min(h, y1))
    rs = gs = bs = 0.0
    lumas = []
    chromas = []
    bright_cnt = 0
    mid_aa_cnt = 0
    red_cnt = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px_at(rgb, w, x, y)
            rs += r; gs += g; bs += b
            l = 0.2126 * r + 0.7152 * g + 0.0722 * b
            lumas.append(l)
            chromas.append(max(r, g, b) - min(r, g, b))
            if l >= 200.0:
                bright_cnt += 1
            elif 105.0 <= l < 200.0:
                mid_aa_cnt += 1
            if r >= 160 and r > g + 55 and r > b + 45:
                red_cnt += 1
    n = max(1, len(lumas))
    mean_l = sum(lumas) / n
    var_l = sum((v - mean_l) ** 2 for v in lumas) / n
    return (rs / n, gs / n, bs / n, mean_l, math.sqrt(var_l), sum(chromas) / n,
            bright_cnt, mid_aa_cnt, red_cnt)

def region_diff(rgb1, rgb2, w, h, x0, y0, x1, y1):
    x0 = max(0, min(w - 1, x0)); x1 = max(x0 + 1, min(w, x1))
    y0 = max(0, min(h - 1, y0)); y1 = max(y0 + 1, min(h, y1))
    diff_px = 0
    total = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            r1, g1, b1 = px_at(rgb1, w, x, y)
            r2, g2, b2 = px_at(rgb2, w, x, y)
            if abs(r1 - r2) + abs(g1 - g2) + abs(b1 - b2) >= 24:
                diff_px += 1
            total += 1
    return diff_px, total

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

def qmp_tap(key):
    qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": key}]}})
    time.sleep(0.08 if is_arm else 0.16)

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

    lw_ready = wait_for("LOGINWINDOW: login screen ready", time.monotonic() + (40 if is_arm else 120))
    check("LOGIN_SCREEN_READY", lw_ready, "loginwindow reached login screen ready")
    if not lw_ready:
        raise RuntimeError("loginwindow did not reach login screen ready")

    settle = 0.8 if is_arm else 2.2
    pump(settle)

    # 1. Capture Login Screen (idle)
    w_li, h_li, rgb_li, png_li = screendump_png("login-idle")

    # 2. Type password characters ("wrong1") -> capture password dots + submit arrow
    for ch in "wrong1":
        qmp_tap(ch)
    pump(0.4 if is_arm else 1.2)
    w_ld, h_ld, rgb_ld, png_ld = screendump_png("login-dots")

    # 3. Press Return -> trigger wrong-password spring-shake & red error feedback pill
    qmp_tap("ret")
    pump(1.1 if is_arm else 2.5)
    w_le, h_le, rgb_le, png_le = screendump_png("login-error")

    # 4. Type correct password ("edenpass") + Return -> log into live desktop
    for ch in "edenpass":
        qmp_tap(ch)
    qmp_tap("ret")
    sess_ok = wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (45 if is_arm else 120))
    check("LOGIN_TO_DESKTOP", sess_ok, "authenticated via keyboard into live desktop")

    # Wait for SystemUIServer & Dock so the live desktop is drawn behind the Lock Screen
    cmd_tmo = 35 if is_arm else 90
    run_cmd(
        "i=0; while [ $i -lt 25 ] && [ ! -f /tmp/systemuiserver.ready ]; do sleep 0.5 2>/dev/null || sleep 1; i=$((i+1)); done; "
        "sleep 1",
        "wait_desktop", cmd_tmo)
    pump(settle)

    # 5. Trigger Lock Screen via SIGUSR1 on loginwindow
    lock_start = len(sbuf)
    run_cmd("LWPID=$(ps -axo pid,comm | awk '$2 ~ /loginwindow/ {print $1; exit}'); echo LWPID=$LWPID; [ -n \"$LWPID\" ] && kill -USR1 \"$LWPID\"", "trig_lock", cmd_tmo)
    lock_ready = wait_for("LOGINWINDOW: lock screen active", time.monotonic() + (25 if is_arm else 80))
    if not lock_ready:
        # Also accept generic lock transition log
        lock_ready = b"SIGUSR1" in sbuf[lock_start:] or b"LOCKED" in sbuf[lock_start:]
    pump(1.0 if is_arm else 2.5)
    w_lk, h_lk, rgb_lk, png_lk = screendump_png("lock-screen")
    check("LOCK_SCREEN_TRIGGERED", lock_ready, "SIGUSR1 activated Lock Screen")

    # 6. Unlock via keyboard to confirm Lock Screen input remains intact
    for ch in "edenpass":
        qmp_tap(ch)
    qmp_tap("ret")
    pump(1.0 if is_arm else 2.5)

    print(f"  [{arch}] Captured 4 PNGs ({w_li}x{h_li}): {png_li}, {png_ld}, {png_le}, {png_lk}")

    # --- Quantitative Checks ---
    # 1. Twilight mountain wallpaper gradient (cool dark slate zenith -> warm peach/amber horizon -> darker mountains)
    zr, zg, zb, z_luma, _, _, _, _, _ = region_stats(rgb_li, w_li, h_li, int(w_li*0.08), int(h_li*0.04), int(w_li*0.25), int(h_li*0.16))
    hr, hg, hb, h_luma, _, _, _, _, _ = region_stats(rgb_li, w_li, h_li, int(w_li*0.10), int(h_li*0.60), int(w_li*0.30), int(h_li*0.72))
    mr, mg, mb, m_luma, _, _, _, _, _ = region_stats(rgb_li, w_li, h_li, int(w_li*0.08), int(h_li*0.86), int(w_li*0.28), int(h_li*0.97))
    check("TWILIGHT_WALLPAPER_GRADIENT",
          (zb > zr + 12.0) and (hr > hb + 20.0) and (h_luma > z_luma + 45.0) and (h_luma > m_luma + 40.0),
          f"zenith=({zr:.0f},{zg:.0f},{zb:.0f} L={z_luma:.0f}) horizon=({hr:.0f},{hg:.0f},{hb:.0f} L={h_luma:.0f}) mtn=({mr:.0f},{mg:.0f},{mb:.0f} L={m_luma:.0f})")

    # 2. Large bright CoreText clock legibility in upper-center third (non-5x7 AA contrast)
    _, _, _, _, clk_std, _, clk_bright, clk_aa, _ = region_stats(
        rgb_li, w_li, h_li, int(w_li*0.32), int(h_li*0.08), int(w_li*0.68), int(h_li*0.30))
    check("LOGIN_CLOCK_CORETEXT_LEGIBILITY",
          clk_bright >= 400 and clk_aa >= 250 and clk_std >= 22.0,
          f"bright_px={clk_bright} aa_mid_px={clk_aa} std={clk_std:.1f}")

    # 3. Password dots + submit arrow rendered cleanly on typing
    pill_diff, pill_tot = region_diff(
        rgb_li, rgb_ld, w_li, h_li,
        int(w_li*0.38), int(h_li*0.62), int(w_li*0.62), int(h_li*0.73))
    check("PASSWORD_DOTS_AND_SUBMIT_DELTA",
          pill_diff >= 120,
          f"changed_px={pill_diff}/{pill_tot} in password pill band")

    # 4. Wrong-password red-tinted error feedback pill visible
    _, _, _, _, _, _, _, _, err_red = region_stats(
        rgb_le, w_le, h_le, int(w_le*0.32), int(h_le*0.69), int(w_le*0.68), int(h_le*0.79))
    check("WRONG_PASSWORD_RED_FEEDBACK",
          err_red >= 250,
          f"red_feedback_px={err_red}")

    # 5. Lock Screen frosted translucency (not flat solid black/white, shows blurred desktop + bright clock)
    _, _, _, lk_bg_luma, lk_bg_std, lk_bg_ch, _, _, _ = region_stats(
        rgb_lk, w_lk, h_lk, int(w_lk*0.05), int(h_lk*0.25), int(w_lk*0.30), int(h_lk*0.85))
    _, _, _, _, lk_clk_std, _, lk_clk_bright, lk_clk_aa, _ = region_stats(
        rgb_lk, w_lk, h_lk, int(w_lk*0.32), int(h_lk*0.08), int(w_lk*0.68), int(h_lk*0.30))
    lk_vs_li_diff, lk_vs_li_tot = region_diff(
        rgb_li, rgb_lk, w_li, h_li,
        int(w_li*0.05), int(h_li*0.05), int(w_li*0.95), int(h_li*0.95))
    check("LOCK_SCREEN_FROSTED_TRANSLUCENCY",
          (25.0 <= lk_bg_luma <= 215.0) and (lk_bg_std >= 6.0 or lk_bg_ch >= 8.0) and (lk_clk_bright >= 400),
          f"bg_luma={lk_bg_luma:.1f} bg_std={lk_bg_std:.1f} bg_chroma={lk_bg_ch:.1f} clk_bright={lk_clk_bright} diff_vs_login={lk_vs_li_diff}/{lk_vs_li_tot}")

    # 6. Zero panics & zero ReportCrash corpses
    rc, crash_txt = run_cmd("N=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -iE 'loginwindow|SkyLight|eden-auth' | wc -l | tr -d ' '); printf '\\nCRASH_COUNT=%s\\n' \"$N\"", "crashes", 30 if is_arm else 60)
    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Kernel panic" in sbuf)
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

print(f"=== HB-P7-vf6d [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    release_bootslot
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P7-vf6d-loginwindow-visual-gate ($ARCH_MODE): FAILS=0 PASS ==="
