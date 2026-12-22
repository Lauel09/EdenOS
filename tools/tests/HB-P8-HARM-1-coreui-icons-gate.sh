#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-HARM-1-coreui-icons-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for Phase 8.0 P8-HARM-1:
#   - PlutoVG 1.3.3 + PlutoSVG 0.0.8 (pure C99, MIT) statically linked into CoreUI
#   - CoreGlyphs.bundle HarmonySymbols.pack (< 1 MB, >= 450 SF Symbols, 6 Phosphor
#     weights, Lucide fallbacks, 8 original EdenOS icons x Modern/Classic)
#   - HarmonyTheme.car dual-theme token engine (Modern + Classic, 4 appearances,
#     6 Eden accents, WCAG AA >= 4.5:1, defaultBackdropBlur == false)
#   - CoreUI's LZFSE/LZVN decoder against known streams (bvx2 + bvxn)
#   - 2x Retina Light & Dark Visual Contact Sheets captured via QMP screendump
#
# Usage:
#   sh tools/tests/HB-P8-HARM-1-coreui-icons-gate.sh [--arch arm64|amd64|both] [--screenshots-dir <dir>]
set -eu

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
    elif [ -x /usr/local/bin/brew ]; then # probe
        BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
    fi
fi
[ -n "$BREW_PREFIX" ] && export PATH="$BREW_PREFIX/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
X86_ALLOW="${EDEN_X86_ALLOW:-$ROOT/../fleet/x86-boot-allowed}"

resolve_sdk() {
    _arch="$1"
    for _plat in EdenOS.platform ravynOS.platform; do
        _sdks="$BUILD/Developer/Platforms/$_plat/Developer/SDKs"
        if [ "$_arch" = "amd64" ]; then
            for _cand in "$_sdks/EdenOS.sdk" "$_sdks/ravynOS-x86_64.sdk"; do
                [ -d "$_cand" ] && { printf '%s\n' "$_cand"; return 0; }
            done
        else
            for _cand in "$_sdks/ravynOS-arm64-H10.sdk" "$_sdks/ravynOS-arm64.sdk" "$_sdks/EdenOS-arm64.sdk"; do
                [ -d "$_cand" ] && { printf '%s\n' "$_cand"; return 0; }
            done
        fi
    done
    printf '%s\n' "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
}

