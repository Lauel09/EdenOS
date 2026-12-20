#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf5-visual-showcase-gate.sh -- Dual-arch (arm64 HVF 2x Retina + amd64 TCG)
# visual & live Light/Dark verification gate for P7-VF5: VisualShowcase.app.
#
# Usage:
#   tools/tests/HB-P7-vf5-visual-showcase-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]

set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-p7-vf5-visual-showcase-gate"
KEEP_PNGS=""
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --keep-pngs) KEEP_PNGS="${2:?missing --keep-pngs value}"; shift 2 ;;
        --keep-pngs=*) KEEP_PNGS="${1#--keep-pngs=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
APPLE_SDK="$(xcrun --sdk macosx --show-sdk-path)"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${VF5_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${VF5_AMD64_TIMEOUT:-720}"
VS_DIR="$ROOT/tools/tests/visual-showcase"

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"
if [ -n "$KEEP_PNGS" ]; then
    mkdir -p "$KEEP_PNGS"
    KEEP_PNGS="$(CDPATH= cd -- "$KEEP_PNGS" && pwd -P)"
fi

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o
        o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-vf5-visual-showcase %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3 4 5 6 7 8}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-vf5-visual-showcase %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_arch_and_otool() {
    local bin="$1" want_arch="$2"
    local got_arch
    got_arch="$(lipo -archs "$bin" 2>/dev/null || true)"
    if [ "$got_arch" != "$want_arch" ]; then
        echo "  FAIL  lipo -archs $bin = '$got_arch' (expected '$want_arch')" >&2
        return 1
    fi
    if otool -L "$bin" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|/Users/"; then
        echo "  FAIL  otool -L $bin references host-local library" >&2
        otool -L "$bin" >&2
        return 1
    fi
    printf "  PASS  lipo/otool %s (%s)\n" "$(basename "$bin")" "$got_arch"
}

write_scale_helper() {
    local src="$1"
    cat > "$src" <<'OBJC'
/* SPDX-License-Identifier: MPL-2.0 */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

typedef int (*SLSSetDisplayBackingScaleFactorFn)(unsigned int, double);

static void *resolve_sl(const char *name) {
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight", RTLD_LAZY);
    if (!h) h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h) h = dlopen("/System/Library/Frameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    return h ? dlsym(h, name) : NULL;
}

int main(int argc, const char *argv[]) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scale2x") == 0) {
            SLSSetDisplayBackingScaleFactorFn fn = (SLSSetDisplayBackingScaleFactorFn)resolve_sl("SLSSetDisplayBackingScaleFactor");
            if (fn) {
                int rc = fn(0, 2.0);
                printf("VF5_SCALE2X rc=%d\n", rc);
            }
        }
    }
    fflush(stdout);
    return 0;
}
OBJC
}

stage_for_arch() {
    local arch_tag="$1" clang_arch="$2" sysroot="$3" dir="$4"
    make -C "$VS_DIR" "stage-$arch_tag" > "$dir/stage.log" 2>&1 || {
        echo "FAIL: make stage-$arch_tag" >&2
        cat "$dir/stage.log" >&2
        return 1
    }

    local helper_src="$dir/HB-P7-vf5-scale2x.c"
    write_scale_helper "$helper_src"
    mkdir -p "$sysroot/usr/local/bin"
    local helper_bin="$sysroot/usr/local/bin/HB-P7-vf5-scale2x"
    /usr/bin/clang -arch "$clang_arch" -O2 -Wall -Wextra \
        -mmacosx-version-min=11.0 -isysroot "$APPLE_SDK" \
        "$helper_src" -o "$helper_bin" > "$dir/build-helper.log" 2>&1
    chmod 755 "$helper_bin"

    local staged_app="$sysroot/usr/local/bin/VisualShowcase.app/Contents/MacOS/VisualShowcase"
    verify_arch_and_otool "$staged_app" "$clang_arch"
    verify_arch_and_otool "$helper_bin" "$clang_arch"
}

