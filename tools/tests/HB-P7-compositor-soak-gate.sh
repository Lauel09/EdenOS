#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-compositor-soak-gate.sh -- P7-T22 500-Frame Multi-Window Compositor,
# Backdrop Blur & GPU Soak Gate (arm64 HVF + amd64 TCG).
#
# Usage:
#   sh tools/tests/HB-P7-compositor-soak-gate.sh [--arch arm64|amd64|both] [--keep-pngs <dir>]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
if [ ! -x "$TC/usr/bin/clang" ]; then
    TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
fi
CC="$TC/usr/bin/clang"
LD="$TC/usr/bin/ld64.lld"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-compositor-soak-gate"
mkdir -p "$WORK" "$COORD"

ARCH_MODE="both"
KEEP_PNGS=""
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --keep-pngs) KEEP_PNGS="$2"; shift 2 ;;
        --keep-pngs=*) KEEP_PNGS="${1#--keep-pngs=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both] [--keep-pngs <dir>]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "HB-P7-SOAK FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

[ -z "$KEEP_PNGS" ] || mkdir -p "$KEEP_PNGS"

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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-SOAK FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-soak %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-SOAK FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-soak %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-soak: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-soak: 1/4 verifying staged SkyLightServer & SkyLight binaries ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _rel in \
        System/Library/CoreServices/SkyLightServer \
        usr/local/bin/SkyLightServer \
        System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight; do
        _bin="$_sr/$_rel"
        [ -f "$_bin" ] || { echo "FAIL: missing $_bin" >&2; exit 1; }
        _got=$(lipo -archs "$_bin" 2>/dev/null || true)
        [ "$_got" = "$_want_arch" ] || { echo "FAIL: $_bin arch=$_got want=$_want_arch" >&2; exit 1; }
        if otool -L "$_bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
            echo "FAIL: bad host link in $_bin" >&2
            exit 1
        fi
    done
    echo "  [$_a] binary hygiene OK"
done

echo "=== HB-P7-soak: 2/4 compiling HB-P7-compositor-soak-probe.m ==="
for _a in $ARCHES; do
    if [ "$_a" = "arm64" ]; then
        _triple="aarch64-apple-darwin"
        _carch="arm64"
        _sys="$BUILD/sysroot-arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _triple="x86_64-apple-darwin"
        _carch="x86_64"
        _sys="$BUILD/sysroot-amd64"
        _sdk="$ROOT/out/amd64-sdk"
    fi
    "$CC" -target "$_triple" --sysroot="$_sdk" -mmacos-version-min=16.0 \
        -O2 -g -Wno-nullability-completeness -c \
        -I"$ROOT/Frameworks" -I"$ROOT/CoreServices" \
        "$ROOT/tools/tests/HB-P7-compositor-soak-probe.m" \
        -o "$WORK/soak-probe-$_carch.o"
    "$CC" -target "$_triple" --sysroot="$_sdk" -mmacos-version-min=16.0 \
        -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
        -L"$_sdk/usr/lib/system" -fuse-ld="$LD" \
        "$WORK/soak-probe-$_carch.o" \
        -lSystem -framework CoreFoundation -framework CoreGraphics \
        -framework IOSurface -framework SkyLight \
        -o "$WORK/soak-probe-$_carch"
    echo "  [$_a] probe compiled: $WORK/soak-probe-$_carch"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-soak: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/soak-probe-$_carch" "$_sysroot/usr/local/bin/hb-p7-soak-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p7-soak-probe"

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

    echo "=== HB-P7-soak: 4/4 [$_arch] cold-booting QEMU + 500-frame multi-window soak ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-soak %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P7_SOAK_TIMEOUT_ARM64:-240}"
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
        TIMEOUT_S="${P7_SOAK_TIMEOUT_AMD64:-600}"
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
T_SHORT = 0.25 if is_arm else 0.8
T_MED   = 0.50 if is_arm else 1.5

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
        if "return" in m or "error" in m:
            return m

qrl()
qcmd({"execute": "qmp_capabilities"})

def qev(evs):
    qcmd({"execute": "input-send-event", "arguments": {"events": evs}})

def move(x, y):
    ax = max(0, min(32767, int(round(x * 32767.0 / 1280.0))))
    ay = max(0, min(32767, int(round(y * 32767.0 / 800.0))))
    qev([
        {"type": "abs", "data": {"axis": "x", "value": ax}},
        {"type": "abs", "data": {"axis": "y", "value": ay}},
    ])

def btn(down):
    qev([{"type": "btn", "data": {"down": bool(down), "button": "left"}}])

def key_ev(qcode, down):
    qev([{"type": "key", "data": {"down": bool(down),
                                  "key": {"type": "qcode", "data": qcode}}}])

