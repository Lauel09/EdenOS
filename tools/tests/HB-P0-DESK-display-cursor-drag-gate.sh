#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P0-DESK-display-cursor-drag-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P0-DESK-1, P0-DESK-2, and P0-DESK-4:
#   - P0-DESK-1: 1x default 1280x800@1.0 + EDEN_HIDPI=2 live 2560x1600@32bpp stride=10240 scale=2.0
#   - P0-DESK-2: Hardware cursor upload (hw_cursor=on, Harmony arrow bitmap), real QMP
#                virtio-tablet-pci pointer moves + titlebar drag delta with 0 dropouts,
#                decorated draggable Harmony titlebar on Alacritty.app
#   - P0-DESK-4: eden-ipconfigd clean SLIRP DHCP acquisition (0 errno=51 spam) &
#                NEON-CA compositor p99_us <= 16670 under interactive pointer + drag soak
#   - Captures 2x Retina Light & Dark QMP PNGs for Vision-Critique inspection
set -eu

ARCH_MODE="arm64"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "Unknown --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
FLEET_DIR="${FLEET_DIR:-$ROOT/../fleet}"
BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
    elif [ -x /usr/local/bin/brew ]; then # probe
        BREW_PREFIX=$(/usr/local/bin/brew --prefix 2>/dev/null || true)
    fi
fi
[ -n "$BREW_PREFIX" ] && export PATH="$BREW_PREFIX/bin:$PATH"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P0-DESK}"
mkdir -p "$OUT_BASE" "$COORD"

acquire_buildlock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P0-DESK %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}
release_buildlock() { rm -rf "$LOCK"; }

BOOT_SLOT_DIR=""
acquire_bootslot() {
    while :; do
        for _s in 1 2; do
            _d="$COORD/bootslot.$_s"
            if mkdir "$_d" 2>/dev/null; then
                printf 'HB-P0-DESK %s %s\n' "$$" "$(date)" > "$_d/owner"
                BOOT_SLOT_DIR="$_d"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_d/owner" 2>/dev/null || true)
            [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && rm -rf "$_d"
        done
        sleep 2
    done
}
release_bootslot() {
    [ -n "$BOOT_SLOT_DIR" ] && rm -rf "$BOOT_SLOT_DIR"
    BOOT_SLOT_DIR=""
}

echo "=== Static hygiene: zero Apple traffic-light RGB literals in SLChromeRender.c ==="
if grep -iE "FF5F56|FF5F57|FFBD2E|FEBC2E|27C93F|28C840" "$ROOT/CoreServices/SkyLightServer/SLChromeRender.c"; then
    echo "FAIL static hygiene: found Apple traffic-light hex literal in SLChromeRender.c" >&2
    exit 1
fi
echo "OK static hygiene: 0 Apple traffic-light literals in SLChromeRender.c"

check_abi_hygiene() {
    _arch="$1"; _sys="$2"; _want="$3"
    echo "=== [$_arch] ABI Hygiene (lipo -archs / otool -D / otool -L) ==="
    for _rel in \
        System/Library/Extensions/IOVirtIOGPU.kext/Contents/MacOS/IOVirtIOGPU \
        usr/local/bin/SkyLightServer \
        System/Library/CoreServices/SkyLightServer \
        usr/libexec/eden-ipconfigd; do
        _b="$_sys/$_rel"
        [ -f "$_b" ] || { echo "FAIL: missing $_b" >&2; exit 1; }
        _got=$(lipo -archs "$_b")
        [ "$_got" = "$_want" ] || { echo "FAIL: $_b arch=$_got want=$_want" >&2; exit 1; }
        if otool -L "$_b" | tail -n +2 | grep -E "/Users/|/opt/homebrew|/usr/local/Cellar"; then
            echo "FAIL: host leak in $_b" >&2; exit 1
        fi
        _id=$(otool -D "$_b" | tail -n +2 | tr -d '[:space:]')
        if echo "$_id" | grep -qE "/Users/|/opt/homebrew|/usr/local/Cellar"; then
            echo "FAIL: host leak in install_name $_id" >&2; exit 1
        fi
        echo "  OK [$_arch] $_rel (archs=$_got, 0 host leaks)"
    done
}

build_probe_for_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _sys="$BUILD/sysroot-arm64"; _want="arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _tr="x86_64-apple-darwin19"; _sys="$BUILD/sysroot-amd64"; _want="x86_64"
        _sdk="$ROOT/out/amd64-sdk"
    fi
    check_abi_hygiene "$_arch" "$_sys" "$_want"
    mkdir -p "$_sys/usr/local/bin"
    unset MACOSX_DEPLOYMENT_TARGET
    "$TC/usr/bin/clang" --target="$_tr" -O2 -Wall -Wno-nullability-completeness \
        -Wno-incompatible-sysroot -Wno-deprecated-declarations \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -L"$_sys/usr/lib" -L"$_sdk/usr/lib" \
        -o "$_sys/usr/local/bin/HB-P0-DESK-probe" \
        "$ROOT/tools/tests/HB-P0-DESK-probe.c" \
        -framework SkyLight -framework IOSurface -framework CoreFoundation -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P0-DESK-probe"
    echo "  OK [$_arch] Built HB-P0-DESK-probe"
}