run_qemu_visual() {
    local arch_tag="$1" dir="$2" timeout_s="$3" use_scale2x="$4"
    shift 4
    local qb="$dir/qmp"
    rm -f "${qb}.in" "${qb}.out"
    mkfifo "${qb}.in" "${qb}.out"

    local py_rc=0
    /usr/bin/python3 -u - "$arch_tag" "$dir" "$qb" "$timeout_s" "$use_scale2x" "$KEEP_PNGS" "$@" <<'PY' || py_rc=$?
import json, math, os, re, select, shutil, struct, subprocess, sys, time, zlib

arch, out, qb, timeout_s, use_scale2x, keep_pngs = (
    sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), (sys.argv[5] == "1"), sys.argv[6]
)
cmd = sys.argv[7:]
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

def send_text(text):
    for ch in text:
        qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": ch}]}})
        time.sleep(0.06)
    qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": "ret"}]}})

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
    assert tokens[0] == "P6", f"Unsupported PPM magic: {tokens[0]}"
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
    ppm = os.path.join(out, f"{arch}-{tag}.ppm")
    png = os.path.join(out, f"{arch}-{tag}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    for _ in range(40):
        if os.path.exists(ppm) and os.path.getsize(ppm) > 64:
            break
        time.sleep(0.1)
    w, h, rgb = load_ppm(ppm)
    save_png(png, w, h, rgb)
    try:
        os.unlink(ppm)
    except OSError:
        pass
    if keep_pngs:
        shutil.copy2(png, os.path.join(keep_pngs, f"{arch}-{tag}.png"))
    return w, h, rgb, png

def rect_stats(rgb, w, h, x0f, y0f, x1f, y1f, step=2):
    x0 = max(0, min(w - 1, int(w * x0f)))
    x1 = max(x0 + 1, min(w, int(w * x1f)))
    y0 = max(0, min(h - 1, int(h * y0f)))
    y1 = max(y0 + 1, min(h, int(h * y1f)))
    lumas = []
    chromas = []
    accent_px = 0
    buckets = set()
    for y in range(y0, y1, step):
        row_off = y * w * 3
        for x in range(x0, x1, step):
            o = row_off + x * 3
            r, g, b = rgb[o], rgb[o+1], rgb[o+2]
            l = 0.2126 * r + 0.7152 * g + 0.0722 * b
            lumas.append(l)
            ch = max(r, g, b) - min(r, g, b)
            chromas.append(ch)
            buckets.add((r >> 3, g >> 3, b >> 3))
            if ch >= 50 and (b > r + 28 or r > g + 35 or g > r + 32):
                accent_px += 1
    n = max(1, len(lumas))
    mean_l = sum(lumas) / n
    std_l = math.sqrt(sum((v - mean_l) ** 2 for v in lumas) / n)
    mean_ch = sum(chromas) / n
    return mean_l, std_l, mean_ch, accent_px, len(buckets)

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

try:
    boot_dl = time.monotonic() + (100 if is_arm else 360)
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
    pump(0.5 if is_arm else 1.2)

    cmd_tmo = 45 if is_arm else 150
    desktop_ready = False
    if is_arm:
        login_dl = time.monotonic() + 35
        while time.monotonic() < login_dl:
            if b"LOGINWINDOW: desktop session ready" in sbuf:
                desktop_ready = True
                break
            if b"LOGINWINDOW: login screen ready" in sbuf:
                pump(0.8)
                send_text("edenpass")
                desktop_ready = wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + 30)
                break
            pump(0.25)

    if desktop_ready:
        run_cmd(
            "export HOME=/var/root; "
            "i=0; while [ $i -lt 30 ] && [ ! -f /tmp/systemuiserver.ready ]; do sleep 0.5 2>/dev/null || sleep 1; i=$((i+1)); done; "
            "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
            "sleep 1",
            "wait_desktop", cmd_tmo)
    else:
        # On amd64 TCG (no virtio-keyboard-pci for LoginWindow), wait briefly for LoginWindow
        # to finish starting, then unload & kill it so SkyLightServer's twilight wallpaper is
        # uncovered and TCG CPU is free for VisualShowcase.
        run_cmd(
            "export HOME=/var/root; "
            "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
            "launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true; "
            "for p in $(ps -axo pid,comm | awk '/[Ll]ogin[Ww]indow/{print $1}'); do kill -9 $p 2>/dev/null || true; done; "
            "sleep 2; "
            "for p in $(ps -axo pid,comm | awk '/[Ll]ogin[Ww]indow/{print $1}'); do kill -9 $p 2>/dev/null || true; done; "
            "sleep 1",
            "wait_desktop", cmd_tmo)

    if use_scale2x:
        run_cmd("/usr/local/bin/HB-P7-vf5-scale2x --scale2x", "scale2x", cmd_tmo)
        pump(0.8)

    # Launch VisualShowcase.app directly in Light Mode with --switch-live
    dwell = 5 if is_arm else 6
    start_pos = len(sbuf)
    proc.stdin.write((
        f"\x15export HOME=/var/root; "
        f"/usr/local/bin/VisualShowcase.app/Contents/MacOS/VisualShowcase "
        f"--mode light --switch-live --dwell {dwell} 2>&1; echo __VS_RC__:$?\n"
    ).encode("utf-8"))
    proc.stdin.flush()

    got_light = wait_for("VS_SHOWCASE_READY", time.monotonic() + (35 if is_arm else 540))
    pump(1.0 if is_arm else 3.0)
    w_l, h_l, rgb_l, png_l = screendump_png("light")

    got_switch = wait_for("VS_SWITCH_READY", time.monotonic() + (25 if is_arm else 480))
    pump(1.0 if is_arm else 3.0)
    w_d, h_d, rgb_d, png_d = screendump_png("dark")

    got_done = wait_for("__VS_RC__:0", time.monotonic() + (25 if is_arm else 180))
    app_txt = sbuf[start_pos:].decode("utf-8", "replace")

    rc, crash_txt = run_cmd(
        "N=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
        "printf '\\nCRASH_COUNT=%s\\n' \"$N\"; "
        "if [ \"$N\" != 0 ]; then "
        "  for f in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips; do "
        "    [ -f \"$f\" ] && echo === CRASH $f === && head -n 65 \"$f\"; "
        "  done; "
        "fi",
        "crashes", cmd_tmo)

    # Print diagnostic glyph detail line if present
    for line in app_txt.splitlines():
        if "VS_GLYPH_DETAIL=" in line:
            print(f"  [{arch}] INFO {line.strip()}")

    print(f"  [{arch}] Captured PNGs ({w_l}x{h_l}):")
    print(f"    -> {png_l}")
    print(f"    -> {png_d}")
    if keep_pngs:
        print(f"    -> {os.path.join(keep_pngs, f'{arch}-light.png')}")
        print(f"    -> {os.path.join(keep_pngs, f'{arch}-dark.png')}")

    # --- Protocol Markers ---
    check("VS_SHOWCASE_READY", got_light, "stdout emitted VS_SHOWCASE_READY")
    check("VS_APPEARANCE_LIGHT", "VS_APPEARANCE=light" in app_txt, "stdout emitted VS_APPEARANCE=light")
    check("VS_APPEARANCE_DARK", got_switch and ("VS_APPEARANCE=dark" in app_txt), "live-switched to VS_APPEARANCE=dark")
    check("VS_GLYPH_CHECK", "VS_GLYPH_CHECK=PASS" in app_txt, "stdout emitted VS_GLYPH_CHECK=PASS")
    check("VS_CLEAN_EXIT", got_done, "VisualShowcase exited cleanly (rc=0)")

    # --- Quantitative Visual Assertions ---
    ml_l, sl_l, _, _, bk_l = rect_stats(rgb_l, w_l, h_l, 0.10, 0.10, 0.90, 0.90, step=3)
    ml_d, sl_d, _, _, bk_d = rect_stats(rgb_d, w_d, h_d, 0.10, 0.10, 0.90, 0.90, step=3)
    check("PNG_NONBLANK_LIGHT", bk_l >= 24, f"{w_l}x{h_l} mean_luma={ml_l:.1f} std={sl_l:.1f} buckets={bk_l}")
    check("PNG_NONBLANK_DARK",  bk_d >= 24, f"{w_d}x{h_d} mean_luma={ml_d:.1f} std={sl_d:.1f} buckets={bk_d}")

    # Frosted left sidebar region of centered 1040x660 window inside 1280x800 logical frame:
    # x = 120..332 => 0.10..0.25, y = 0.16..0.84
    sb_l_luma, sb_l_std, sb_l_ch, sb_l_acc, _ = rect_stats(rgb_l, w_l, h_l, 0.105, 0.18, 0.25, 0.84, step=2)
    sb_d_luma, sb_d_std, sb_d_ch, sb_d_acc, _ = rect_stats(rgb_d, w_d, h_d, 0.105, 0.18, 0.25, 0.84, step=2)
    check("FROSTED_SIDEBAR_TRANSLUCENCY",
          (sb_l_std >= 10.0 or sb_l_ch >= 6.0) and (sb_d_std >= 8.0 or sb_d_ch >= 6.0) and (sb_l_luma > sb_d_luma + 35.0),
          f"light=(L={sb_l_luma:.1f} std={sb_l_std:.1f} ch={sb_l_ch:.1f}) dark=(L={sb_d_luma:.1f} std={sb_d_std:.1f} ch={sb_d_ch:.1f})")

    # Main gallery canvas Light vs Dark luminance delta (x=0.28..0.89, y=0.16..0.86)
    cv_l_luma, _, _, cv_l_acc, _ = rect_stats(rgb_l, w_l, h_l, 0.28, 0.16, 0.89, 0.86, step=2)
    cv_d_luma, _, _, cv_d_acc, _ = rect_stats(rgb_d, w_d, h_d, 0.28, 0.16, 0.89, 0.86, step=2)
    check("LIGHT_VS_DARK_LUMINANCE_DELTA",
          cv_l_luma > cv_d_luma + 50.0,
          f"light_canvas_luma={cv_l_luma:.1f} dark_canvas_luma={cv_d_luma:.1f} delta={cv_l_luma - cv_d_luma:.1f}")

    # Non-zero accent / squircle badge / symbol color contrast in both Light and Dark
    check("ACCENT_AND_SYMBOL_CONTRAST",
          (sb_l_acc + cv_l_acc) >= 150 and (sb_d_acc + cv_d_acc) >= 150,
          f"light_accent_px={sb_l_acc + cv_l_acc} dark_accent_px={sb_d_acc + cv_d_acc}")

    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Kernel panic" in sbuf)
    m_cr = re.search(r"CRASH_COUNT=(\d+)", crash_txt)
    crash_n = int(m_cr.group(1)) if m_cr else -1
    check("ZERO_PANICS", not has_panic, "0 kernel panics")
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

