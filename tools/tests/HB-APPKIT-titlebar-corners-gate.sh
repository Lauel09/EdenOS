#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APPKIT-titlebar-corners-gate.sh
# Regression gate for APP-SUBLIME-TEXT-12 (opaque black triangular corner
# artifacts outside the rounded top-left/top-right corners of titled AppKit
# window titlebars).
#
#   1. Runs host ASan/UBSan unit test (titlebar_corners_test.c)
#      verifying real CARenderServerCore rounded-corner resolution and blitting.
#   2. Boots real arm64 HVF EdenOS desktop with virtio-gpu, opens a titled
#      stock-SDK AppKit window over the twilight wallpaper, captures a QMP
#      screendump, and verifies outer corner pixels match adjacent wallpaper
#      with zero pure-black corner triangle artifacts.
#
# Usage:
#   sh tools/tests/HB-APPKIT-titlebar-corners-gate.sh [--arch arm64] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-sublime-text-12-corners"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SUBLIME-TEXT-12-corners" "$@"

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/skylight/titlebar_corners_test.c"
PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/nswindow_titlebar_corners_test.m"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$UNIT_SRC" ] || gate_die "Missing unit test source: $UNIT_SRC"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host ASan/UBSan CARenderServerCore rounded-corner unit test
gate_info "Running host ASan/UBSan CARenderServerCore corner compositing test"
sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC" -- \
    -I"$GATE_ROOT/include" -I"$GATE_ROOT/CoreServices/SkyLightServer" -lm

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

run_qemu_corners_check() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _qmp="$_outdir/qmp"
    _ppm="$_outdir/corners.ppm"

    if [ "$_arch" != "arm64" ]; then
        gate_die "Refusing to boot non-arm64 VM (got --arch $_arch)"
    fi

    rm -f "$_qmp.in" "$_qmp.out" "$_ppm"
    mkfifo "$_qmp.in" "$_qmp.out"
    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_qmp" "$_ppm" "$_timeout" <<'PY'
import json, os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, qmp_pipe, ppm_path, timeout_s = sys.argv[1:12]
timeout = float(timeout_s)

cmd = [
    qemu,
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", bios,
    "-drive", f"if=none,id=esp,format=raw,file={esp}",
    "-device", "virtio-blk-device,drive=esp",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs}",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=1280,yres=800",
    "-device", "virtio-rng-device",
    "-nic", "none",
    "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
    "-qmp", f"pipe:{qmp_pipe}",
    "-serial", "stdio",
]

def qmp_screendump(qmp_in, qmp_out, out_ppm):
    buf = b""
    def read_line(wait_s=10.0):
        nonlocal buf
        deadline = time.monotonic() + wait_s
        while b"\n" not in buf and time.monotonic() < deadline:
            r, _, _ = select.select([qmp_out], [], [], 0.2)
            if r:
                chunk = os.read(qmp_out, 4096)
                if not chunk:
                    break
                buf += chunk
        line, _, buf = buf.partition(b"\n")
        return line.decode("utf-8", "ignore")
    _ = read_line()  # greeting
    os.write(qmp_in, b'{"execute":"qmp_capabilities"}\n')
    _ = read_line()
    req = json.dumps({"execute": "screendump", "arguments": {"filename": out_ppm}}) + "\n"
    os.write(qmp_in, req.encode("utf-8"))
    for _ in range(8):
        line = read_line()
        if '"return"' in line:
            break

def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    pos = 0
    tokens = []
    while len(tokens) < 4:
        while pos < len(data) and data[pos] in b" \t\r\n":
            pos += 1
        if data[pos:pos + 1] == b"#":
            while pos < len(data) and data[pos] != 10:
                pos += 1
            continue
        start = pos
        while pos < len(data) and data[pos] not in b" \t\r\n":
            pos += 1
        tokens.append(data[start:pos])
    assert tokens[0] == b"P6", f"unexpected PPM magic {tokens[0]}"
    w, h, maxv = int(tokens[1]), int(tokens[2]), int(tokens[3])
    assert maxv == 255
    pos += 1  # single whitespace after maxv
    pix = data[pos:pos + w * h * 3]
    assert len(pix) == w * h * 3, f"truncated PPM: {len(pix)} != {w * h * 3}"
    return w, h, pix

errf = open(qerr_path, "wb")
# Open FIFOs with O_RDWR before spawning QEMU so neither side blocks on open()
qmp_in_fd = os.open(qmp_pipe + ".in", os.O_RDWR | os.O_NONBLOCK)
qmp_out_fd = os.open(qmp_pipe + ".out", os.O_RDWR | os.O_NONBLOCK)
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
captured = False
login_pos = 0
win_rect = None
ready_re = re.compile(r"APP-SUBLIME-TEXT-12-WINDOW-READY x=(\d+) y=(\d+) w=(\d+) h=(\d+)")
start = time.monotonic()

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and (
                "root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]
            ):
                sent_cmds = True
                time.sleep(0.8)
                cmd_str = (
                    "i=0; while [ $i -lt 45 ]; do "
                    "ps aux 2>/dev/null | grep -q '[S]kyLightServer' && "
                    "ps aux 2>/dev/null | grep -q '[D]ock' && break; "
                    "sleep 1; i=$((i+1)); done; "
                    "sleep 2; "
                    "/usr/local/bin/HB-APP-sublime-text-12-corners-probe &\n"
                )
                proc.stdin.write(cmd_str.encode("utf-8"))
                proc.stdin.flush()
            if sent_cmds and win_rect is None:
                m = ready_re.search(text)
                if m:
                    win_rect = tuple(int(g) for g in m.groups())
                    time.sleep(2.5)
                    qmp_screendump(qmp_in_fd, qmp_out_fd, ppm_path)
                    captured = os.path.isfile(ppm_path) and os.path.getsize(ppm_path) > 1000
                    break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    os.close(qmp_in_fd)
    os.close(qmp_out_fd)
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

