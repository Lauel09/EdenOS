#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-wm-chrome-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for Phase 7 P7-T2 + P7-T4:
#   - 60Hz damage-driven compositor & dirty-rect flushing (<= 8 rects/frame)
#   - Pre-baked 9-slice drop shadows & 10pt AA rounded corners
#   - Authentic macOS traffic lights (#FF5F57/#FEBC2E/#28C840) + cluster hover glyphs
#   - Coalesced live drag & corner resize (0 black/torn frames, arm64 p99 < 20ms)
#   - Zoom (respecting 26px menu bar + Dock rect), Minimize, and Restore
#   - Cmd+Tab frosted MRU switcher HUD & focus switching
#   - SIGKILL instant dead-client teardown (< 100ms, 0 ghosts, 0 panics, 0 leaks)
#
# Usage:
#   sh tools/tests/HB-P7-wm-chrome-gate.sh [--arch arm64|amd64|both]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64-H10.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-wm-chrome-gate"
mkdir -p "$WORK" "$COORD"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "HB-P7-WM-CHROME FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-WM-CHROME FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-wm-chrome %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-WM-CHROME FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-wm-chrome %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-wm-chrome: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-wm-chrome: 1/4 verifying staged SkyLightServer & SkyLight.framework ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _rel in \
        System/Library/CoreServices/SkyLightServer \
        System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight \
        System/Library/Frameworks/SkyLight.framework/Versions/A/SkyLight; do
        _bin="$_sr/$_rel"
        [ -f "$_bin" ] || { echo "FAIL: missing $_bin" >&2; exit 1; }
        _la=$(lipo -archs "$_bin")
        [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_bin lipo=$_la want=$_want_arch" >&2; exit 1; }
        if otool -L "$_bin" | grep -qE '/opt/homebrew|/usr/local'; then
            echo "FAIL: $_bin has forbidden host library reference" >&2
            otool -L "$_bin" >&2
            exit 1
        fi
    done
    _id=$(otool -D "$_sr/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight" | tail -n 1)
    [ "$_id" = "/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight" ] || {
        echo "FAIL: [$_a] SkyLight install_name=$_id" >&2; exit 1;
    }
    echo "  [$_a] SkyLightServer + SkyLight.framework lipo/otool check: PASS"
done

echo "=== HB-P7-wm-chrome: 2/4 compiling HB-P7-wm-chrome-gate-app ==="
APP_SRC="$ROOT/tools/tests/HB-P7-wm-chrome-gate-app.m"
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -I"$ROOT/Frameworks/SkyLight" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -c "$APP_SRC" -o "$WORK/gate-app-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/gate-app-$_carch.o" \
        -framework SkyLight -framework CoreFoundation -framework IOSurface \
        -o "$WORK/gate-app-$_carch"
    [ "$(lipo -archs "$WORK/gate-app-$_carch")" = "$_carch" ]
    echo "  [$_a] compiled gate-app-$_carch: PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-wm-chrome: 3/4 [$_arch] staging helper & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/gate-app-$_carch" "$_sysroot/usr/local/bin/hb-p7-wm-chrome-gate-app"
    chmod 755 "$_sysroot/usr/local/bin/hb-p7-wm-chrome-gate-app"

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

    echo "=== HB-P7-wm-chrome: 4/4 [$_arch] cold-booting QEMU + QMP verification ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-wm-chrome %s\n' "$$" > "$X86_ALLOW"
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

    /usr/bin/python3 -u - "$_arch" "$_out" "$QB" "$TIMEOUT_S" "$@" << 'PY'
import json, os, re, select, subprocess, sys, time

arch, out, qb, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
cmd = sys.argv[5:]
is_arm = (arch == "arm64")
T_SHORT = 0.25 if is_arm else 0.75
T_MED   = 0.45 if is_arm else 1.25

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

def qev(events):
    qcmd({"execute": "input-send-event", "arguments": {"events": events}})

def move(x, y):
    x = max(0, min(1279, int(round(x))))
    y = max(0, min(799, int(round(y))))
    qev([
        {"type": "abs", "data": {"axis": "x", "value": int(x * 32767 / 1280)}},
        {"type": "abs", "data": {"axis": "y", "value": int(y * 32767 / 800)}},
    ])

def btn(down):
    qev([{"type": "btn", "data": {"down": bool(down), "button": "left"}}])

def click(x, y):
    move(x, y)
    time.sleep(0.08 if is_arm else 0.20)
    btn(True)
    time.sleep(0.10 if is_arm else 0.25)
    btn(False)

def key_ev(qcode, down):
    qev([{"type": "key", "data": {"down": bool(down), "key": {"type": "qcode", "data": qcode}}}])

def screendump(name):
    path = os.path.join(out, name)
    qcmd({"execute": "screendump", "arguments": {"filename": path}})
    return path

def load_ppm(path):
    raw = open(path, "rb").read()
    idx = 0
    tokens = []
    while len(tokens) < 4 and idx < len(raw):
        if raw[idx:idx+1] == b"#":
            idx = raw.find(b"\n", idx) + 1
            continue
        m = re.match(rb"\s*(\S+)", raw[idx:])
        if not m:
            break
        tokens.append(m.group(1))
        idx += m.end()
    if len(tokens) != 4 or tokens[0] != b"P6":
        raise RuntimeError(f"bad PPM {path}")
    w, h = int(tokens[1]), int(tokens[2])
    idx += 1
    return w, h, raw[idx:]

def px(pix, w, x, y):
    o = (y * w + x) * 3
    return pix[o], pix[o+1], pix[o+2]

def color_near(rgb, target, tol=16):
    return (abs(rgb[0] - target[0]) <= tol and
            abs(rgb[1] - target[1]) <= tol and
            abs(rgb[2] - target[2]) <= tol)

def roi_counts(pix, w, h, x0, y0, x1, y1, target, tol=22):
    x0 = max(0, x0); y0 = max(0, y0); x1 = min(w, x1); y1 = min(h, y1)
    match = 0; black = 0; total = 0
    for y in range(y0, y1, 2):
        row_off = y * w * 3
        for x in range(x0, x1, 2):
            o = row_off + x * 3
            r, g, b = pix[o], pix[o+1], pix[o+2]
            total += 1
            if abs(r - target[0]) <= tol and abs(g - target[1]) <= tol and abs(b - target[2]) <= tol:
                match += 1
            if r < 6 and g < 6 and b < 6:
                black += 1
    return match, black, total

buf = bytearray()
deadline = time.time() + timeout_s

def pump(sec=0.1):
    end = time.time() + sec
    while time.time() < end:
        rem = max(0.01, end - time.time())
        if select.select([proc.stdout], [], [], min(0.15, rem))[0]:
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            buf.extend(chunk)

def clean_tail(n=24576):
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[-n:].decode("utf-8", "replace").replace("\r", ""))