print(f"=== HB-P7-vf5 [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    rm -f "${qb}.in" "${qb}.out"
    return "$py_rc"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    stage_for_arch arm64 arm64 "$SYSROOT_ARM64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/vf5-showcase.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage arm64 (see $dir/mkimage.log)" >&2
        tail -n 25 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_visual arm64 "$dir" "$ARM64_TIMEOUT" 1 \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -device virtio-gpu-pci,xres=2560,yres=1600 \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-rng-device \
        -chardev "pipe,id=qmp0,path=$dir/qmp" -mon chardev=qmp0,mode=control \
        -drive "if=none,id=esp,format=raw,file=$dir/vf5-showcase.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/vf5-showcase.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -display none -monitor none -no-reboot -serial stdio
    local rc=$?
    release_bootslot
    return "$rc"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    acquire_buildlock
    stage_for_arch amd64 x86_64 "$SYSROOT_AMD64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/vf5-showcase.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage amd64 (see $dir/mkimage.log)" >&2
        tail -n 25 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_visual amd64 "$dir" "$AMD64_TIMEOUT" 0 \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -vga none -device VGA,xres=1280,yres=800 \
        -device virtio-rng-pci \
        -chardev "pipe,id=qmp0,path=$dir/qmp" -mon chardev=qmp0,mode=control \
        -drive "file=$dir/vf5-showcase.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/vf5-showcase.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    local rc=$?
    release_bootslot
    return "$rc"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf5-visual-showcase-gate: ARM64 (2x Retina) ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf5-visual-showcase-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-VF5-VISUAL-SHOWCASE-GATE: PASS ($ARCH, FAILS=0)"
    exit 0
fi
echo "HB-P7-VF5-VISUAL-SHOWCASE-GATE: FAIL ($ARCH, failed_lanes=$TOTAL_FAILS)"
exit 1