find_edk2_fd() {
    _name="$1"
    for _cand in \
        "${BREW_PREFIX:+$BREW_PREFIX/share/qemu/$_name}" \
        "/usr/share/qemu/$_name" \
        "/usr/share/OVMF/$_name" \
        "/usr/share/AAVMF/$_name"; do
        [ -n "$_cand" ] && [ -f "$_cand" ] && { printf '%s\n' "$_cand"; return 0; }
    done
    echo "HB-P8-HARM-1 FAIL: missing firmware $_name" >&2
    exit 1
}
WORK="/tmp/hb-p8-harm-1-gate"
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
    *) echo "HB-P8-HARM-1 FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-HARM-1 FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-HARM-1 %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-HARM-1 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-HARM-1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P8-HARM-1: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P8-HARM-1: 1/4 verifying CoreUI, libplutosvg, HarmonySymbols.pack & HarmonyTheme.car ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    _cui="$_sr/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI"
    _pluto="$_sr/usr/lib/libplutosvg.a"
    _pack="$_sr/System/Library/CoreServices/CoreGlyphs.bundle/Contents/Resources/HarmonySymbols.pack"
    _smap="$_sr/System/Library/CoreServices/CoreGlyphs.bundle/Contents/Resources/SymbolMap.plist"
    _theme="$_sr/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car"

    [ -f "$_cui" ]   || { echo "FAIL: missing $_cui" >&2; exit 1; }
    [ -f "$_pluto" ] || { echo "FAIL: missing $_pluto" >&2; exit 1; }
    [ -f "$_pack" ]  || { echo "FAIL: missing $_pack" >&2; exit 1; }
    [ -f "$_smap" ]  || { echo "FAIL: missing $_smap" >&2; exit 1; }
    [ -f "$_theme" ] || { echo "FAIL: missing $_theme" >&2; exit 1; }

    _la=$(lipo -archs "$_cui")
    [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_cui lipo=$_la want=$_want_arch" >&2; exit 1; }

    _lpa=$(lipo -archs "$_pluto")
    [ "$_lpa" = "$_want_arch" ] || { echo "FAIL: $_pluto lipo=$_lpa want=$_want_arch" >&2; exit 1; }

    _id=$(otool -D "$_cui" | tail -n 1)
    [ "$_id" = "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI" ] || {
        echo "FAIL: [$_a] CoreUI install_name=$_id" >&2; exit 1;
    }

    if otool -L "$_cui" | grep -qE '/opt/homebrew|/usr/local|libc\+\+'; then
        echo "FAIL: $_cui has forbidden host or C++ library reference" >&2
        otool -L "$_cui" >&2
        exit 1
    fi

    for _sym in _CUISystemSymbolExists _CUICopyAllSystemSymbolNames \
                _CUICopySystemSymbolImage _CUICopyTintedSystemSymbolImage \
                _CUICopySystemSymbolImageEx _CUICopyHarmonyAppIcon \
                _CUIGetSymbolCacheStats _CUIGetSymbolPackSize _CUIGetSymbolCount \
                _CUIHarmonyThemeCopyColor _CUIHarmonyThemeGetMetric \
                _CUIHarmonyThemeGetAccentColor _CUIHarmonyThemeDefaultBackdropBlur \
                _CUIHarmonyThemeSupportsClassicBevel _CUIHarmonyThemeCreateCGColor; do
        nm -gU "$_cui" | grep -q " $_sym\$" || {
            echo "FAIL: [$_a] CoreUI missing exported symbol $_sym" >&2; exit 1;
        }
    done

    _psz=$(wc -c < "$_pack" | tr -d ' ')
    [ "$_psz" -gt 0 ] && [ "$_psz" -lt 1048576 ] || {
        echo "FAIL: [$_a] HarmonySymbols.pack size=$_psz (must be 0 < sz < 1048576)" >&2; exit 1;
    }
    _tsz=$(wc -c < "$_theme" | tr -d ' ')
    echo "  [$_a] CoreUI/libplutosvg hygiene + HarmonySymbols.pack (${_psz} B) + HarmonyTheme.car (${_tsz} B): PASS"
done

echo "=== HB-P8-HARM-1: 2/4 compiling HB-P8-HARM-1-probe ==="
PROBE_SRC="$ROOT/tools/tests/HB-P8-HARM-1-probe.m"
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    SDK=$(resolve_sdk "$_a")
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 -Wall -Wextra -Wno-unused-parameter \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -I"$ROOT/PrivateFrameworks" \
        -I"$ROOT/Frameworks/SkyLight" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -c "$PROBE_SRC" -o "$WORK/HB-P8-HARM-1-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/HB-P8-HARM-1-probe-$_carch.o" \
        -framework CoreUI -framework CoreGraphics -framework Foundation \
        -framework CoreFoundation -framework IOSurface -framework SkyLight \
        -lobjc -lm -o "$WORK/HB-P8-HARM-1-probe-$_carch"
    [ "$(lipo -archs "$WORK/HB-P8-HARM-1-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/HB-P8-HARM-1-probe-$_carch" | grep -qE '/opt/homebrew|/usr/local'; then
        echo "FAIL: probe $_carch has forbidden host library reference" >&2
        otool -L "$WORK/HB-P8-HARM-1-probe-$_carch" >&2
        exit 1
    fi
    echo "  [$_a] compiled HB-P8-HARM-1-probe-$_carch: PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P8-HARM-1: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/HB-P8-HARM-1-probe-$_carch" "$_sysroot/usr/local/bin/HB-P8-HARM-1-probe"
    chmod 755 "$_sysroot/usr/local/bin/HB-P8-HARM-1-probe"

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

    echo "=== HB-P8-HARM-1: 4/4 [$_arch] cold-booting QEMU + QMP verification ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-HARM-1 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P8_TIMEOUT_ARM64:-200}"
        QEMU_BIN=$(command -v qemu-system-aarch64 || true)
        [ -x "$QEMU_BIN" ] || { echo "HB-P8-HARM-1 FAIL: qemu-system-aarch64 not found" >&2; exit 1; }
        EDK2_FD=$(find_edk2_fd edk2-aarch64-code.fd)
        set -- "$QEMU_BIN" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$EDK2_FD" \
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
        TIMEOUT_S="${P8_TIMEOUT_AMD64:-480}"
        QEMU_BIN=$(command -v qemu-system-x86_64 || true)
        [ -x "$QEMU_BIN" ] || { echo "HB-P8-HARM-1 FAIL: qemu-system-x86_64 not found" >&2; exit 1; }
        EDK2_FD=$(find_edk2_fd edk2-x86_64-code.fd)
        set -- "$QEMU_BIN" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device VGA,xres=1280,yres=800 \
            -device virtio-rng-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "file=$_out/gate.esp.img,format=raw,file.locking=off" \
            -drive "file=$_out/gate.hfs.img,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$EDK2_FD" \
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

    # 1. Functional checks inside guest
    check_start = len(buf)
    send_cmd("/usr/local/bin/HB-P8-HARM-1-probe --check; echo PROBE_CHECK_RC=$?")
    m_rc = wait_for(r"PROBE_CHECK_RC=(\d+)", 60 if is_arm else 180, lookback=len(buf) - check_start)
    check_txt = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[check_start:].decode("utf-8", "replace").replace("\r", ""))
    for line in check_txt.splitlines():
        if line.startswith("CHECK ") or line.startswith("=== SUMMARY:"):
            print(f"  [{arch}] {line}")

    rc_val = int(m_rc.group(1)) if m_rc else -1
    for ck in [
        "PACK_AND_CATALOG",
        "VECTOR_WEIGHTS_AND_DPI",
        "DUOTONE_HIERARCHICAL_PALETTE",
        "FALLBACK_DETERMINISTIC",
        "EDEN_APP_ICONS_MODERN_CLASSIC",
        "HARMONY_THEME_WCAG_AND_METRICS",
        "LRU_CACHE_4MB_CAP_AND_THREADS",
        "LZFSE_DECODE_REFERENCE",
    ]:
        results[ck] = (rc_val == 0 and f"CHECK {ck}: PASS" in check_txt)

    # 2. Light Mode 2x Contact Sheet
    send_cmd("/usr/local/bin/HB-P8-HARM-1-probe --showcase light --hold 60 &")
    m_lt = wait_for(r"HARM1_SHOWCASE_READY mode=light wid=(\d+) pid=(\d+)", 20 if is_arm else 60)
    if not m_lt:
        raise RuntimeError("Light showcase failed to start")
    pid_lt = int(m_lt.group(2))
    pump(0.8 if is_arm else 2.2)

    img_light, png_lt = screendump_png(f"harmony-contact-light-{arch}")
    win_bbox = (60, 60, 1220, 740)
    lt_vb = img_light.variance_and_non_blank(bbox=win_bbox)
    lt_teal = img_light.color_cluster_present((15, 118, 110), bbox=win_bbox, tol=22, min_pixels=500, step=2)
    lt_amber = img_light.color_cluster_present((180, 83, 9), bbox=win_bbox, tol=22, min_pixels=400, step=2)
    lt_indigo = img_light.color_cluster_present((67, 56, 202), bbox=win_bbox, tol=22, min_pixels=400, step=2)

    results["CONTACT_SHEET_LIGHT_VISUAL"] = (
        bool(lt_vb["is_non_blank"]) and
        float(lt_vb["mean_luma"]) > 170.0 and
        bool(lt_teal["present"]) and bool(lt_amber["present"]) and bool(lt_indigo["present"])
    )
    print(f"  [{arch}] CONTACT_SHEET_LIGHT_VISUAL: luma={lt_vb['mean_luma']} var={lt_vb['variance']} "
          f"accents=(teal={lt_teal['matched_pixels']},amber={lt_amber['matched_pixels']},indigo={lt_indigo['matched_pixels']}) png={png_lt}")

    send_cmd(f"kill -TERM {pid_lt} 2>/dev/null || true; sleep 0.2; echo LT_DONE")
    wait_for(r"LT_DONE", 10 if is_arm else 30)
    pump(0.4 if is_arm else 1.2)

    # 3. Dark Mode 2x Contact Sheet
    send_cmd("/usr/local/bin/HB-P8-HARM-1-probe --showcase dark --hold 60 &")
    m_dk = wait_for(r"HARM1_SHOWCASE_READY mode=dark wid=(\d+) pid=(\d+)", 20 if is_arm else 60)
    if not m_dk:
        raise RuntimeError("Dark showcase failed to start")
    pid_dk = int(m_dk.group(2))
    pump(0.8 if is_arm else 2.2)

    img_dark, png_dk = screendump_png(f"harmony-contact-dark-{arch}")
    dk_vb = img_dark.variance_and_non_blank(bbox=win_bbox)
    dk_teal = img_dark.color_cluster_present((15, 118, 110), bbox=win_bbox, tol=25, min_pixels=500, step=2)
    results["CONTACT_SHEET_DARK_VISUAL"] = (
        bool(dk_vb["is_non_blank"]) and
        float(dk_vb["mean_luma"]) < 100.0 and
        bool(dk_teal["present"])
    )
    print(f"  [{arch}] CONTACT_SHEET_DARK_VISUAL: luma={dk_vb['mean_luma']} var={dk_vb['variance']} "
          f"teal={dk_teal['matched_pixels']} png={png_dk}")

    send_cmd(f"kill -TERM {pid_dk} 2>/dev/null || true; sleep 0.2; echo DK_DONE")
    wait_for(r"DK_DONE", 10 if is_arm else 30)

    # 4. Zero corpses / panics check
    full_log = buf.decode("utf-8", "replace")
    corpse_hits = len(re.findall(r"(?:EXC_CORPSE_NOTIFY|panic\(|Fatal trap|Segmentation fault)", full_log))
    results["ZERO_CORPSES_OR_PANICS"] = (corpse_hits == 0)
    print(f"  [{arch}] ZERO_CORPSES_OR_PANICS: hits={corpse_hits}")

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

fails = sum(1 for v in results.values() if not v)
for k, v in results.items():
    print(f"  [{arch}] GATE {k}: {'PASS' if v else 'FAIL'}")
print(f"=== HB-P8-HARM-1 [{arch}] RESULT: FAILS={fails} ===")
sys.exit(0 if fails == 0 else 1)
PY
    _py_rc=$?
    release_bootslot
    if [ "$_py_rc" -ne 0 ]; then
        echo "HB-P8-HARM-1 FAIL: [$_arch] guest gate failed (rc=$_py_rc)" >&2
        exit "$_py_rc"
    fi
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P8-HARM-1 ALL ARCHES ($ARCHES): PASS (FAILS=0) ==="