def wait_for(pattern, max_s, lookback=0):
    end = min(deadline, time.time() + max_s)
    rx = re.compile(pattern)
    start_len = max(0, len(buf) - lookback)
    while time.time() < end:
        pump(0.15)
        s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[start_len:].decode("utf-8", "replace").replace("\r", ""))
        m = rx.search(s)
        if m:
            return m
        if proc.poll() is not None:
            return None
    return None

def send_cmd(s):
    proc.stdin.write((s + "\n").encode("utf-8"))
    proc.stdin.flush()

def run_query(wid):
    mark = f"QMARK_{int(time.time()*1000)%1000000}"
    start_pos = len(buf)
    send_cmd(f"/usr/local/bin/hb-p7-wm-chrome-gate-app --query {wid}; echo {mark}")
    wait_for(rf"(?:^|\n){mark}(?:\r?\n|$)", 15 if is_arm else 60, lookback=len(buf) - start_pos)
    s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[start_pos:].decode("utf-8", "replace").replace("\r", ""))
    m = re.search(r"GATE_WM_QUERY ([^\n]+)", s)
    if not m:
        return {}
    d = {}
    for kv in m.group(1).split():
        if "=" in kv:
            k, v = kv.split("=", 1)
            try:
                d[k] = int(v)
            except ValueError:
                d[k] = v
    return d