elapsed = time.monotonic() - start
if not captured or win_rect is None:
    print(f"APP-SUBLIME-TEXT-12-CORNERS-FAIL [{arch}] reason=capture_timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

dw, dh, pix = read_ppm(ppm_path)
def px(x, y):
    o = (y * dw + x) * 3
    return (pix[o], pix[o + 1], pix[o + 2])

ax, ay, aw, ah = win_rect
# Convert AppKit bottom-left origin to top-down framebuffer coordinates
wx = ax
wy = dh - (ay + ah)
ww = aw
wh = ah

# Clamp defensively inside framebuffer
if wx < 8 or wy < 30 or wx + ww + 8 >= dw or wy + wh >= dh:
    print(f"APP-SUBLIME-TEXT-12-CORNERS-FAIL [{arch}] reason=unexpected_rect rect=({wx},{wy},{ww},{wh}) disp={dw}x{dh}", file=sys.stderr)
    sys.exit(1)

wp_tl = px(wx - 6, wy)
wp_tr = px(wx + ww + 5, wy)
c_tl = px(wx, wy)
c_tr = px(wx + ww - 1, wy)
tb_mid = px(wx + ww // 2, wy + 16)
body_mid = px(wx + ww // 2, wy + wh // 2)

def is_black(rgb):
    return rgb[0] <= 8 and rgb[1] <= 8 and rgb[2] <= 8

def max_diff(a, b):
    return max(abs(a[0] - b[0]), abs(a[1] - b[1]), abs(a[2] - b[2]))

black_tl = sum(1 for dy in range(10) for dx in range(10) if is_black(px(wx + dx, wy + dy)))
black_tr = sum(1 for dy in range(10) for dx in range(10) if is_black(px(wx + ww - 1 - dx, wy + dy)))

print(
    f"  [{arch}] disp={dw}x{dh} win=({wx},{wy},{ww}x{wh}) "
    f"wp_tl={wp_tl} c_tl={c_tl} wp_tr={wp_tr} c_tr={c_tr} "
    f"tb_mid={tb_mid} body_mid={body_mid} black_tl={black_tl} black_tr={black_tr}"
)

fails = []
if is_black(c_tl):
    fails.append(f"tl_corner_is_black={c_tl}")
if is_black(c_tr):
    fails.append(f"tr_corner_is_black={c_tr}")
if black_tl > 0:
    fails.append(f"black_pixels_in_tl_10x10={black_tl}")
if black_tr > 0:
    fails.append(f"black_pixels_in_tr_10x10={black_tr}")
if max_diff(c_tl, wp_tl) > 55:
    fails.append(f"tl_corner_mismatch_wallpaper c_tl={c_tl} wp_tl={wp_tl}")
if max_diff(c_tr, wp_tr) > 55:
    fails.append(f"tr_corner_mismatch_wallpaper c_tr={c_tr} wp_tr={wp_tr}")
if is_black(tb_mid):
    fails.append(f"titlebar_mid_is_black={tb_mid}")
if max_diff(body_mid, (46, 89, 140)) > 40:
    fails.append(f"body_mid_not_probe_blue={body_mid}")

if fails:
    print(f"APP-SUBLIME-TEXT-12-CORNERS-FAIL [{arch}] reasons={','.join(fails)} ppm={ppm_path}", file=sys.stderr)
    sys.exit(1)

print(f"APP-SUBLIME-TEXT-12-CORNERS-PASS [{arch}] elapsed={elapsed:.1f}s ppm={ppm_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "APP-SUBLIME-TEXT-12-corners gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-sublime-text-12-corners-probe"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    gate_info "[$_arch] Verifying AppKit.framework & SkyLightServer binary hygiene"
    gate_verify_bin "$_arch" \
        "$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" \
        "$EDEN_SYSROOT/System/Library/CoreServices/SkyLightServer"

    gate_info "[$_arch] Cross-compiling stock-SDK titled-window corner probe"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wno-deprecated-declarations \
        -framework AppKit -framework Foundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging isolated autologin root and building cold boot image"
    _stage="$_outdir/sysroot-stage"
    gate_acquire_lock
    rm -rf "$_stage"
    if ! cp -cR "$EDEN_SYSROOT" "$_stage" 2>/dev/null; then
        rm -rf "$_stage"
        mkdir -p "$_stage"
        cp -R "$EDEN_SYSROOT/." "$_stage/"
    fi
    rm -rf "$_stage/System/Library/Kernels/kernel.dSYM"
    mkdir -p "$_stage/usr/local/bin" "$_stage/etc"
    cp -f "$_probe_bin" "$_stage/usr/local/bin/HB-APP-sublime-text-12-corners-probe"
    chmod +x "$_stage/usr/local/bin/HB-APP-sublime-text-12-corners-probe"
    : > "$_stage/etc/eden-autologin"

    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$_stage" --boot-args "serial=3 eden.autologin=1" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    rm -rf "$_stage"
    gate_release_lock

    gate_info "[$_arch] Booting arm64 HVF desktop and inspecting live window corners"
    run_qemu_corners_check "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