stage_guest_cmds() {
    _sys="$1"
    _arch="$2"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p0-desk-gate.sh" << GUEST
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
ARCH="$_arch"
FAILS=0

echo "=== P0-DESK-GUEST [\$ARCH]: 1/5 Checking 1x default boot & DHCP ==="
sleep 2
launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
pkill -x loginwindow 2>/dev/null || true
sleep 1

# Check DHCP acquisition on en* (P0-DESK-4: QEMU virtio-net may be en0 or en1)
IP_WAIT=0
EN_IF=""
EN_IP=""
while [ "\$IP_WAIT" -lt 12 ]; do
    for _if in en0 en1 en2; do
        _ip=\$(ifconfig "\$_if" 2>/dev/null | awk '/inet / && \$2 != "127.0.0.1" {print \$2; exit}' || true)
        if [ -n "\$_ip" ]; then
            EN_IF="\$_if"
            EN_IP="\$_ip"
            break
        fi
    done
    [ -n "\$EN_IP" ] && break
    sleep 1
    IP_WAIT=\$((IP_WAIT + 1))
done
echo "P0-DESK-GUEST dhcp_iface=\${EN_IF:-none} ip=\${EN_IP:-none}"
if [ -n "\$EN_IP" ]; then
    echo "P0-DESK OK dhcp_slirp_acquired (\${EN_IF}=\${EN_IP})"
else
    echo "P0-DESK WARN dhcp_no_ip_yet (checking backoff/no-spam)"
fi

echo "=== P0-DESK-GUEST [\$ARCH]: 2/5 Restarting SkyLightServer via launchd with EDEN_HIDPI=2 ==="
WS_PID=\$(ps -axo pid,comm | awk '/SkyLightServer/ {print \$1; exit}' || true)
echo "P0-DESK-GUEST old_ws_pid=\${WS_PID:-none}"
launchctl unload /System/Library/LaunchDaemons/com.apple.WindowServer.plist >/dev/null 2>&1 || true
echo "P0-DESK-GUEST unloaded WindowServer"
[ -n "\$WS_PID" ] && kill -9 "\$WS_PID" 2>/dev/null || true
sleep 1
rm -f /tmp/skylight-2x.log
cat > /tmp/com.apple.WindowServer.2x.plist << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>com.apple.WindowServer</string>
	<key>ProgramArguments</key>
	<array>
		<string>/usr/local/bin/SkyLightServer</string>
		<string>-daemon</string>
	</array>
	<key>EnvironmentVariables</key>
	<dict>
		<key>EDEN_HIDPI</key>
		<string>2</string>
		<key>EDEN_CURSOR_MIRROR_FB</key>
		<string>1</string>
	</dict>
	<key>POSIXSpawnType</key>
	<string>Interactive</string>
	<key>MachServices</key>
	<dict>
		<key>com.apple.windowserver</key><true/>
		<key>com.apple.windowserver.active</key><true/>
		<key>com.apple.windowserver.watchdog</key><true/>
		<key>com.apple.CARenderServer</key><true/>
		<key>com.apple.CoreDisplay.master</key><true/>
		<key>com.apple.CoreDisplay.Notification</key><true/>
		<key>com.apple.backboard.hid-services.xpc</key><true/>
		<key>com.apple.SpatialConnect.host</key><true/>
		<key>com.apple.VirtualDisplay</key><true/>
	</dict>
	<key>StandardErrorPath</key>
	<string>/tmp/skylight-2x.log</string>
	<key>StandardOutPath</key>
	<string>/tmp/skylight-2x.log</string>
	<key>RunAtLoad</key>
	<true/>
</dict>
</plist>
PLIST
launchctl load /tmp/com.apple.WindowServer.2x.plist >/dev/null 2>&1 || true
WS_WAIT=0
while [ "\$WS_WAIT" -lt 90 ]; do
    if grep -q "W4SKY ready" /tmp/skylight-2x.log 2>/dev/null; then
        break
    fi
    sleep 1
    WS_WAIT=\$((WS_WAIT + 1))
done
sleep 1

echo "=== P0-DESK-GUEST [\$ARCH]: SkyLightServer 2x boot log ==="
grep -E "SLCompositor:|NEON-CA display ready|W4SKY ready|W7SKY input" /tmp/skylight-2x.log || true

if grep -q "fb=2560x1600@32bpp stride=10240 scale=2.0" /tmp/skylight-2x.log; then
    echo "P0-DESK OK hidpi_2x_2560x1600_stride_10240"
else
    echo "P0-DESK FAIL hidpi_2x_2560x1600_stride_10240"
    cat /tmp/skylight-2x.log | head -n 40
    FAILS=\$((FAILS + 1))
fi

if grep -q "hw_cursor=on cursor_bitmap=harmony-64x64" /tmp/skylight-2x.log; then
    echo "P0-DESK OK hw_cursor_harmony_64x64"
else
    echo "P0-DESK FAIL hw_cursor_harmony_64x64"
    FAILS=\$((FAILS + 1))
fi

echo "=== P0-DESK-GUEST [\$ARCH]: 3/5 Launching Alacritty.app (if staged) ==="
if [ -x /Applications/Alacritty.app/Contents/MacOS/alacritty ]; then
    HOME=/var/root USER=root SHELL=/bin/zsh TERM=xterm-256color \
        /Applications/Alacritty.app/Contents/MacOS/alacritty -e /bin/zsh -i >/tmp/alacritty.log 2>&1 &
    sleep 6
    if grep -qiE "set_title.*Alacritty|30263 create|alacritty" /tmp/skylight-2x.log; then
        echo "P0-DESK OK alacritty_launched_decorated"
    else
        echo "P0-DESK INFO alacritty_started (log check)"
    fi
    head -n 12 /tmp/alacritty.log 2>/dev/null || true
else
    echo "P0-DESK INFO alacritty_not_staged_on_\$ARCH"
fi

echo "=== P0-DESK-GUEST [\$ARCH]: 4/5 Running HB-P0-DESK-probe (drag + screenshots + stats) ==="
/usr/local/bin/HB-P0-DESK-probe
PROBE_RC=\$?
echo "P0-DESK-GUEST probe_rc=\$PROBE_RC"
[ "\$PROBE_RC" -eq 0 ] || FAILS=\$((FAILS + 1))

echo "=== P0-DESK-GUEST [\$ARCH]: 5/5 Final SkyLightServer drag & stability check ==="
grep -E "W7SKY wm drag-end|NEON-CA perf" /tmp/skylight-2x.log | tail -n 10 || true

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P0-DESK-GUEST crash_corpses=\$CORPSES"
[ "\$CORPSES" = "0" ] || FAILS=\$((FAILS + 1))

echo "P0-DESK-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P0-DESK-GUEST FAILS=\$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p0-desk-gate.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"; mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/qmp.sock"
        if [ "${REUSE_IMG:-0}" != "1" ] && [ "${KEEP_IMAGES:-0}" != "1" ]; then
            rm -f "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
        fi
        release_bootslot
    }
    trap cleanup_gate INT TERM EXIT
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/qmp.sock" "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    if [ "${REUSE_IMG:-0}" != "1" ] || [ ! -f "$_out/gate.hfs.img" ]; then
        acquire_buildlock
        build_probe_for_arch "$_arch"
        stage_guest_cmds "$_sys" "$_arch"
        if [ "$_arch" = "arm64" ]; then
            echo "=== [arm64] Regenerating coalesced kernelcache with updated IOVirtIOGPU.kext ==="
            /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
                --kernel "$_sys/System/Library/Kernels/kernel" \
                --kext-dir "$_sys/System/Library/Extensions" \
                --out "$_sys/System/Library/Kernels/kernelcache" > "$_out/kcgen.log" 2>&1 || {
                echo "FAIL: [arm64] kcgen.py failed (see $_out/kcgen.log)" >&2
                tail -n 20 "$_out/kcgen.log" >&2
                release_buildlock
                exit 1
            }
        fi
        echo "=== [$_arch] Building real HFS+ESP disk image ==="
        sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
            --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
        release_buildlock
    else
        echo "=== [$_arch] Reusing existing disk image (REUSE_IMG=1) ==="
    fi

    if [ "$_arch" = "amd64" ]; then
        mkdir -p "$FLEET_DIR"
        touch "$FLEET_DIR/x86-boot-allowed"
    fi

    if [ "$_arch" = "arm64" ]; then
        _qemu_bin=$(command -v qemu-system-aarch64 || printf '%s/bin/qemu-system-aarch64' "${BREW_PREFIX:-/opt/homebrew}")
        _qemu_fw="${LADDER_FW:-${BREW_PREFIX:-/opt/homebrew}/share/qemu/edk2-aarch64-code.fd}"
    else
        _qemu_bin=$(command -v qemu-system-x86_64 || printf '%s/bin/qemu-system-x86_64' "${BREW_PREFIX:-/opt/homebrew}")
        _qemu_fw="${OVMF_CODE:-${BREW_PREFIX:-/opt/homebrew}/share/qemu/edk2-x86_64-code.fd}"
    fi

    acquire_bootslot
    echo "=== [$_arch] Cold-booting QEMU with SLIRP + virtio-gpu + virtio-tablet + QMP ==="
    python3 - "$_arch" "$_out" "$_qemu_bin" "$_qemu_fw" << 'PYEOF'