def run_stats():
    mark = f"SMARK_{int(time.time()*1000)%1000000}"
    start_pos = len(buf)
    send_cmd(f"/usr/local/bin/hb-p7-wm-chrome-gate-app --stats; echo {mark}")
    wait_for(rf"(?:^|\n){mark}(?:\r?\n|$)", 15 if is_arm else 60, lookback=len(buf) - start_pos)
    s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[start_pos:].decode("utf-8", "replace").replace("\r", ""))
    m = re.search(r"GATE_COMP_STATS ([^\n]+)", s)
    if not m:
        return {}
    d = {}
    for kv in m.group(1).split():
        if "=" in kv:
            k, v = kv.split("=", 1)
            try:
                d[k] = int(v)
            except ValueError:
                d[k] = v
    return d

results = {}
metrics = {"p99_ms": -1.0, "teardown_ms": -1.0, "max_dirty": -1}

try:
    # 1. Boot & login as root
    if not wait_for(r"login:", 120 if is_arm else 300, lookback=4096):
        raise RuntimeError("timed out waiting for login:")
    send_cmd("root")
    if not wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30 if is_arm else 60, lookback=4096):
        raise RuntimeError("timed out waiting for shell prompt")
    # Switch to /bin/sh so zsh zle tab-completion never stalls on QMP Cmd+Tab
    send_cmd("exec /bin/sh")
    time.sleep(0.2 if is_arm else 0.5)
    send_cmd("echo GATE_SH_READY")
    if not wait_for(r"(?:^|\n)GATE_SH_READY(?:\r?\n|$)", 15 if is_arm else 45):
        raise RuntimeError("timed out switching to /bin/sh")

    # Wait for graphical loginwindow prompt and sign in cleanly via QMP so launchd never respawns it
    if wait_for(r"LOGINWINDOW: login screen ready", 35 if is_arm else 90, lookback=32768):
        pump(0.4 if is_arm else 1.2)
        for ch in "edenpass":
            key_ev(ch, True); time.sleep(0.05 if is_arm else 0.14)
            key_ev(ch, False); time.sleep(0.05 if is_arm else 0.14)
        key_ev("ret", True); time.sleep(0.06 if is_arm else 0.15)
        key_ev("ret", False)
        if not wait_for(r"LOGINWINDOW: desktop session ready", 35 if is_arm else 90):
            raise RuntimeError("loginwindow desktop session failed to start")
    else:
        send_cmd("/usr/local/bin/hb-p7-wm-chrome-gate-app --session-ready; echo SKY_READY")
        if not wait_for(r"SKY_READY", 20 if is_arm else 45):
            raise RuntimeError("SkyLightServer not ready")
    pump(1.2 if is_arm else 3.0)

    # Launch Window A and Window B
    send_cmd("/usr/local/bin/hb-p7-wm-chrome-gate-app --role A &")
    mA = wait_for(r"GATE_WIN_READY role=A wid=(\d+) pid=(\d+) x=(\d+) y=(\d+) w=(\d+) h=(\d+)", 20 if is_arm else 45)
    if not mA:
        raise RuntimeError("Window A failed to start")
    widA, pidA = int(mA.group(1)), int(mA.group(2))
    pump(T_SHORT)

    send_cmd("/usr/local/bin/hb-p7-wm-chrome-gate-app --role B &")
    mB = wait_for(r"GATE_WIN_READY role=B wid=(\d+) pid=(\d+) x=(\d+) y=(\d+) w=(\d+) h=(\d+)", 20 if is_arm else 45)
    if not mB:
        raise RuntimeError("Window B failed to start")
    widB, pidB = int(mB.group(1)), int(mB.group(2))
    pump(T_MED)

    # ---- (a) CHROME_AND_TRAFFIC_LIGHTS ----
    move(20, 40)
    pump(T_SHORT)
    p_a = screendump("step_a.ppm")
    w_fb, h_fb, pix_a = load_ppm(p_a)

    # Window A blue (45,130,220), Window B coral (235,110,75)
    mA_cnt, _, tA = roi_counts(pix_a, w_fb, h_fb, 160, 170, 440, 330, (45, 130, 220))
    mB_cnt, _, tB = roi_counts(pix_a, w_fb, h_fb, 600, 200, 880, 360, (235, 110, 75))

    # Traffic lights on focused Window B (x=560, y=160, tb_y=134, btn_cy=147)
    tl_close = px(pix_a, w_fb, 560 + 14, 160 - 13)
    tl_min   = px(pix_a, w_fb, 560 + 34, 160 - 13)
    tl_zoom  = px(pix_a, w_fb, 560 + 54, 160 - 13)
    tl_ok = (color_near(tl_close, (255, 95, 87), 8) and
             color_near(tl_min,   (254, 188, 46), 8) and
             color_near(tl_zoom,  (40, 200, 64), 8))

    # AA rounded top-left corner of Window B: (560, 134) is outside corner arc (not titlebar ~245),
    # while (560+12, 136) is inside light titlebar (~240+)
    c_out = px(pix_a, w_fb, 560, 134)
    c_in  = px(pix_a, w_fb, 572, 136)
    aa_ok = (c_in[0] > 210 and c_in[1] > 210 and c_in[2] > 210 and c_out[0] < 180)

    # Drop shadow below Window B: (700, 403) darker than unshadowed wallpaper at same Y (980, 403)
    sh_near = px(pix_a, w_fb, 700, 403)
    sh_far  = px(pix_a, w_fb, 980, 403)
    lum_near = sh_near[0] + sh_near[1] + sh_near[2]
    lum_far  = sh_far[0] + sh_far[1] + sh_far[2]
    shadow_ok = (lum_near + 12 < lum_far)

    results["CHROME_AND_TRAFFIC_LIGHTS"] = (mA_cnt > tA * 0.7 and mB_cnt > tB * 0.7 and tl_ok and aa_ok and shadow_ok)
    print(f"  [{arch}] CHROME_AND_TRAFFIC_LIGHTS: mA={mA_cnt}/{tA} mB={mB_cnt}/{tB} tl={tl_close}/{tl_min}/{tl_zoom} tl_ok={tl_ok} aa_ok={aa_ok} shadow={lum_near}<{lum_far}({shadow_ok})")

    # ---- (b) TRAFFIC_LIGHT_HOVER_GLYPHS ----
    # Place arrow cursor at Minimize center (560+34, 160-13): arrow extends right/down
    # leaving Close (x+14) and Zoom (x+54) completely unobstructed to verify glyphs
    move(560 + 34, 160 - 13)
    pump(T_MED)
    p_b = screendump("step_b_hover.ppm")
    _, _, pix_b = load_ppm(p_b)

    hc_close = px(pix_b, w_fb, 560 + 14, 160 - 13)
    hc_zoom  = px(pix_b, w_fb, 560 + 54, 160 - 13)
    delta_close = sum(abs(hc_close[i] - tl_close[i]) for i in range(3))
    delta_zoom  = sum(abs(hc_zoom[i]  - tl_zoom[i])  for i in range(3))
    results["TRAFFIC_LIGHT_HOVER_GLYPHS"] = (delta_close > 120 and delta_zoom > 80 and
                                             color_near(hc_close, (77, 0, 0), 12) and
                                             color_near(hc_zoom, (0, 101, 0), 12))
    print(f"  [{arch}] TRAFFIC_LIGHT_HOVER_GLYPHS: close={hc_close}(d={delta_close}) zoom={hc_zoom}(d={delta_zoom})")

    # ---- (c) LIVE_DRAG_AND_RESIZE ----
    st_before = run_stats()
    # Drag Window B titlebar center (560+180, 160-13) by (-120, +60) over 30 steps
    sx, sy = 560 + 180, 160 - 13
    move(sx, sy)
    pump(0.08 if is_arm else 0.2)
    btn(True)
    pump(0.06 if is_arm else 0.15)
    black_frames = 0
    for step in range(1, 31):
        nx = sx - step * 4
        ny = sy + step * 2
        move(nx, ny)
        time.sleep(0.016 if is_arm else 0.03)
        if step in (10, 20, 30):
            p_d = screendump(f"step_c_drag_{step}.ppm")
            _, _, pix_d = load_ppm(p_d)
            wx_est = 560 - step * 4
            wy_est = 160 + step * 2
            mc, bc, tc = roi_counts(pix_d, w_fb, h_fb, wx_est + 30, wy_est + 30, wx_est + 330, wy_est + 210, (235, 110, 75))
            if mc < tc * 0.5 or bc > tc * 0.05:
                black_frames += 1
    btn(False)
    pump(T_SHORT)

    q_drag = run_query(widB)
    # Corner resize bottom-right by (+80, +60) over 20 steps
    rx0 = q_drag.get("x", 440) + q_drag.get("w", 360) - 2
    ry0 = q_drag.get("y", 220) + q_drag.get("h", 240) - 2
    move(rx0, ry0)
    pump(0.08 if is_arm else 0.2)
    btn(True)
    pump(0.06 if is_arm else 0.15)
    for step in range(1, 21):
        move(rx0 + step * 4, ry0 + step * 3)
        time.sleep(0.018 if is_arm else 0.035)
        if step in (7, 14, 20):
            p_r = screendump(f"step_c_resize_{step}.ppm")
            _, _, pix_r = load_ppm(p_r)
            wx_e = q_drag.get("x", 440)
            wy_e = q_drag.get("y", 220)
            mc, bc, tc = roi_counts(pix_r, w_fb, h_fb, wx_e + 30, wy_e + 30, wx_e + 330, wy_e + 210, (235, 110, 75))
            if mc < tc * 0.5 or bc > tc * 0.05:
                black_frames += 1
    btn(False)
    pump(T_MED)

    q_res = run_query(widB)
    st_after = run_stats()
    d_frames = st_after.get("frames", 0) - st_before.get("frames", 0)
    d_full   = st_after.get("full_flushes", 0) - st_before.get("full_flushes", 0)
    p99_ms   = st_after.get("p99_us", 999999) / 1000.0
    max_dr   = st_after.get("max_dirty", 99)
    metrics["p99_ms"] = p99_ms
    metrics["max_dirty"] = max_dr

    drag_moved = (q_drag.get("x", 560) < 500 and q_drag.get("y", 160) > 190)
    resized_ok = (q_res.get("w", 0) >= 400 and q_res.get("h", 0) >= 270)
    dirty_ok   = (max_dr >= 1 and max_dr <= 8 and d_frames >= 10 and d_full == 0)
    p99_ok     = (p99_ms < 20.0) if is_arm else True
    results["LIVE_DRAG_AND_RESIZE"] = (drag_moved and resized_ok and black_frames == 0 and dirty_ok and p99_ok)
    print(f"  [{arch}] LIVE_DRAG_AND_RESIZE: drag=({q_drag.get('x')},{q_drag.get('y')}) resize=({q_res.get('w')}x{q_res.get('h')}) black_frames={black_frames} d_frames={d_frames} d_full={d_full} max_dirty={max_dr} p99_ms={p99_ms:.2f}")

    # ---- (d) ZOOM_MINIMIZE_RESTORE ----
    bx, by = q_res.get("x", 440), q_res.get("y", 220)
    # Click Zoom button
    click(bx + 54, by - 13)
    pump(T_MED)
    q_zoom = run_query(widB)
    zoom_ok = (q_zoom.get("zoomed") == 1 and q_zoom.get("y", 0) == 52 and
               q_zoom.get("w", 0) >= 1200 and (q_zoom.get("y", 0) + q_zoom.get("h", 0)) <= 740)

    # Click Minimize button while zoomed (x=0, y=52 -> button at x=34, y=39)
    click(q_zoom.get("x", 0) + 34, q_zoom.get("y", 52) - 13)
    pump(0.5 if is_arm else 1.5)
    q_min = run_query(widB)
    min_ok = (q_min.get("onscreen") == 0 and q_min.get("minimized") == 1)

    # Restore via SLSOrderWindow on Window B's own connection (SIGUSR1)
    send_cmd(f"kill -USR1 {pidB}")
    wait_for(r"GATE_RESTORED", 10 if is_arm else 25)
    pump(T_MED)
    q_rest = run_query(widB)
    rest_ok = (q_rest.get("onscreen") == 1 and q_rest.get("minimized") == 0)

    # Unzoom back to normal window frame for Cmd+Tab & SIGKILL
    click(q_rest.get("x", 0) + 54, q_rest.get("y", 52) - 13)
    pump(T_MED)
    results["ZOOM_MINIMIZE_RESTORE"] = (zoom_ok and min_ok and rest_ok)
    print(f"  [{arch}] ZOOM_MINIMIZE_RESTORE: zoom_ok={zoom_ok} ({q_zoom.get('x')},{q_zoom.get('y')},{q_zoom.get('w')}x{q_zoom.get('h')}) min_ok={min_ok} rest_ok={rest_ok}")

    # ---- (e) CMD_TAB_HUD_SWITCH ----
    q_pre_tab = run_query(widA)
    foc_before = q_pre_tab.get("focused_wid", 0)
    key_ev("meta_l", True)
    time.sleep(0.08 if is_arm else 0.25)
    key_ev("tab", True)
    time.sleep(0.06 if is_arm else 0.15)
    key_ev("tab", False)
    pump(T_MED)

    p_hud = screendump("step_e_hud.ppm")
    _, _, pix_hud = load_ppm(p_hud)
    q_hud = run_query(0)
    # Check centered frosted HUD dark backdrop pixels in (540..740, 355..445)
    hud_dark = 0
    for y in range(360, 440, 4):
        for x in range(540, 740, 4):
            r, g, b = px(pix_hud, w_fb, x, y)
            if r < 95 and g < 115 and b < 155:
                hud_dark += 1

    key_ev("meta_l", False)
    pump(T_MED)
    q_post_tab = run_query(0)
    foc_after = q_post_tab.get("focused_wid", 0)
    hud_ok = (q_hud.get("switcher_active") == 1 and q_hud.get("switcher_count", 0) >= 2 and hud_dark > 100)
    switch_ok = (q_post_tab.get("switcher_active") == 0 and foc_after != foc_before and foc_after == widA)
    results["CMD_TAB_HUD_SWITCH"] = (hud_ok and switch_ok)
    print(f"  [{arch}] CMD_TAB_HUD_SWITCH: hud_active={q_hud.get('switcher_active')} cnt={q_hud.get('switcher_count')} hud_dark={hud_dark} foc {foc_before}->{foc_after} (want {widA})")

    # ---- (f) SIGKILL_ZERO_GHOSTS ----
    q_b_pre = run_query(widB)
    bx, by, bw, bh = q_b_pre.get("x", 440), q_b_pre.get("y", 220), q_b_pre.get("w", 400), q_b_pre.get("h", 270)
    wins_before = q_b_pre.get("active_windows", 0)
    surfs_before = q_b_pre.get("active_surfaces", 0)
    send_cmd(f"kill -9 {pidB}; echo KILLED_B")
    wait_for(r"KILLED_B", 10 if is_arm else 20)
    pump(T_MED)

    p_kill = screendump("step_f_after_kill.ppm")
    _, _, pix_kill = load_ppm(p_kill)
    q_b_post = run_query(widB)
    st_kill = run_stats()

    # Check that Window B's non-overlapping right half has 0 coral ghost pixels
    gx0 = max(bx + 20, 490)
    gx1 = min(bx + bw - 20, 1260)
    gy0 = max(by + 20, 60)
    gy1 = min(by + bh - 20, 720)
    ghost_coral, _, _ = roi_counts(pix_kill, w_fb, h_fb, gx0, gy0, gx1, gy1, (235, 110, 75), tol=20)
    td_us = st_kill.get("teardown_us", 999999)
    td_ms = td_us / 1000.0
    metrics["teardown_ms"] = td_ms
    # Note: when status==1000, query_wm does not populate active_windows, so query widA for active_windows/surfaces
    q_a_post = run_query(widA)
    wins_after = q_a_post.get("active_windows", wins_before)
    surfs_after = q_a_post.get("active_surfaces", surfs_before)

    # Shutdown cleanly
    send_cmd(f"kill -TERM {pidA} 2>/dev/null || true; sync; halt -q")
    pump(1.5 if is_arm else 3.0)

    txt = buf.decode("utf-8", "replace")
    no_panic = ("panic(" not in txt and "Debugger called" not in txt and
                "Segmentation fault" not in txt and "Abort trap" not in txt and
                "ReportCrash: wrote" not in txt and "ReportCrash: crash" not in txt)
    results["SIGKILL_ZERO_GHOSTS"] = (
        q_b_post.get("status") == 1000 and
        ghost_coral == 0 and
        st_kill.get("dead_cleanups", 0) >= 1 and
        td_us < 100000 and
        wins_after < wins_before and
        surfs_after < surfs_before and
        no_panic
    )
    print(f"  [{arch}] SIGKILL_ZERO_GHOSTS: status={q_b_post.get('status')} ghost_coral={ghost_coral} dead_cleanups={st_kill.get('dead_cleanups')} teardown_ms={td_ms:.2f} wins {wins_before}->{wins_after} surfs {surfs_before}->{surfs_after} no_panic={no_panic}")

