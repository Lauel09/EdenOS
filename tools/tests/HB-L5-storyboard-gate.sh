#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L5-storyboard-gate.sh -- Cold-boot dual-arch (arm64 + amd64) gate for
# HB-L5-storyboard-autolayout-calayer.
#
# Usage:
#   sh tools/tests/HB-L5-storyboard-gate.sh [--arch arm64|amd64|both]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
APPLE_SDK=$(xcrun --sdk macosx --show-sdk-path)
WORK="/tmp/hb-l5-storyboard-gate"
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
    *) echo "HB-L5-STORYBOARD FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"; continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L5-STORYBOARD FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-L5-storyboard %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L5-STORYBOARD FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L5-storyboard %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-L5-storyboard: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-L5-storyboard: 1/4 verifying staged frameworks (lipo + install_name + reexports) ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _rel in \
        System/Library/PrivateFrameworks/CoreAutoLayout.framework/Versions/A/CoreAutoLayout \
        System/Library/PrivateFrameworks/UIFoundation.framework/Versions/A/UIFoundation \
        System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI \
        System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore \
        System/Library/Frameworks/AppKit.framework/Versions/C/AppKit; do
        _bin="$_sr/$_rel"
        [ -f "$_bin" ] || { echo "FAIL: missing $_bin" >&2; exit 1; }
        _la=$(lipo -archs "$_bin")
        [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_bin lipo=$_la want=$_want_arch" >&2; exit 1; }
        _id=$(otool -D "$_bin" | tail -n 1)
        [ "$_id" = "/$_rel" ] || { echo "FAIL: $_bin id=$_id want=/$_rel" >&2; exit 1; }
    done
    _ak="$_sr/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    for _re in UIFoundation CoreAutoLayout Foundation ApplicationServices; do
        otool -L "$_ak" | grep -q "${_re}.*reexport" || { echo "FAIL: $_a AppKit missing reexport $_re" >&2; exit 1; }
    done
    otool -L "$_ak" | grep -q "CoreUI" || { echo "FAIL: $_a AppKit missing CoreUI link" >&2; exit 1; }
    echo "  [$_a] framework ABI/lipo/reexport check: PASS"
done

echo "=== HB-L5-storyboard: 2/4 compiling unmodified stock-SDK Cocoa app (arm64 + x86_64) & host test ==="
APP_SRC="$ROOT/tools/tests/HB-L5-storyboard-gate-app.m"
MKBUNDLE="$ROOT/tools/tests/HB-L5-storyboard-gate-mkbundle.py"
/usr/bin/clang -arch arm64 -O2 -isysroot "$APPLE_SDK" -mmacosx-version-min=11.0 -fobjc-arc \
    -framework Cocoa -framework QuartzCore -o "$WORK/app-arm64" "$APP_SRC"
/usr/bin/clang -arch x86_64 -O2 -isysroot "$APPLE_SDK" -mmacosx-version-min=11.0 -fobjc-arc \
    -framework Cocoa -framework QuartzCore -o "$WORK/app-x86_64" "$APP_SRC"
[ "$(lipo -archs "$WORK/app-arm64")" = "arm64" ]
[ "$(lipo -archs "$WORK/app-x86_64")" = "x86_64" ]

/usr/bin/python3 "$MKBUNDLE" "$WORK/app-arm64" "$WORK/HostTest.app"
HOST_LOG="$WORK/host-test.log"
GATE_HOST_SELF_TEST=1 "$WORK/HostTest.app/Contents/MacOS/HB-L5-StoryboardGate" > "$HOST_LOG" 2>&1
cat "$HOST_LOG"
for _m in "GATE_STORYBOARD_LOADED vc=GateViewController window=1" \
          "GATE_ASSETS_CAR color=1 image=1" \
          "GATE_AUTOLAYOUT" \
          "GATE_CALAYER wantsLayer=1 hasLayer=1 sublayers=1" \
          "GATE_CLICK count=1" \
          "GATE_TEXT value=eden" \
          "GATE_CLEAN_EXIT rc=0"; do
    grep -q "$_m" "$HOST_LOG" || { echo "FAIL: host self-test missing '$_m'" >&2; exit 1; }
done
echo "  [host macOS] stock-SDK app self-test: PASS"

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-L5-storyboard: 3/4 [$_arch] staging bundle & building disk image ==="
    acquire_buildlock
    /usr/bin/python3 "$MKBUNDLE" "$WORK/app-$_carch" "$_sysroot/Applications/HB-L5-StoryboardGate.app"
    [ "$(lipo -archs "$_sysroot/Applications/HB-L5-StoryboardGate.app/Contents/MacOS/HB-L5-StoryboardGate")" = "$_carch" ]

    mkdir -p "$_sysroot/usr/local/share"
    cat > "$_sysroot/usr/local/share/hb-l5-storyboard-guest.sh" << 'GUEST'
#!/bin/sh
set -u
export HOME=/tmp
LOG=/tmp/sb-app.log
: > "$LOG"
# Wait briefly for WindowServer/SkyLightServer
i=0
while [ $i -lt 15 ]; do
    ps aux 2>/dev/null | grep -qiE "SkyLightServer|WindowServer" && break
    sleep 1
    i=$((i + 1))
done
sleep 1
echo "SB-GUEST-LAUNCHING"
/Applications/HB-L5-StoryboardGate.app/Contents/MacOS/HB-L5-StoryboardGate 2>&1 &
APP_PID=$!

t=0
while kill -0 "$APP_PID" 2>/dev/null && [ $t -lt 180 ]; do
    sleep 1
    t=$((t + 1))
done

if kill -0 "$APP_PID" 2>/dev/null; then
    echo "SB-GUEST-TIMEOUT"
    kill -TERM "$APP_PID" 2>/dev/null || true
    sleep 1
    kill -KILL "$APP_PID" 2>/dev/null || true
fi
wait "$APP_PID"
RC=$?
echo "SB-GUEST-APP-RC=$RC"
sync
halt -q
GUEST
    chmod 755 "$_sysroot/usr/local/share/hb-l5-storyboard-guest.sh"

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

    echo "=== HB-L5-storyboard: 4/4 [$_arch] cold-booting QEMU + QMP verification ==="
    acquire_bootslot
    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${STORYBOARD_TIMEOUT_ARM64:-180}"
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
        TIMEOUT_S="${STORYBOARD_TIMEOUT_AMD64:-420}"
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

serial_f = open(os.path.join(out, "serial.log"), "wb")
qemu_err = open(os.path.join(out, "qemu.err"), "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qemu_err)

# Open QMP named pipes (QEMU opens .in for reading, .out for writing)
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

def click(x, y):
    move(x, y)
    time.sleep(0.08)
    qev([{"type": "btn", "data": {"down": True, "button": "left"}}])
    time.sleep(0.12)
    qev([{"type": "btn", "data": {"down": False, "button": "left"}}])

def press_key(qcode):
    qev([{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}])
    time.sleep(0.06)
    qev([{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}])

buf = bytearray()
logged_in = False
started_guest = False
clicked_btn = False
clicked_btn_at = 0.0
retried_btn = False
sent_keys = False
sent_keys_at = 0.0
retried_keys = False
btn_xy = None
fld_xy = None
done = False
ppm_path = os.path.join(out, "screen.ppm")
deadline = time.time() + timeout_s

try:
    while time.time() < deadline:
        if select.select([proc.stdout], [], [], 0.25)[0]:
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            buf.extend(chunk)
            tail = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[-16384:].decode("utf-8", "replace").replace("\r", ""))
            if not logged_in and "login:" in tail:
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                logged_in = True
            elif logged_in and not started_guest and re.search(r"(#|\$) \s*$", tail):
                proc.stdin.write(b"sh /usr/local/share/hb-l5-storyboard-guest.sh\n")
                proc.stdin.flush()
                started_guest = True
            if btn_xy is None:
                m_btn = re.search(r"GATE_CLICK_TARGET x=([0-9.-]+) y=([0-9.-]+)", tail)
                if m_btn:
                    btn_xy = (float(m_btn.group(1)), float(m_btn.group(2)))
            if fld_xy is None:
                m_fld = re.search(r"GATE_FIELD_TARGET x=([0-9.-]+) y=([0-9.-]+)", tail)
                if m_fld:
                    fld_xy = (float(m_fld.group(1)), float(m_fld.group(2)))
            if not clicked_btn and btn_xy is not None and fld_xy is not None and "GATE_RUNLOOP_READY" in tail:
                clicked_btn = True
                time.sleep(0.8 if arch == "arm64" else 2.0)
                qcmd({"execute": "screendump", "arguments": {"filename": ppm_path}})
                bx, by = btn_xy
                # Convert AppKit bottom-left screen y -> QMP top-left y (800 - by)
                click(bx, 800.0 - by)
                clicked_btn_at = time.time()
            if clicked_btn and not sent_keys and "GATE_CLICK count=" in tail:
                sent_keys = True
                time.sleep(0.5 if arch == "arm64" else 1.0)
                fx, fy = fld_xy
                click(fx, 800.0 - fy)
                time.sleep(0.5 if arch == "arm64" else 1.2)
                for k in ("e", "d", "e", "n"):
                    press_key(k)
                    time.sleep(0.15 if arch == "arm64" else 0.3)
                sent_keys_at = time.time()
            if re.search(r"SB-GUEST-APP-RC=\d+", tail):
                done = True
                time.sleep(0.5)
                break
        if clicked_btn and not sent_keys and not retried_btn and (time.time() - clicked_btn_at) > (3.0 if arch == "arm64" else 12.0):
            retried_btn = True
            bx, by = btn_xy
            click(bx, 800.0 - by)
        if sent_keys and not retried_keys and "GATE_TEXT value=" not in buf[-16384:].decode("utf-8", "replace") and (time.time() - sent_keys_at) > (4.0 if arch == "arm64" else 15.0):
            retried_keys = True
            fx, fy = fld_xy
            click(fx, 800.0 - fy)
            time.sleep(0.5 if arch == "arm64" else 1.2)
            for k in ("e", "d", "e", "n"):
                press_key(k)
                time.sleep(0.15 if arch == "arm64" else 0.3)
        if re.search(r"SB-GUEST-APP-RC=\d+", buf[-4096:].decode("utf-8", "replace")):
            done = True
            time.sleep(0.5)
            break
        if proc.poll() is not None:
            break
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

txt = buf.decode("utf-8", "replace")

# Analyze PPM screendump for non-blank CALayer rendering
ppm_ok = False
calayer_blue = 0
calayer_pink = 0
non_black = 0
if os.path.exists(ppm_path):
    raw = open(ppm_path, "rb").read()
    # Parse P6 header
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
    if len(tokens) == 4 and tokens[0] == b"P6":
        idx += 1  # single whitespace after maxval
        pix = raw[idx:]
        # Sample every pixel
        for i in range(0, len(pix) - 2, 3):
            r, g, b = pix[i], pix[i+1], pix[i+2]
            if r > 15 or g > 15 or b > 15:
                non_black += 1
            # Backing CALayer blue (0.12, 0.28, 0.78) -> ~(31, 71, 199)
            if r < 80 and g < 120 and b > 150:
                calayer_blue += 1
            # Accent sublayer pink (0.95, 0.22, 0.55) -> ~(242, 56, 140)
            if r > 190 and g < 100 and b > 90:
                calayer_pink += 1
        ppm_ok = (non_black > 5000 and (calayer_blue > 200 or calayer_pink > 200))

# Parse Auto Layout geometry
al_ok = False
m_al = re.search(
    r"GATE_AUTOLAYOUT stack=\(([^)]+)\) badge=\(([^)]+)\) btn=\(([^)]+)\) field=\(([^)]+)\) img=\(([^)]+)\)",
    txt,
)
if m_al:
    def parse_r(s): return tuple(float(v) for v in s.split(","))
    sr, br, btnr, fldr, imgr = [parse_r(m_al.group(i)) for i in range(1, 6)]
    # Verify non-zero widths/heights & non-overlapping vertical stack order
    al_ok = (
        sr[2] > 100 and sr[3] > 100
        and br[2] >= 200 and br[3] >= 60
        and btnr[2] >= 150 and btnr[3] >= 28
        and fldr[2] >= 200 and fldr[3] >= 20
        and imgr[2] >= 40 and imgr[3] >= 40
        and br[1] > btnr[1] > fldr[1]
    )

checks = [
    ("boot_login",       logged_in and started_guest),
    ("storyboard_load",  "GATE_STORYBOARD_LOADED vc=GateViewController window=1" in txt),
    ("assets_car",       "GATE_ASSETS_CAR color=1 image=1" in txt),
    ("autolayout_geom",  al_ok),
    ("calayer_tree",     "GATE_CALAYER wantsLayer=1 hasLayer=1 sublayers=1" in txt),
    ("calayer_pixels",   ppm_ok),
    ("qmp_click",        "GATE_CLICK count=1" in txt),
    ("qmp_key",          "GATE_TEXT value=" in txt),
    ("clean_exit",       "GATE_CLEAN_EXIT rc=0" in txt and "SB-GUEST-APP-RC=0" in txt),
    ("zero_crashes",     "panic(" not in txt and "Debugger called" not in txt and "Segmentation fault" not in txt and "Abort trap" not in txt),
]

print(f"=== [{arch}] HB-L5 Storyboard Gate Results ===")
print(f"  screendump: non_black={non_black} calayer_blue={calayer_blue} calayer_pink={calayer_pink}")
for k, ok in checks:
    print(f"  [{arch}] {k:<18} {'PASS' if ok else 'FAIL'}")

for line in txt.splitlines():
    if "GATE_" in line or "SB-GUEST-" in line:
        print("  LOG:", line.strip())

sys.exit(0 if all(ok for _, ok in checks) else 1)
PY
    RC=$?
    release_bootslot
    rm -f "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img" "${QB}.in" "${QB}.out"
    if [ "$RC" != 0 ]; then
        echo "HB-L5-STORYBOARD-GATE [$_arch]: FAIL (see $_out/serial.log)" >&2
        exit 1
    fi
    echo "HB-L5-STORYBOARD-GATE [$_arch]: PASS"
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "HB-L5-STORYBOARD-GATE ($ARCH_MODE): ALL PASS"