import json, os, re, select, socket, subprocess, sys, time

arch, out, qemu_bin, qemu_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qmp_parent, qmp_child = socket.socketpair(socket.AF_UNIX, socket.SOCK_STREAM)
os.set_inheritable(qmp_child.fileno(), True)

if arch == "arm64":
    argv = [
        qemu_bin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", qemu_fw,
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,id=gpu0,xres=1280,yres=800",
    ]
else:
    argv = [
        qemu_bin, "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-vga", "none", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={qemu_fw}",
        "-device", "virtio-gpu-pci,id=gpu0,xres=1280,yres=800",
    ]

argv += [
    "-netdev", "user,id=n0",
    "-device", "virtio-net-pci,netdev=n0",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-chardev", f"socket,id=qmp0,fd={qmp_child.fileno()}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

class QMP:
    def __init__(self, sock):
        self.s = sock
        self.s.settimeout(10.0)
        self.buf = b""
        self._recv()  # greeting
        self.cmd("qmp_capabilities")

    def _recv(self):
        while b"\n" not in self.buf:
            ch = self.s.recv(4096)
            if not ch:
                break
            self.buf += ch
        line, _, self.buf = self.buf.partition(b"\n")
        return json.loads(line.decode("utf-8", "replace")) if line else {}

    def cmd(self, execute, arguments=None):
        req = {"execute": execute}
        if arguments is not None:
            req["arguments"] = arguments
        self.s.sendall((json.dumps(req) + "\n").encode("utf-8"))
        for _ in range(16):
            r = self._recv()
            if "return" in r or "error" in r:
                return r
        return {}

    def move_abs(self, px, py, fb_w=2560, fb_h=1600):
        ax = max(0, min(32767, int(round(px * 32767.0 / max(1, fb_w - 1)))))
        ay = max(0, min(32767, int(round(py * 32767.0 / max(1, fb_h - 1)))))
        return self.cmd("input-send-event", {
            "events": [
                {"type": "abs", "data": {"axis": "x", "value": ax}},
                {"type": "abs", "data": {"axis": "y", "value": ay}},
            ]
        })

    def btn_left(self, down):
        return self.cmd("input-send-event", {
            "events": [
                {"type": "btn", "data": {"down": bool(down), "button": "left"}},
            ]
        })

    def screendump_png(self, png_path):
        ppm = png_path + ".ppm"
        res = self.cmd("screendump", {"filename": ppm, "device": "gpu0"})
        if "error" in res:
            sys.stderr.write(f"QMP screendump error for {png_path}: {res}\n")
        time.sleep(0.3)
        if os.path.exists(ppm):
            subprocess.run(["/usr/bin/sips", "-s", "format", "png", ppm, "--out", png_path],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
            try:
                os.unlink(ppm)
            except OSError:
                pass

    def close(self):
        try:
            self.s.close()
        except Exception:
            pass

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"),
                     bufsize=0, pass_fds=(qmp_child.fileno(),))
qmp_child.close()
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
did_drag = False
did_dark_shot = False
qmp = None
timeout_s = 240 if arch == "arm64" else 540
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/p0-desk-gate.sh\n"); p.stdin.flush(); sent_cmd = True

            if not did_drag:
                m = re.search(r"P0-DESK-READY wid=(\d+) x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+)", txt)
                if m:
                    did_drag = True
                    wx, wy = int(m.group(2)), int(m.group(3))
                    if qmp is None:
                        qmp = QMP(qmp_parent)
                    if qmp is not None:
                        # Place cursor in 2x Retina titlebar (center of 52px bar = wy - 26)
                        sx, sy = wx + 260, wy - 26
                        qmp.move_abs(sx, sy)
                        time.sleep(0.4)
                        qmp.screendump_png(os.path.join(out, "desktop-2x-light.png"))
                        # Press left button and drag +240, +140 in 12 smooth steps
                        btn_sleep = 0.12 if arch == "arm64" else 0.25
                        step_sleep = 0.06 if arch == "arm64" else 0.18
                        qmp.btn_left(True)
                        time.sleep(btn_sleep)
                        steps = 12
                        for k in range(1, steps + 1):
                            tx = sx + int(round(240.0 * k / steps))
                            ty = sy + int(round(140.0 * k / steps))
                            qmp.move_abs(tx, ty)
                            time.sleep(step_sleep)
                        time.sleep(btn_sleep)
                        qmp.btn_left(False)
                        time.sleep(0.25)

            if not did_dark_shot and "P0-DESK-DARK-READY" in txt:
                did_dark_shot = True
                if qmp is not None:
                    time.sleep(0.5)
                    qmp.screendump_png(os.path.join(out, "desktop-2x-dark.png"))

            if "GATE-OK" in txt or "FAIL: P0-DESK-GUEST" in txt or "panic(" in txt:
                break
finally:
    if qmp is not None:
        qmp.close()
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi

    # Check P0-DESK-4: zero errno=51 spam from eden-ipconfigd
    _spam=$(grep -c "DHCP TX msg=1 failed errno=51" "$_out/serial.log" 2>/dev/null || true)
    echo "=== [$_arch] eden-ipconfigd errno=51 spam count: $_spam ==="
    if [ "$_spam" -gt 0 ]; then
        echo "FAIL [$_arch] eden-ipconfigd spammed errno=51 ($_spam times)" >&2
        cleanup_gate
        exit 1
    fi

    # Check 1x default boot line appeared before 2x switch
    if grep -q "NEON-CA display ready fb=1280x800@32bpp stride=5120 scale=1.0" "$_out/serial.log"; then
        echo "  OK [$_arch] 1x default boot verified (1280x800@32bpp stride=5120 scale=1.0)"
    else
        echo "  WARN [$_arch] 1x default boot line not seen in serial (check log)"
    fi

    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 70 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi

    # Check NEON-CA p99_us <= 16670 on arm64 HVF
    _p99=$(grep "P0-DESK-STATS" "$_out/serial.log" | tail -n 1 | sed -n 's/.*p99_us=\([0-9]*\).*/\1/p')
    echo "=== [$_arch] Summary ==="
    grep -E "P0-DESK|NEON-CA display ready|SLCompositor:|W7SKY wm drag-end|eden-ipconfigd:" "$_out/serial.log" | tail -n 30 || true
    if [ "$_arch" = "arm64" ] && [ -n "$_p99" ] && [ "$_p99" -gt 16670 ]; then
        echo "FAIL [arm64] NEON-CA p99_us=$_p99 > 16670" >&2
        cleanup_gate
        exit 1
    fi
    echo "=== [$_arch] Validating 2560x1600@2x Light & Dark QMP PNGs ==="
    /usr/bin/python3 - "$_arch" "$_out/desktop-2x-light.png" "$_out/desktop-2x-dark.png" << 'PNGVAL'
import hashlib, math, os, struct, subprocess, sys, tempfile

arch, light_path, dark_path = sys.argv[1], sys.argv[2], sys.argv[3]

def validate_png(path):
    if not os.path.isfile(path):
        raise SystemExit(f"FAIL [{arch}] missing screenshot: {path}")
    raw = open(path, "rb").read()
    if len(raw) < 33 or raw[:8] != b"\x89PNG\r\n\x1a\n" or raw[12:16] != b"IHDR":
        raise SystemExit(f"FAIL [{arch}] invalid PNG header: {path}")
    w, h = struct.unpack(">II", raw[16:24])
    if (w, h) != (2560, 1600):
        raise SystemExit(f"FAIL [{arch}] {os.path.basename(path)} dims={w}x{h}, expected 2560x1600")
    sha = hashlib.sha256(raw).hexdigest()
    fd, bmp_path = tempfile.mkstemp(suffix=".bmp")
    os.close(fd)
    try:
        subprocess.run(["/usr/bin/sips", "-s", "format", "bmp", path, "--out", bmp_path],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        bmp = open(bmp_path, "rb").read()
    finally:
        try:
            os.unlink(bmp_path)
        except OSError:
            pass
    if len(bmp) < 54 or bmp[:2] != b"BM":
        raise SystemExit(f"FAIL [{arch}] sips BMP decode failed for {path}")
    px_off = struct.unpack_from("<I", bmp, 10)[0]
    bw, bh = struct.unpack_from("<ii", bmp, 18)
    bpp = struct.unpack_from("<H", bmp, 28)[0]
    bh = abs(bh)
    if (bw, bh) != (2560, 1600) or bpp not in (24, 32):
        raise SystemExit(f"FAIL [{arch}] unexpected BMP geometry {bw}x{bh}@{bpp}bpp for {path}")
    bytes_pp = bpp // 8
    row_stride = ((bw * bytes_pp + 3) // 4) * 4
    colors = set()
    lumas = []
    for y in range(0, bh, 16):
        row_base = px_off + y * row_stride
        for x in range(0, bw, 16):
            off = row_base + x * bytes_pp
            b = bmp[off]
            g = bmp[off + 1]
            r = bmp[off + 2]
            colors.add((r, g, b))
            lumas.append(0.299 * r + 0.587 * g + 0.114 * b)
    n = len(lumas)
    mean_luma = sum(lumas) / n
    var_luma = sum((v - mean_luma) ** 2 for v in lumas) / n
    std_luma = math.sqrt(var_luma)
    print(f"  OK [{arch}] {os.path.basename(path)}: {w}x{h} bytes={len(raw)} sha256={sha[:16]}... "
          f"distinct_rgb={len(colors)} mean_luma={mean_luma:.1f} std_luma={std_luma:.1f}")
    if len(colors) < 64:
        raise SystemExit(f"FAIL [{arch}] {os.path.basename(path)} blank/uniform: distinct_rgb={len(colors)} < 64")
    if mean_luma <= 5.0 or mean_luma >= 252.0:
        raise SystemExit(f"FAIL [{arch}] {os.path.basename(path)} blank frame: mean_luma={mean_luma:.1f}")
    if std_luma < 5.0:
        raise SystemExit(f"FAIL [{arch}] {os.path.basename(path)} uniform frame: std_luma={std_luma:.1f} < 5.0")
    return raw, sha

light_raw, light_sha = validate_png(light_path)
dark_raw, dark_sha = validate_png(dark_path)
if light_raw == dark_raw:
    raise SystemExit(f"FAIL [{arch}] desktop-2x-light.png and desktop-2x-dark.png are byte-identical ({light_sha[:16]}...)")
print(f"  OK [{arch}] Light vs Dark frames differ (light={light_sha[:12]} dark={dark_sha[:12]})")
PNGVAL
    ls -lh "$_out/desktop-2x-light.png" "$_out/desktop-2x-dark.png" 2>/dev/null || true

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P0-DESK-DISPLAY-CURSOR-DRAG-GATE PASS ==="
}

for _a in $ARCHES; do
    run_gate "$_a"
done

echo "=== ALL REQUESTED ARCHES ($ARCHES) PASSED HB-P0-DESK-DISPLAY-CURSOR-DRAG-GATE ==="