finally:
    proc.terminate()
    try:
        proc.wait(timeout=5)
    except Exception:
        proc.kill()
    os.close(qw)
    os.close(qr)
    serial_f.close()
    qemu_err.close()

fails = 0
print(f"=== [{arch}] HB-P7-wm-chrome-gate Summary ===")
for name in [
    "CHROME_AND_TRAFFIC_LIGHTS",
    "TRAFFIC_LIGHT_HOVER_GLYPHS",
    "LIVE_DRAG_AND_RESIZE",
    "ZOOM_MINIMIZE_RESTORE",
    "CMD_TAB_HUD_SWITCH",
    "SIGKILL_ZERO_GHOSTS",
]:
    ok = results.get(name, False)
    if not ok:
        fails += 1
    print(f"  [{arch}] {name:<28} {'PASS' if ok else 'FAIL'}")
print(f"  [{arch}] METRICS p99_ms={metrics['p99_ms']:.2f} teardown_ms={metrics['teardown_ms']:.2f} max_dirty={metrics['max_dirty']} FAILS={fails}")
sys.exit(0 if fails == 0 else 1)
PY
    RC=$?
    release_bootslot
    if [ "$CREATED_X86_ALLOW" = 1 ]; then
        rm -f "$X86_ALLOW"
        CREATED_X86_ALLOW=0
    fi
    rm -f "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img" "${QB}.in" "${QB}.out"
    if [ "$RC" != 0 ]; then
        echo "HB-P7-WM-CHROME-GATE [$_arch]: FAIL (see $_out/serial.log)" >&2
        exit 1
    fi
    echo "HB-P7-WM-CHROME-GATE [$_arch]: PASS"
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "HB-P7-WM-CHROME-GATE ($ARCH_MODE): ALL PASS (FAILS=0)"
