#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-symbols-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for Phase 7.0 P7-VF3:
#   - CoreGlyphs.bundle (upstream Lucide ISC -> 100+ SF Symbol names, 5 optical sizes)
#   - CoreUI.framework symbol API (CUISystemSymbolExists, CUICopyAllSystemSymbolNames,
#     CUICopySystemSymbolImage, CUICopyTintedSystemSymbolImage, CUICatalog category)
#   - 2x Retina Light & Dark Mode Symbol Showcase Sheet captured via QMP screendump
#
# Usage:
#   sh tools/tests/HB-P7-symbols-gate.sh [--arch arm64|amd64|both] [--screenshots-dir <dir>]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64-H10.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-symbols-gate"
mkdir -p "$WORK" "$COORD"

ARCH_MODE="both"
SCREENSHOTS_DIR=""
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --screenshots-dir) SCREENSHOTS_DIR="$2"; shift 2 ;;
        --screenshots-dir=*) SCREENSHOTS_DIR="${1#--screenshots-dir=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both] [--screenshots-dir <dir>]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "HB-P7-SYMBOLS FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

if [ -n "$SCREENSHOTS_DIR" ]; then
    mkdir -p "$SCREENSHOTS_DIR"
fi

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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-SYMBOLS FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-symbols %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-SYMBOLS FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-symbols %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-symbols: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-symbols: 1/4 verifying CoreUI.framework & CoreGlyphs.bundle ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    _cui="$_sr/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI"
    [ -f "$_cui" ] || { echo "FAIL: missing $_cui" >&2; exit 1; }

    _la=$(lipo -archs "$_cui")
    [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_cui lipo=$_la want=$_want_arch" >&2; exit 1; }

    _id=$(otool -D "$_cui" | tail -n 1)
    [ "$_id" = "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI" ] || {
        echo "FAIL: [$_a] CoreUI install_name=$_id" >&2; exit 1;
    }

    if otool -L "$_cui" | grep -qE '/opt/homebrew|/usr/local'; then
        echo "FAIL: $_cui has forbidden host library reference" >&2
        otool -L "$_cui" >&2
        exit 1
    fi

    for _sym in _CUISystemSymbolExists _CUICopyAllSystemSymbolNames _CUICopySystemSymbolImage _CUICopyTintedSystemSymbolImage; do
        nm -gU "$_cui" | grep -q " $_sym\$" || {
            echo "FAIL: [$_a] CoreUI missing exported symbol $_sym" >&2; exit 1;
        }
    done

    _bundle="$_sr/System/Library/CoreServices/CoreGlyphs.bundle"
    [ -f "$_bundle/Contents/Info.plist" ] || { echo "FAIL: [$_a] missing CoreGlyphs Info.plist" >&2; exit 1; }
    [ -f "$_bundle/Contents/Resources/SymbolMap.plist" ] || { echo "FAIL: [$_a] missing CoreGlyphs SymbolMap.plist" >&2; exit 1; }

    /usr/bin/python3 - "$_bundle" "$_a" << 'PYCHK'
import os, plistlib, sys
bundle, arch = sys.argv[1], sys.argv[2]
with open(os.path.join(bundle, "Contents/Resources/SymbolMap.plist"), "rb") as f:
    smap = plistlib.load(f)
syms = smap.get("Symbols", {})
aliases = smap.get("Aliases", {})
sizes = smap.get("OpticalSizes", [])
assert len(syms) >= 80, f"[{arch}] expected >=80 symbols, got {len(syms)}"
assert sizes == [16, 24, 32, 48, 64], f"[{arch}] bad OpticalSizes: {sizes}"
glyphs_dir = os.path.join(bundle, "Contents/Resources/glyphs")
missing = 0
for sname, meta in syms.items():
    aid = meta["AssetID"]
    for sz in sizes:
        p = os.path.join(glyphs_dir, str(sz), f"{aid}.png")
        if not os.path.isfile(p) or os.path.getsize(p) < 32:
            missing += 1
assert missing == 0, f"[{arch}] {missing} missing/empty glyph PNGs"
print(f"  [{arch}] CoreUI lipo/otool/exports + CoreGlyphs.bundle ({len(syms)} symbols, {len(aliases)} aliases, {len(syms)*len(sizes)} PNGs): PASS")
PYCHK
done

echo "=== HB-P7-symbols: 2/4 compiling HB-P7-symbols-probe ==="
PROBE_SRC="$ROOT/tools/tests/HB-P7-symbols-probe.m"
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 -Wall -Wextra \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -I"$ROOT/PrivateFrameworks" \
        -I"$ROOT/Frameworks/SkyLight" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -c "$PROBE_SRC" -o "$WORK/HB-P7-symbols-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/HB-P7-symbols-probe-$_carch.o" \
        -framework CoreUI -framework CoreGraphics -framework Foundation \
        -framework CoreFoundation -framework IOSurface -framework SkyLight \
        -lobjc -o "$WORK/HB-P7-symbols-probe-$_carch"
    [ "$(lipo -archs "$WORK/HB-P7-symbols-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/HB-P7-symbols-probe-$_carch" | grep -qE '/opt/homebrew|/usr/local'; then
        echo "FAIL: probe $_carch has forbidden host library reference" >&2
        otool -L "$WORK/HB-P7-symbols-probe-$_carch" >&2
        exit 1
    fi
    echo "  [$_a] compiled HB-P7-symbols-probe-$_carch: PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-symbols: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/HB-P7-symbols-probe-$_carch" "$_sysroot/usr/local/bin/HB-P7-symbols-probe"
    chmod 755 "$_sysroot/usr/local/bin/HB-P7-symbols-probe"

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

    echo "=== HB-P7-symbols: 4/4 [$_arch] cold-booting QEMU + QMP verification ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-symbols %s\n' "$$" > "$X86_ALLOW"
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
        TIMEOUT_S="${P7_TIMEOUT_AMD64:-480}"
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

    /usr/bin/python3 -u - "$_arch" "$_out" "$QB" "$TIMEOUT_S" "$ROOT" "$SCREENSHOTS_DIR" "$@" << 'PY'
import json, os, re, select, shutil, subprocess, sys, time

arch, out, qb, timeout_s, root_dir, shots_dir = (
    sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5], sys.argv[6]
)
cmd = sys.argv[7:]
is_arm = (arch == "arm64")

sys.path.insert(0, os.path.join(root_dir, "tools", "tests", "desktop-e2e"))
import png_verify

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

def key_ev(qcode, down):
    qev([{"type": "key", "data": {"down": bool(down), "key": {"type": "qcode", "data": qcode}}}])

def park_cursor():
    qev([
        {"type": "abs", "data": {"axis": "x", "value": int(16 * 32767 / 1280)}},
        {"type": "abs", "data": {"axis": "y", "value": int(16 * 32767 / 800)}},
    ])

def screendump_png(stem):
    park_cursor()
    time.sleep(0.08 if is_arm else 0.25)
    ppm_path = os.path.join(out, f"{stem}.ppm")
    png_path = os.path.join(out, f"{stem}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm_path}})
    img = png_verify.ppm_to_png(ppm_path, png_path)
    if shots_dir:
        shutil.copy2(png_path, os.path.join(shots_dir, f"{stem}.png"))
    return img, png_path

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

results = {}

try:
    # 1. Boot & root shell
    if not wait_for(r"login:", 120 if is_arm else 300, lookback=4096):
        raise RuntimeError("timed out waiting for login:")
    send_cmd("root")
    if not wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30 if is_arm else 60, lookback=4096):
        raise RuntimeError("timed out waiting for shell prompt")
    send_cmd("exec /bin/sh")
    time.sleep(0.2 if is_arm else 0.5)
    send_cmd("echo GATE_SH_READY")
    if not wait_for(r"(?:^|\n)GATE_SH_READY(?:\r?\n|$)", 15 if is_arm else 45):
        raise RuntimeError("timed out switching to /bin/sh")

    # 2. Sign in to graphical desktop via QMP
    if wait_for(r"LOGINWINDOW: login screen ready", 35 if is_arm else 90, lookback=32768):
        pump(0.4 if is_arm else 1.2)
        for ch in "edenpass":
            key_ev(ch, True); time.sleep(0.05 if is_arm else 0.14)
            key_ev(ch, False); time.sleep(0.05 if is_arm else 0.14)
        key_ev("ret", True); time.sleep(0.06 if is_arm else 0.15)
        key_ev("ret", False)
        if not wait_for(r"LOGINWINDOW: desktop session ready", 35 if is_arm else 90):
            raise RuntimeError("loginwindow desktop session failed to start")
    pump(1.2 if is_arm else 3.0)

    # 3. Functional checks inside guest
    check_start = len(buf)
    send_cmd("/usr/local/bin/HB-P7-symbols-probe --check; echo PROBE_CHECK_RC=$?")
    m_rc = wait_for(r"PROBE_CHECK_RC=(\d+)", 45 if is_arm else 120, lookback=len(buf) - check_start)
    check_txt = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[check_start:].decode("utf-8", "replace").replace("\r", ""))
    for line in check_txt.splitlines():
        if line.startswith("CHECK ") or line.startswith("=== SUMMARY:"):
            print(f"  [{arch}] {line}")

    rc_val = int(m_rc.group(1)) if m_rc else -1
    for ck in [
        "SYMBOLS_CATALOG_COUNT",
        "SYMBOLS_OPTICAL_DIMENSIONS",
        "SYMBOLS_TINTING_ACCURACY",
        "SYMBOLS_CUICATALOG_OBJC",
        "SYMBOLS_LRU_THREAD_SAFETY",
    ]:
        results[ck] = (rc_val == 0 and f"CHECK {ck}: PASS" in check_txt)

    # 4. Light Mode 2x Retina Showcase Sheet
    send_cmd("/usr/local/bin/HB-P7-symbols-probe --showcase light --hold 60 &")
    m_lt = wait_for(r"SYMBOLS_SHOWCASE_READY mode=light wid=(\d+) pid=(\d+)", 20 if is_arm else 60)
    if not m_lt:
        raise RuntimeError("Light showcase failed to start")
    pid_lt = int(m_lt.group(2))
    pump(0.8 if is_arm else 2.2)

    img_light, _ = screendump_png(f"symbols-light-{arch}")
    # Window content is at (100, 90, 1180, 710)
    win_bbox = (100, 90, 1180, 710)
    lt_vb = img_light.variance_and_non_blank(bbox=win_bbox)
    lt_blue   = img_light.color_cluster_present((10, 132, 255), bbox=win_bbox, tol=18, min_pixels=400, step=2)
    lt_green  = img_light.color_cluster_present((48, 209, 88),  bbox=win_bbox, tol=18, min_pixels=300, step=2)
    lt_orange = img_light.color_cluster_present((255, 159, 10), bbox=win_bbox, tol=18, min_pixels=300, step=2)
    lt_red    = img_light.color_cluster_present((255, 69, 58),  bbox=win_bbox, tol=18, min_pixels=200, step=2)
    lt_purple = img_light.color_cluster_present((191, 90, 242), bbox=win_bbox, tol=18, min_pixels=300, step=2)
    # Row 1 menu bar strip inside window: (144, 134, 1136, 182) should contain dark glyph pixels
    lt_dark_glyphs = img_light.color_cluster_present((29, 29, 31), bbox=(144, 134, 1136, 182), tol=35, min_pixels=120, step=1)

    results["SHOWCASE_LIGHT_VISUAL"] = (
        bool(lt_vb["is_non_blank"]) and
        float(lt_vb["mean_luma"]) > 185.0 and
        bool(lt_blue["present"]) and bool(lt_green["present"]) and
        bool(lt_orange["present"]) and bool(lt_red["present"]) and
        bool(lt_purple["present"]) and bool(lt_dark_glyphs["present"])
    )
    print(f"  [{arch}] SHOWCASE_LIGHT_VISUAL: luma={lt_vb['mean_luma']} var={lt_vb['variance']} "
          f"accents=({lt_blue['matched_pixels']},{lt_green['matched_pixels']},{lt_orange['matched_pixels']},"
          f"{lt_red['matched_pixels']},{lt_purple['matched_pixels']}) mb_glyphs={lt_dark_glyphs['matched_pixels']}")

    send_cmd(f"kill -TERM {pid_lt} 2>/dev/null || true; sleep 0.2; echo LT_DONE")
    wait_for(r"LT_DONE", 10 if is_arm else 30)
    pump(0.4 if is_arm else 1.2)

    # 5. Dark Mode 2x Retina Showcase Sheet
    send_cmd("/usr/local/bin/HB-P7-symbols-probe --showcase dark --hold 60 &")
    m_dk = wait_for(r"SYMBOLS_SHOWCASE_READY mode=dark wid=(\d+) pid=(\d+)", 20 if is_arm else 60)
    if not m_dk:
        raise RuntimeError("Dark showcase failed to start")
    pid_dk = int(m_dk.group(2))
    pump(0.8 if is_arm else 2.2)

    img_dark, _ = screendump_png(f"symbols-dark-{arch}")
    dk_vb = img_dark.variance_and_non_blank(bbox=win_bbox)
    dk_blue   = img_dark.color_cluster_present((10, 132, 255), bbox=win_bbox, tol=18, min_pixels=400, step=2)
    dk_green  = img_dark.color_cluster_present((48, 209, 88),  bbox=win_bbox, tol=18, min_pixels=300, step=2)
    dk_orange = img_dark.color_cluster_present((255, 159, 10), bbox=win_bbox, tol=18, min_pixels=300, step=2)
    dk_light_glyphs = img_dark.color_cluster_present((245, 245, 247), bbox=(144, 134, 1136, 182), tol=35, min_pixels=120, step=1)
    diff_ld = img_light.diff_ratio(img_dark, bbox=win_bbox, channel_tol=20, step=2)

    results["SHOWCASE_DARK_VISUAL"] = (
        bool(dk_vb["is_non_blank"]) and
        float(dk_vb["mean_luma"]) < 95.0 and
        bool(dk_blue["present"]) and bool(dk_green["present"]) and bool(dk_orange["present"]) and
        bool(dk_light_glyphs["present"]) and
        float(diff_ld["diff_ratio"]) > 0.70
    )
    print(f"  [{arch}] SHOWCASE_DARK_VISUAL: luma={dk_vb['mean_luma']} var={dk_vb['variance']} "
          f"accents=({dk_blue['matched_pixels']},{dk_green['matched_pixels']},{dk_orange['matched_pixels']}) "
          f"mb_glyphs={dk_light_glyphs['matched_pixels']} diff_vs_light={diff_ld['diff_ratio']}")

    send_cmd(f"kill -TERM {pid_dk} 2>/dev/null || true")
    pump(0.3 if is_arm else 0.8)

    # 6. Crash / panic check
    crash_start = len(buf)
    send_cmd("CRASH_COUNT=$(ls /Library/Logs/DiagnosticReports/*.crash 2>/dev/null | wc -l | tr -d ' '); echo CRASH_COUNT=$CRASH_COUNT; sync; halt -q")
    m_cr = wait_for(r"CRASH_COUNT=(\d+)", 15 if is_arm else 40, lookback=len(buf) - crash_start)
    crash_count = int(m_cr.group(1)) if m_cr else -1
    pump(1.2 if is_arm else 2.5)

    txt = buf.decode("utf-8", "replace")
    no_panic = (
        crash_count == 0 and
        "panic(" not in txt and
        "Debugger called" not in txt and
        "Segmentation fault" not in txt and
        "Abort trap" not in txt and
        "ReportCrash: wrote" not in txt and
        "ReportCrash: crash" not in txt
    )
    results["ZERO_PANICS_AND_CRASHES"] = no_panic
    print(f"  [{arch}] ZERO_PANICS_AND_CRASHES: crash_count={crash_count} no_panic={no_panic}")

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
print(f"=== [{arch}] HB-P7-symbols-gate Summary ===")
for name in [
    "SYMBOLS_CATALOG_COUNT",
    "SYMBOLS_OPTICAL_DIMENSIONS",
    "SYMBOLS_TINTING_ACCURACY",
    "SYMBOLS_CUICATALOG_OBJC",
    "SYMBOLS_LRU_THREAD_SAFETY",
    "SHOWCASE_LIGHT_VISUAL",
    "SHOWCASE_DARK_VISUAL",
    "ZERO_PANICS_AND_CRASHES",
]:
    ok = results.get(name, False)
    if not ok:
        fails += 1
    print(f"  [{arch}] {name:<28} {'PASS' if ok else 'FAIL'}")
print(f"  [{arch}] FAILS={fails} {'PASS' if fails == 0 else 'FAIL'}")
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
        echo "HB-P7-SYMBOLS-GATE [$_arch]: FAIL (see $_out/serial.log)" >&2
        exit 1
    fi
    echo "HB-P7-SYMBOLS-GATE [$_arch]: PASS"
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "HB-P7-SYMBOLS-GATE ($ARCH_MODE): ALL PASS (FAILS=0)"