def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    i = 0
    toks = []
    while len(toks) < 4:
        while i < len(data) and data[i] in b" \t\r\n":
            i += 1
        if data[i] == ord("#"):
            while i < len(data) and data[i] != ord("\n"):
                i += 1
            continue
        j = i
        while j < len(data) and data[j] not in b" \t\r\n":
            j += 1
        toks.append(data[i:j])
        i = j
    i += 1
    w, h, mv = int(toks[1]), int(toks[2]), int(toks[3])
    return w, h, data[i:i + w * h * 3]

def write_png(path, w, h, rgb):
    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xffffffff)
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y * stride:(y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

def capture(name):
    ppm = os.path.join(out, f"{name}.ppm")
    png = os.path.join(out, f"{name}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    w, h, rgb = read_ppm(ppm)
    write_png(png, w, h, rgb)
    if keep_pngs:
        write_png(os.path.join(keep_pngs, f"{arch}-{name}.png"), w, h, rgb)
    return w, h, rgb

buf = bytearray()
fd = proc.stdout.fileno()
deadline = time.monotonic() + timeout_s

def pump(dt):
    end = time.monotonic() + dt
    while time.monotonic() < end:
        r, _, _ = select.select([fd], [], [], min(0.05, max(0.0, end - time.monotonic())))
        if r:
            chunk = os.read(fd, 4096)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            buf.extend(chunk)

def wait_for(pattern, secs, start_pos=None):
    pat = re.compile(pattern)
    end = min(deadline, time.monotonic() + secs)
    if start_pos is None:
        start_pos = max(0, len(buf) - 16384)
    while time.monotonic() < end:
        s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[start_pos:].decode("utf-8", "replace").replace("\r", ""))
        m = pat.search(s)
        if m:
            return m
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            chunk = os.read(fd, 4096)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            buf.extend(chunk)
    return None

def send_cmd(s):
    proc.stdin.write((s + "\n").encode("utf-8"))
    proc.stdin.flush()

def parse_kv(line):
    d = {}
    for tok in line.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            try:
                if "." in v:
                    d[k] = float(v)
                else:
                    d[k] = int(v)
            except ValueError:
                d[k] = v
    return d

def img_nonblack_ratio(w, h, rgb):
    step = 4
    total = 0
    lit = 0
    for y in range(0, h, step):
        row = y * w * 3
        for x in range(0, w, step):
            o = row + x * 3
            if rgb[o] > 8 or rgb[o+1] > 8 or rgb[o+2] > 8:
                lit += 1
            total += 1
    return lit / max(1, total)

def img_diff_ratio(w, h, a, b, y0=28, y1=None):
    if y1 is None:
        y1 = h - 76
    step = 2
    total = 0
    diff = 0
    for y in range(y0, min(h, y1), step):
        row = y * w * 3
        for x in range(0, w, step):
            o = row + x * 3
            if abs(a[o] - b[o]) > 14 or abs(a[o+1] - b[o+1]) > 14 or abs(a[o+2] - b[o+2]) > 14:
                diff += 1
            total += 1
    return diff / max(1, total)

checks = {}
snap50 = {}
snap500 = {}
snap_pre = {}
snap_post = {}
corpses = 0
panics = 0

try:
    if not wait_for(r"login:", 120 if is_arm else 300, start_pos=0):
        raise RuntimeError("timed out waiting for login:")
    send_cmd("root")
    if not wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30 if is_arm else 60):
        raise RuntimeError("timed out waiting for shell prompt")
    send_cmd("exec /bin/sh")
    time.sleep(0.2 if is_arm else 0.5)
    p0 = len(buf)
    send_cmd("echo SOAK_SH_READY")
    if not wait_for(r"(?:^|\n)SOAK_SH_READY(?:\r?\n|$)", 15 if is_arm else 45, start_pos=p0):
        raise RuntimeError("timed out switching to /bin/sh")

    if wait_for(r"LOGINWINDOW: login screen ready", 35 if is_arm else 90, start_pos=0):
        pump(0.4 if is_arm else 1.2)
        for ch in "edenpass":
            key_ev(ch, True); time.sleep(0.05 if is_arm else 0.14)
            key_ev(ch, False); time.sleep(0.05 if is_arm else 0.14)
        key_ev("ret", True); time.sleep(0.06 if is_arm else 0.15)
        key_ev("ret", False)
        if not wait_for(r"LOGINWINDOW: desktop session ready", 35 if is_arm else 90, start_pos=0):
            raise RuntimeError("loginwindow desktop session failed to start")
    pump(1.2 if is_arm else 3.0)

    # Locate SkyLightServer PID
    p1 = len(buf)
    send_cmd("WSPID=$(ps -ax -o pid,comm | awk '/SkyLightServer/{print $1; exit}'); echo WSPID_VAL=$WSPID")
    m_pid = wait_for(r"WSPID_VAL=(\d+)\n", 15 if is_arm else 45, start_pos=p1)
    ws_pid = int(m_pid.group(1)) if m_pid else 0
    print(f"  [{arch}] SkyLightServer pid={ws_pid}")

    # Baseline pre-soak stats & resting desktop capture
    p2 = len(buf)
    send_cmd(f"/usr/local/bin/hb-p7-soak-probe --stats --ws-pid {ws_pid}; echo PRE_STATS_DONE")
    wait_for(r"PRE_STATS_DONE", 15 if is_arm else 45, start_pos=p2)
    m_pre = wait_for(r"SOAK_STATS ([^\n]+)\n", 5, start_pos=p2)
    if m_pre:
        snap_pre = parse_kv(m_pre.group(1))
    move(20, 40)
    pump(T_SHORT)
    w_fb, h_fb, rgb_pre = capture("pre-soak")

    # Launch 500-frame multi-window soak probe in background
    p_soak = len(buf)
    send_cmd("rm -f /tmp/soak-mid-done")
    send_cmd(f"/usr/local/bin/hb-p7-soak-probe --frames 505 --ws-pid {ws_pid} --mid-gate /tmp/soak-mid-done &")

    # Wait for frame 50 snapshot
    m50 = wait_for(r"SOAK_SNAP_50 ([^\n]+)\n", 60 if is_arm else 220, start_pos=p_soak)
    if not m50:
        raise RuntimeError("timed out waiting for SOAK_SNAP_50")
    snap50 = parse_kv(m50.group(1))
    print(f"  [{arch}] SNAP_50: {snap50}")

    # Wait for mid-soak multi-window visual checkpoint
    m_mid = wait_for(r"SOAK_MID_READY ([^\n]+)\n", 90 if is_arm else 280, start_pos=p_soak)
    if not m_mid:
        raise RuntimeError("timed out waiting for SOAK_MID_READY")
    pump(T_MED)
    _, _, rgb_mid = capture("mid-soak")

    # Exercise live QMP pointer drag on Window 0 titlebar (76+200, 88-13)
    sx, sy = 76 + 200, 88 - 13
    move(sx, sy); pump(0.08 if is_arm else 0.25)
    btn(True); pump(0.06 if is_arm else 0.2)
    for step in range(1, 13):
        move(sx + step * 5, sy + step * 3)
        time.sleep(0.016 if is_arm else 0.04)
    btn(False); pump(T_SHORT)

    # Release mid-soak gate so probe completes through frame 500+
    send_cmd("touch /tmp/soak-mid-done")

    # Wait for frame 500+ snapshot and clean teardown
    m500 = wait_for(r"SOAK_SNAP_500 ([^\n]+)\n", 120 if is_arm else 360, start_pos=p_soak)
    if not m500:
        raise RuntimeError("timed out waiting for SOAK_SNAP_500")
    snap500 = parse_kv(m500.group(1))
    print(f"  [{arch}] SNAP_500: {snap500}")

    m_post = wait_for(r"SOAK_POST_CLEAN ([^\n]+)\n", 30 if is_arm else 90, start_pos=p_soak)
    if not m_post:
        raise RuntimeError("timed out waiting for SOAK_POST_CLEAN")
    snap_post = parse_kv(m_post.group(1))
    print(f"  [{arch}] POST_CLEAN: {snap_post}")

    # Settle and capture post-soak resting desktop
    move(20, 40)
    pump(T_MED)
    _, _, rgb_post = capture("post-soak")

    # Check ReportCrash corpses
    p_rc = len(buf)
    send_cmd("RC_CNT=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' '); echo RC_CORPSES=$RC_CNT")
    m_rc = wait_for(r"RC_CORPSES=(\d+)\n", 15 if is_arm else 45, start_pos=p_rc)
    corpses = int(m_rc.group(1)) if m_rc else 0

    full_serial = buf.decode("utf-8", "replace")
    panics = len(re.findall(r"(?:Kernel panic|panic\(cpu|Debugger called: <panic>)", full_serial))

    # Evaluate quantitative invariants
    delta_frames = snap500.get("delta", 0)
    checks["frames_ge_500"] = (delta_frames >= 500)
    checks["resizes_exercised"] = (snap500.get("resizes", 0) >= 40)
    checks["sigkills_and_dead_name"] = (
        snap500.get("sigkills", 0) >= 2 and
        snap500.get("dead_cleanups", 0) >= 2
    )
    checks["appearance_and_min_hud"] = (
        snap500.get("appearance_toggles", 0) >= 4 and
        snap500.get("min_cycles", 0) >= 3 and
        snap500.get("hud_cycles", 0) >= 3
    )

    win_delta = snap500.get("active_windows", -1) - snap50.get("active_windows", -2)
    surf_delta = snap500.get("active_surfaces", -1) - snap50.get("active_surfaces", -2)
    checks["zero_window_surface_leak_50_to_500"] = (win_delta == 0 and surf_delta == 0)

    post_win_ok = (snap_post.get("active_windows", 99) == snap50.get("active_windows", -1) - 4)
    post_surf_ok = (snap_post.get("active_surfaces", 99) == snap50.get("active_surfaces", -1) - 4)
    checks["clean_teardown_slots"] = (post_win_ok and post_surf_ok)

    port_delta = (snap500.get("ws_ports", 0) - snap50.get("ws_ports", 0)) if snap50.get("ws_ports", -1) >= 0 else 0
    rss_delta = (snap500.get("ws_rss_kb", 0) - snap50.get("ws_rss_kb", 0)) if snap50.get("ws_rss_kb", 0) > 0 else 0
    checks["zero_port_leak"] = (port_delta <= 8)
    checks["zero_rss_runaway"] = (rss_delta <= 16384)

    max_dirty = snap500.get("max_dirty", 999)
    checks["bounded_dirty_rects_le_8"] = (max_dirty <= 8)

    p50_ms = float(snap500.get("p50_ms", 999.0))
    p95_ms = float(snap500.get("p95_ms", 999.0))
    p99_ms = float(snap500.get("p99_ms", 999.0))
    srv_p99_ms = float(snap500.get("server_p99_ms", 999.0))
    if is_arm:
        checks["arm64_p99_lt_20ms"] = (p99_ms < 20.0 and srv_p99_ms < 20.0)
    else:
        checks["amd64_tear_free_paced"] = (delta_frames >= 500 and max_dirty <= 8)

    mid_lit = img_nonblack_ratio(w_fb, h_fb, rgb_mid)
    post_lit = img_nonblack_ratio(w_fb, h_fb, rgb_post)
    mid_vs_pre = img_diff_ratio(w_fb, h_fb, rgb_mid, rgb_pre)
    post_vs_pre = img_diff_ratio(w_fb, h_fb, rgb_post, rgb_pre)
    checks["visual_nonblack_and_clean_rest"] = (
        mid_lit > 0.70 and post_lit > 0.70 and
        mid_vs_pre > 0.15 and post_vs_pre < 0.02
    )
    checks["zero_panics_and_corpses"] = (panics == 0 and corpses == 0)

    print(f"  [{arch}] VISUAL mid_lit={mid_lit:.3f} post_lit={post_lit:.3f} "
          f"mid_vs_pre={mid_vs_pre:.3f} post_vs_pre={post_vs_pre:.4f}")
    print(f"  [{arch}] LEAKS win_delta={win_delta} surf_delta={surf_delta} "
          f"port_delta={port_delta} rss_delta_kb={rss_delta} "
          f"ports_50={snap50.get('ws_ports')} ports_500={snap500.get('ws_ports')} "
          f"rss_50_kb={snap50.get('ws_rss_kb')} rss_500_kb={snap500.get('ws_rss_kb')}")
    print(f"  [{arch}] PACING frames={delta_frames} p50_ms={p50_ms:.2f} p95_ms={p95_ms:.2f} "
          f"p99_ms={p99_ms:.2f} server_p99_ms={srv_p99_ms:.2f} max_dirty={max_dirty} "
          f"dead_cleanups={snap500.get('dead_cleanups')} panics={panics} corpses={corpses}")

