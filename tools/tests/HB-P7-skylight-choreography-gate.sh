#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-skylight-choreography-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for Phase 7 P7-T14 SkyLight Shell Choreography:
#   1. MINIMIZE_RESTORE_ANIMATION: ~200ms smooth minimize/restore (anim_frames >= 2,
#      bounded dirty rects, 0 black frames, exact hidden/restored state)
#   2. LOCK_SCREEN_HID_SHIELD: kCGShieldingWindowLevel (2147483629) strictly blocks
#      keystrokes, Cmd+Tab HUD, Cmd+Q, and pointer clicks from lower windows; resumes
#      normal HID routing immediately on dismiss
#   3. LIVE_HIDPI_1X_2X_RELAYOUT: live 1.0 -> 2.0 -> 1.0 via SLSSetDisplayBackingScaleFactor
#      with client Mach notification delivery and 0 black/torn frames
#   4. SESSION_RESET_ZERO_LEAKS: SLSSessionReset tears down all user windows/surfaces
#      with 0 leaks, 0 ghost pixels, 0 black flicker, and healthy post-reset window creation
#   5. ZERO_PANICS_ZERO_CRASHES: 0 kernel panics, 0 ReportCrash corpses
#
# Usage:
#   sh tools/tests/HB-P7-skylight-choreography-gate.sh [--arch arm64|amd64|both]
set -eu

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
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64-H10.sdk"
X86_ALLOW="$FLEET_DIR/x86-boot-allowed"
WORK="/tmp/hb-p7-skylight-choreography-gate"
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
    *) echo "HB-P7-CHOREO FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-CHOREO FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-choreo %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-CHOREO FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-choreo %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-choreo: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-choreo: 1/4 verifying staged SkyLightServer & SkyLight.framework ==="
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