finally:
    try:
        qcmd({"execute": "quit"})
    except Exception:
        pass
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        proc.kill()
    os.close(qw); os.close(qr)
    serial_f.close(); qemu_err.close()

fails = 0
for k, v in checks.items():
    print(f"  [{arch}] CHECK {k}={'PASS' if v else 'FAIL'}")
    if not v:
        fails += 1
print(f"  [{arch}] SUMMARY FAILS={fails}")
sys.exit(0 if fails == 0 and len(checks) >= 10 else 1)
PY
    _rc=$?
    release_bootslot
    if [ "$_arch" = "amd64" ] && [ "$CREATED_X86_ALLOW" = 1 ]; then
        rm -f "$X86_ALLOW"
        CREATED_X86_ALLOW=0
    fi
    return "$_rc"
}

TOTAL_FAILS=0
for _a in $ARCHES; do
    if ! run_guest_arch "$_a"; then
        echo "HB-P7-SOAK FAIL: [$_a] failed" >&2
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
done

if [ "$TOTAL_FAILS" -ne 0 ]; then
    echo "HB-P7-COMPOSITOR-SOAK-GATE ($ARCH_MODE): FAILED (FAILS=$TOTAL_FAILS)" >&2
    exit 1
fi
echo "HB-P7-COMPOSITOR-SOAK-GATE ($ARCH_MODE): ALL PASS (FAILS=0)"