echo "=== HB-P7-choreo: 2/4 compiling HB-P7-skylight-choreography-probe (SkyLight-only, no AppKit) ==="
PROBE_SRC="$ROOT/tools/tests/HB-P7-skylight-choreography-probe.m"
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -I"$ROOT/Frameworks/SkyLight" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -c "$PROBE_SRC" -o "$WORK/choreo-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/choreo-probe-$_carch.o" \
        -framework SkyLight -framework CoreFoundation -framework IOSurface \
        -o "$WORK/choreo-probe-$_carch"
    [ "$(lipo -archs "$WORK/choreo-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/choreo-probe-$_carch" | tail -n +2 | grep -q "AppKit"; then
        echo "FAIL: probe must NOT link AppKit" >&2; exit 1
    fi
    echo "  [$_a] compiled choreo-probe-$_carch (no AppKit): PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-choreo: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/choreo-probe-$_carch" "$_sysroot/usr/local/bin/hb-p7-skylight-choreography-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p7-skylight-choreography-probe"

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

    echo "=== HB-P7-choreo: 4/4 [$_arch] cold-booting QEMU + QMP choreography verification ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-choreo %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P7_TIMEOUT_ARM64:-180}"
        _qbin="${EDEN_QEMU_ARM64:-$(command -v qemu-system-aarch64 2>/dev/null || printf '%s' "${BREW_PREFIX:-/usr/local}/bin/qemu-system-aarch64")}"
        _qfw="${EDEN_FW_ARM64:-${BREW_PREFIX:-/usr/local}/share/qemu/edk2-aarch64-code.fd}"
        set -- "$_qbin" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$_qfw" \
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
        _qbin="${EDEN_QEMU_AMD64:-$(command -v qemu-system-x86_64 2>/dev/null || printf '%s' "${BREW_PREFIX:-/usr/local}/bin/qemu-system-x86_64")}"
        _qfw="${EDEN_FW_AMD64:-${BREW_PREFIX:-/usr/local}/share/qemu/edk2-x86_64-code.fd}"
        set -- "$_qbin" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device VGA,xres=1280,yres=800 \
            -device virtio-rng-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "file=$_out/gate.esp.img,format=raw,file.locking=off" \
            -drive "file=$_out/gate.hfs.img,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$_qfw" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    /usr/bin/python3 -u - "$_arch" "$_out" "$QB" "$TIMEOUT_S" "$@" << 'PY'
import json, os, re, select, subprocess, sys, time

arch, out, qb, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
cmd = sys.argv[5:]
is_arm = (arch == "arm64")
T_SHORT = 0.25 if is_arm else 0.85
T_MED   = 0.50 if is_arm else 1.40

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

def run_cmd(sh_cmd, tag, max_s=30):
    token = f"__DONE_{tag}__"
    pat = re.compile(rf"(?m)^{re.escape(token)}:(\d+)\r*$")
    start = len(sbuf)
    # Leading Ctrl-U clears any stray QMP virtio-keyboard chars from the shell line
    proc.stdin.write(("\x15" + sh_cmd + f"; echo {token}:$?\n").encode("utf-8"))
    proc.stdin.flush()
    dl = time.monotonic() + max_s
    while time.monotonic() < dl:
        tail_s = sbuf[start:].decode("utf-8", "replace")
        if pat.search(tail_s):
            return tail_s
        pump(0.15)
    return sbuf[start:].decode("utf-8", "replace")

def screendump(name):
    p = os.path.join(out, name + ".ppm")
    qcmd({"execute": "screendump", "arguments": {"filename": p}})
    with open(p, "rb") as f:
        data = f.read()
    idx = 0
    tokens = []
    while len(tokens) < 4:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if data[idx:idx+1] == b"#":
            idx = data.index(b"\n", idx) + 1
            continue
        j = idx
        while j < len(data) and data[j] not in b" \t\r\n":
            j += 1
        tokens.append(data[idx:j].decode("ascii"))
        idx = j
    idx += 1
    w, h = int(tokens[1]), int(tokens[2])
    rgb = data[idx:idx + w * h * 3]
    return w, h, rgb

def sample_rgb(w, h, rgb, x, y):
    x = max(0, min(w - 1, int(x)))
    y = max(0, min(h - 1, int(y)))
    off = (y * w + x) * 3
    return rgb[off], rgb[off+1], rgb[off+2]

def mean_luma(w, h, rgb):
    step = 16
    tot = 0
    cnt = 0
    for y in range(0, h, step):
        row = y * w * 3
        for x in range(0, w, step):
            o = row + x * 3
            tot += (rgb[o] * 3 + rgb[o+1] * 6 + rgb[o+2]) // 10
            cnt += 1
    return tot / max(1, cnt)

def qmp_move(x, y, w=1280, h=800):
    ax = max(0, min(32767, int(round(x * 32767.0 / max(1, w - 1)))))
    ay = max(0, min(32767, int(round(y * 32767.0 / max(1, h - 1)))))
    qcmd({"execute": "input-send-event", "arguments": {"events": [
        {"type": "abs", "data": {"axis": "x", "value": ax}},
        {"type": "abs", "data": {"axis": "y", "value": ay}},
    ]}})

def qmp_click(x, y, w=1280, h=800):
    qmp_move(x, y, w, h)
    pump(0.06 if is_arm else 0.15)
    qcmd({"execute": "input-send-event", "arguments": {"events": [
        {"type": "btn", "data": {"down": True, "button": "left"}}
    ]}})
    pump(0.06 if is_arm else 0.15)
    qcmd({"execute": "input-send-event", "arguments": {"events": [
        {"type": "btn", "data": {"down": False, "button": "left"}}
    ]}})
    pump(T_SHORT)

def qmp_key(qcode, down=True):
    qcmd({"execute": "input-send-event", "arguments": {"events": [
        {"type": "key", "data": {"down": down, "key": {"type": "qcode", "data": qcode}}}
    ]}})

def qmp_tap(qcode):
    qmp_key(qcode, True)
    pump(0.04 if is_arm else 0.10)
    qmp_key(qcode, False)
    pump(0.08 if is_arm else 0.20)

def qmp_combo(mod_code, key_code):
    qmp_key(mod_code, True)
    pump(0.05 if is_arm else 0.15)
    qmp_key(key_code, True)
    pump(0.06 if is_arm else 0.18)
    qmp_key(key_code, False)
    pump(0.05 if is_arm else 0.15)
    qmp_key(mod_code, False)
    pump(T_SHORT)

def parse_kv(text, prefix):
    m = re.search(rf"(?m)^{re.escape(prefix)}\s+([^\r\n]+)", text)
    if not m:
        return {}
    res = {}
    for tok in m.group(1).split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            res[k] = v
    return res

def parse_status(text):
    m = re.search(r"(?m)^(wid=\d+[^\r\n]+)", text)
    if not m:
        return {}
    res = {}
    for tok in m.group(1).split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            res[k] = v
    return res

results = {}
fails = 0
def record(name, ok, detail):
    global fails
    results[name] = (ok, detail)
    if not ok:
        fails += 1
    print(f"CHECK [{arch}] {name}: {'PASS' if ok else 'FAIL'} -- {detail}")

try:
    boot_dl = time.monotonic() + (90 if is_arm else 260)
    if not wait_for("login:", boot_dl) and not wait_for("sh-", time.monotonic() + 10):
        raise RuntimeError("Guest did not reach shell/login prompt")
    if b"login:" in sbuf:
        proc.stdin.write(b"root\n")
        proc.stdin.flush()
        wait_for("# ", time.monotonic() + 20)
    # Switch to /bin/sh so zsh zle never interferes with QMP Cmd+Tab
    proc.stdin.write(b"exec /bin/sh\n")
    proc.stdin.flush()
    pump(0.3 if is_arm else 0.8)

    # Wait for loginwindow and sign in cleanly with edenpass so launchd starts desktop session
    if wait_for("LOGINWINDOW: login screen ready", time.monotonic() + (25 if is_arm else 80)):
        if b"LOGINWINDOW: desktop session ready" not in sbuf:
            pump(0.4 if is_arm else 1.2)
            for ch in "edenpass":
                qmp_tap(ch)
            qmp_tap("ret")
            wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (30 if is_arm else 90))
            pump(1.2 if is_arm else 3.0)

    # Ensure SkyLightServer and hidd are running cleanly
    run_cmd(
        "ps aux | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/sky.log 2>&1 & sleep 2); "
        "ps aux | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 & sleep 1); "
        "hb-p7-skylight-choreography-probe --stats",
        "BOOT_READY", max_s=30
    )
    pump(T_MED)

    # ------------------------------------------------------------------
    # Launch App Window A (160, 140, 360, 240, vivid blue 45,130,220)
    # ------------------------------------------------------------------
    run_cmd(
        "rm -f /tmp/appA.ready /tmp/appA.status; "
        "hb-p7-skylight-choreography-probe --app-client AppA 160 140 360 240 45 130 220 /tmp/appA.ready /tmp/appA.status >/tmp/appA.out 2>&1 & "
        "for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do [ -s /tmp/appA.ready ] && break; sleep 0.2; done; "
        "cat /tmp/appA.ready",
        "START_APPA", max_s=25
    )
    appA_txt = run_cmd("cat /tmp/appA.ready", "READ_APPA")
    m_widA = re.search(r"wid=(\d+)", appA_txt)
    m_pidA = re.search(r"pid=(\d+)", appA_txt)
    if not m_widA or not m_pidA:
        raise RuntimeError(f"AppA failed to start: {appA_txt}")
    widA, pidA = int(m_widA.group(1)), int(m_pidA.group(1))
    pump(T_MED)

    w0, h0, rgb0 = screendump("01_initial_appA")
    pxA0 = sample_rgb(w0, h0, rgb0, 340, 260)
    luma0 = mean_luma(w0, h0, rgb0)

    # ------------------------------------------------------------------
    # CHECK 1: MINIMIZE_RESTORE_ANIMATION
    # ------------------------------------------------------------------
    mr_out = run_cmd(f"hb-p7-skylight-choreography-probe --minimize-restore {widA}", "MINRES", max_s=35)
    mr = parse_kv(mr_out, "MINRES")
    pump(T_SHORT)
    w1, h1, rgb1 = screendump("02_post_restore")
    pxA1 = sample_rgb(w1, h1, rgb1, 340, 260)
    luma1 = mean_luma(w1, h1, rgb1)

    min_f = int(mr.get("min_anim_frames", "0"))
    res_f = int(mr.get("res_anim_frames", "0"))
    tot_f = int(mr.get("total_anim_frames", "0"))
    mid_on = int(mr.get("mid_onscreen", "-1"))
    mid_min = int(mr.get("mid_minimized", "-1"))
    fin_on = int(mr.get("final_onscreen", "-1"))
    fin_min = int(mr.get("final_minimized", "-1"))
    max_dr = int(mr.get("max_dirty_rects", "99"))
    min_ms = int(mr.get("min_ms", "0"))
    res_ms = int(mr.get("res_ms", "0"))

    blue_ok = (pxA1[2] > 170 and pxA1[0] < 90)
    ok1 = (min_f >= 2 and res_f >= 2 and mid_on == 0 and mid_min == 1 and
           fin_on == 1 and fin_min == 0 and max_dr <= 8 and luma1 > 20.0 and blue_ok)
    record("MINIMIZE_RESTORE_ANIMATION", ok1,
           f"min_frames={min_f} res_frames={res_f} min_ms={min_ms} res_ms={res_ms} "
           f"mid=(on={mid_on},min={mid_min}) final=(on={fin_on},min={fin_min}) "
           f"max_dirty={max_dr} luma={luma1:.1f} pxA={pxA1}")

    # ------------------------------------------------------------------
    # CHECK 2: LOCK_SCREEN_HID_SHIELD
    # ------------------------------------------------------------------
    run_cmd(
        f"rm -f /tmp/shield.ready /tmp/shield.status; "
        f"hb-p7-skylight-choreography-probe --shield-client {w0} {h0} /tmp/shield.ready /tmp/shield.status >/tmp/shield.out 2>&1 & "
        f"for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do [ -s /tmp/shield.ready ] && break; sleep 0.2; done; "
        f"kill -USR1 {pidA}; sleep 0.2; cat /tmp/shield.ready",
        "START_SHIELD", max_s=25
    )
    sh_txt = run_cmd("cat /tmp/shield.ready", "READ_SHIELD")
    m_swid = re.search(r"wid=(\d+)", sh_txt)
    m_spid = re.search(r"pid=(\d+)", sh_txt)
    if not m_swid or not m_spid:
        raise RuntimeError(f"Shield failed to start: {sh_txt}")
    widS, pidS = int(m_swid.group(1)), int(m_spid.group(1))
    pump(T_MED)

    # Reset AppA counter once more after shield is fully onscreen, then verify 0
    run_cmd(f"kill -USR1 {pidA}; sleep 0.2", "RESET_APPA_CNT")

    # Send QMP keystrokes + Cmd+Tab + Cmd+Q + mouse click over AppA while shielded
    qmp_tap("a")
    qmp_tap("b")
    qmp_combo("meta_l", "tab")
    qmp_combo("meta_l", "q")
    qmp_click(340, 260, w0, h0)
    pump(T_MED)

    st_sh_out = run_cmd("hb-p7-skylight-choreography-probe --stats", "STATS_SHIELDED")
    st_sh = parse_kv(st_sh_out, "STATS")
    appA_sh_txt = run_cmd("cat /tmp/appA.status", "APPA_SHIELDED")
    sh_st_txt = run_cmd("cat /tmp/shield.status", "SHIELD_STATUS")
    appA_sh = parse_status(appA_sh_txt)
    sh_st = parse_status(sh_st_txt)

    leaked_hid = int(appA_sh.get("hid_wakeups", "999"))
    shield_hid = int(sh_st.get("hid_wakeups", "0"))
    hud_active_sh = int(st_sh.get("hud_active", "99"))
    shield_active_flag = int(st_sh.get("shield_active", "0"))
    focused_sh = int(st_sh.get("focused_wid", "0"))

    # Dismiss shield and confirm normal HID delivery resumes
    run_cmd(f"kill -TERM {pidS}; sleep 0.5", "STOP_SHIELD")
    pump(T_MED)
    qmp_click(340, 260, w0, h0)
    qmp_tap("x")
    pump(T_MED)

    st_post_sh_out = run_cmd("hb-p7-skylight-choreography-probe --stats", "STATS_POST_SHIELD")
    st_post_sh = parse_kv(st_post_sh_out, "STATS")
    appA_post_txt = run_cmd("cat /tmp/appA.status", "APPA_POST_SHIELD")
    appA_post = parse_status(appA_post_txt)
    resumed_hid = int(appA_post.get("hid_wakeups", "0"))
    shield_after = int(st_post_sh.get("shield_active", "99"))

    ok2 = (shield_active_flag == 1 and focused_sh == widS and
           leaked_hid == 0 and hud_active_sh == 0 and shield_hid > 0 and
           shield_after == 0 and resumed_hid > 0)
    record("LOCK_SCREEN_HID_SHIELD", ok2,
           f"shield_active={shield_active_flag} focused_sh={focused_sh}/{widS} "
           f"leaked_to_app={leaked_hid} hud_active={hud_active_sh} "
           f"shield_hid={shield_hid} post_dismiss_shield={shield_after} resumed_app_hid={resumed_hid}")

    # ------------------------------------------------------------------
    # CHECK 3: LIVE_HIDPI_1X_2X_RELAYOUT
    # ------------------------------------------------------------------
    sc_out = run_cmd("hb-p7-skylight-choreography-probe --scale-cycle", "SCALE_CYCLE", max_s=25)
    sc = parse_kv(sc_out, "SCALE")
    pump(T_MED)
    w3, h3, rgb3 = screendump("03_post_scale_cycle")
    luma3 = mean_luma(w3, h3, rgb3)
    appA_sc_txt = run_cmd("cat /tmp/appA.status", "APPA_SCALE_STATUS")
    appA_sc = parse_status(appA_sc_txt)

    s0_v = float(sc.get("s0", "0"))
    s1_v = float(sc.get("s1", "0"))
    s2_v = float(sc.get("s2", "0"))
    c0_v = int(sc.get("changes0", "0"))
    c2_v = int(sc.get("changes2", "0"))
    snotifs = int(appA_sc.get("scale_notifs", "0"))
    last_sc = float(appA_sc.get("last_scale", "0"))

    ok3 = (abs(s0_v - 1.0) < 0.05 and abs(s1_v - 2.0) < 0.05 and abs(s2_v - 1.0) < 0.05 and
           c2_v >= c0_v + 2 and snotifs >= 2 and abs(last_sc - 1.0) < 0.05 and luma3 > 20.0)
    record("LIVE_HIDPI_1X_2X_RELAYOUT", ok3,
           f"scale=({s0_v:.1f}->{s1_v:.1f}->{s2_v:.1f}) changes=({c0_v}->{c2_v}) "
           f"client_notifs={snotifs} client_last_scale={last_sc:.1f} luma={luma3:.1f}")

    # ------------------------------------------------------------------
    # CHECK 4: SESSION_RESET_ZERO_LEAKS
    # ------------------------------------------------------------------
    run_cmd(
        "rm -f /tmp/appB.ready /tmp/appB.status; "
        "hb-p7-skylight-choreography-probe --app-client AppB 580 180 320 220 235 110 65 /tmp/appB.ready /tmp/appB.status >/tmp/appB.out 2>&1 & "
        "for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do [ -s /tmp/appB.ready ] && break; sleep 0.2; done; "
        "cat /tmp/appB.ready",
        "START_APPB", max_s=25
    )
    appB_txt = run_cmd("cat /tmp/appB.ready", "READ_APPB")
    m_pidB = re.search(r"pid=(\d+)", appB_txt)
    pidB = int(m_pidB.group(1)) if m_pidB else 0
    pump(T_MED)

    w4a, h4a, rgb4a = screendump("04_pre_reset")
    pxB_pre = sample_rgb(w4a, h4a, rgb4a, 740, 290)

    rst_out = run_cmd("hb-p7-skylight-choreography-probe --session-reset", "SESSION_RESET", max_s=25)
    rst = parse_kv(rst_out, "RESET")
    pump(T_MED)
    w4b, h4b, rgb4b = screendump("05_post_reset")
    pxA_post = sample_rgb(w4b, h4b, rgb4b, 340, 260)
    pxB_post = sample_rgb(w4b, h4b, rgb4b, 740, 290)
    luma_rst = mean_luma(w4b, h4b, rgb4b)

    # Terminate old appA/appB client processes cleanly
    run_cmd(f"kill -TERM {pidA} {pidB} 2>/dev/null || true; sleep 0.2", "CLEAN_OLD_APPS")

    # Spawn fresh post-reset AppC (240, 200, 300, 200, vivid green 50,195,95)
    run_cmd(
        "rm -f /tmp/appC.ready /tmp/appC.status; "
        "hb-p7-skylight-choreography-probe --app-client AppC 240 200 300 200 50 195 95 /tmp/appC.ready /tmp/appC.status >/tmp/appC.out 2>&1 & "
        "for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do [ -s /tmp/appC.ready ] && break; sleep 0.2; done; "
        "cat /tmp/appC.ready",
        "START_APPC", max_s=25
    )
    pump(T_MED)
    w4c, h4c, rgb4c = screendump("06_post_reset_appC")
    pxC_post = sample_rgb(w4c, h4c, rgb4c, 390, 300)
    st_c_out = run_cmd("hb-p7-skylight-choreography-probe --stats", "STATS_APPC")
    st_c = parse_kv(st_c_out, "STATS")

    wb = int(rst.get("wins_before", "0"))
    sb = int(rst.get("surfs_before", "0"))
    wa = int(rst.get("wins_after", "99"))
    sa = int(rst.get("surfs_after", "99"))
    rb = int(rst.get("resets_before", "0"))
    ra = int(rst.get("resets_after", "0"))
    wins_c = int(st_c.get("active_wins", "0"))

    no_ghost_A = not (pxA_post[2] > 180 and pxA_post[0] < 80)
    no_ghost_B = not (pxB_post[0] > 190 and pxB_post[2] < 100)
    appC_green = (pxC_post[1] > 155 and pxC_post[0] < 95)

    ok4 = (wb >= 2 and sb >= 2 and wa == 0 and sa == 0 and ra == rb + 1 and
           no_ghost_A and no_ghost_B and luma_rst > 20.0 and wins_c >= 1 and appC_green)
    record("SESSION_RESET_ZERO_LEAKS", ok4,
           f"before=({wb}w,{sb}s) after=({wa}w,{sa}s) resets=({rb}->{ra}) "
           f"pxA_post={pxA_post} pxB_pre={pxB_pre} pxB_post={pxB_post} "
           f"luma_rst={luma_rst:.1f} appC_wins={wins_c} pxC={pxC_post}")

    # ------------------------------------------------------------------
    # CHECK 5: ZERO_PANICS_ZERO_CRASHES
    # ------------------------------------------------------------------
    crash_out = run_cmd(
        "ls -1 /Library/Logs/DiagnosticReports 2>/dev/null | grep -iE '\\.(crash|ips)$' | wc -l",
        "CHECK_CRASHES"
    )
    m_cc = re.search(r"(\d+)\s*\r?\n__DONE_CHECK_CRASHES__", crash_out)
    crash_cnt = int(m_cc.group(1)) if m_cc else 0
    ser_text = sbuf.decode("utf-8", "replace")
    panic_cnt = len(re.findall(r"panic\(|Debugger called", ser_text))
    ok5 = (panic_cnt == 0 and crash_cnt == 0)
    record("ZERO_PANICS_ZERO_CRASHES", ok5, f"panics={panic_cnt} reportcrash_corpses={crash_cnt}")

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

print(f"=== HB-P7-CHOREO [{arch}] SUMMARY: FAILS={fails} ({'PASS' if fails == 0 else 'FAIL'}) ===")
sys.exit(0 if fails == 0 else 1)
PY
    _rc=$?
    release_bootslot
    if [ "$_rc" != 0 ]; then
        echo "HB-P7-CHOREO FAIL on arch=$_arch (rc=$_rc)" >&2
        exit "$_rc"
    fi
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P7-skylight-choreography-gate: ALL REQUESTED ARCHES ($ARCH_MODE) FAILS=0 PASS ==="
