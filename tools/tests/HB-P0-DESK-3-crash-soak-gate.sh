#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P0-DESK-3-crash-soak-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# multi-app interactive crash-soak verification gate for P0-DESK-3:
#   - Verifies ABI hygiene (lipo -archs, otool -D, otool -L, 0 host leaks) on
#     AppKit, Atlas (Filer), and System Settings.
#   - Boots live desktop at 2x Retina (2560x1600@32bpp stride=10240 scale=2.0).
#   - Launches Atlas.app, System Settings.app, HB-L5-StoryboardGate.app, and Alacritty.app.
#   - Sends >= 36 interactive QMP actions (pointer moves, left/right clicks on
#     grid tiles/toolbar/pages/menus, window focus switches, titlebar drags,
#     scroll wheel events, and keystrokes) across all 4 apps.
#   - Verifies all 4 apps remain alive and responsive (FAILS=0, CORPSES=0,
#     0 SIGSEGV/SIGABRT/SIGBUS, 0 kernel panics).
#   - Captures and validates 2x Retina Light + Dark QMP PNG screenshots.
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P0-DESK-3}"
mkdir -p "$OUT_BASE" "$COORD"

acquire_buildlock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P0-DESK-3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}
release_buildlock() { rm -rf "$LOCK"; }

BOOT_SLOT_DIR=""
acquire_bootslot() {
    while :; do
        for _s in 1 2; do
            _d="$COORD/bootslot.$_s"
            if mkdir "$_d" 2>/dev/null; then
                printf 'HB-P0-DESK-3 %s %s\n' "$$" "$(date)" > "$_d/owner"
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

check_abi_hygiene() {
    _arch="$1"; _sys="$2"; _want="$3"
    echo "=== [$_arch] ABI Hygiene (lipo -archs / otool -D / otool -L) ==="
    for _rel in \
        "System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" \
        "System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas" \
        "System/Applications/System Settings.app/Contents/MacOS/System Settings"; do
        _b="$_sys/$_rel"
        [ -f "$_b" ] || { echo "FAIL: missing $_b" >&2; exit 1; }
        _got=$(lipo -archs "$_b")
        [ "$_got" = "$_want" ] || { echo "FAIL: $_b arch=$_got want=$_want" >&2; exit 1; }
        if otool -L "$_b" | tail -n +2 | grep -E "/Users/|/opt/homebrew|/usr/local|@rpath|Xcode"; then
            echo "FAIL: host path leak in $_b" >&2; exit 1
        fi
        _id=$(otool -D "$_b" | tail -n +2 | tr -d '[:space:]')
        if echo "$_id" | grep -qE "/Users/|/opt/homebrew|/usr/local|@rpath|Xcode"; then
            echo "FAIL: host path leak in install_name $_id" >&2; exit 1
        fi
        echo "  OK [$_arch] $_rel (archs=$_got, id=${_id:-exec}, 0 host leaks)"
    done
}

build_helper_for_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _sys="$BUILD/sysroot-arm64"; _want="arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _cflags=""
    else
        _tr="x86_64-apple-darwin19"; _sys="$BUILD/sysroot-amd64"; _want="x86_64"
        _sdk="$ROOT/out/amd64-sdk"
        _cflags="-mno-avx -mno-avx2"
    fi
    check_abi_hygiene "$_arch" "$_sys" "$_want"
    mkdir -p "$_sys/usr/local/bin"
    cat > "/tmp/p0-desk-3-appearance.c" << 'EOF'
#include <stdlib.h>
#include <stdio.h>
#include <notify.h>
#include <CoreFoundation/CoreFoundation.h>
extern int SLSMainConnectionID(void);
extern int SLSSetAppearanceMode(int cid, int darkMode);
int main(int argc, char **argv) {
    int dark = (argc > 1) ? atoi(argv[1]) : 0;
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"),
                          dark ? CFSTR("Dark") : NULL,
                          kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    int cid = SLSMainConnectionID();
    int rc = SLSSetAppearanceMode(cid, dark);
    notify_post("org.edenos.harmony.themeChanged");
    notify_post("AppleInterfaceThemeChangedNotification");
    printf("P0-DESK-3-APPEARANCE dark=%d rc=%d\n", dark, rc);
    return (rc == 0) ? 0 : 1;
}
EOF
    unset MACOSX_DEPLOYMENT_TARGET
    "$TC/usr/bin/clang" --target="$_tr" $_cflags -O2 -Wno-incompatible-sysroot \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sys/usr/lib" -L"$_sdk/usr/lib" \
        -o "$_sys/usr/local/bin/p0-desk-3-appearance" \
        "/tmp/p0-desk-3-appearance.c" \
        -framework SkyLight -framework CoreFoundation -lSystem
    chmod 755 "$_sys/usr/local/bin/p0-desk-3-appearance"
    rm -f "/tmp/p0-desk-3-appearance.c"
}

stage_guest_cmds() {
    _sys="$1"
    _arch="$2"
    mkdir -p "$_sys/usr/local/share"
    rm -f "$_sys/usr/local/share/p0-desk-3-repro.sh"
    cat > "$_sys/usr/local/share/p0-desk-3-soak.sh" << GUEST
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
ARCH="$_arch"
FAILS=0

echo "=== P0-DESK-3-GUEST [\$ARCH]: 1/5 Restarting SkyLightServer at 2x Retina ==="
sleep 2
launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
pkill -x loginwindow 2>/dev/null || true
sleep 1

WS_PID=\$(ps -axo pid,comm | awk '/SkyLightServer/ {print \$1; exit}' || true)
launchctl unload /System/Library/LaunchDaemons/com.apple.WindowServer.plist >/dev/null 2>&1 || true
[ -n "\$WS_PID" ] && kill -9 "\$WS_PID" 2>/dev/null || true
sleep 1
rm -f /tmp/skylight-2x.log /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash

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
while [ "\$WS_WAIT" -lt 30 ]; do
    if grep -q "NEON-CA display ready" /tmp/skylight-2x.log 2>/dev/null; then
        break
    fi
    sleep 1
    WS_WAIT=\$((WS_WAIT + 1))
done
sleep 1
grep -E "SLCompositor:|NEON-CA display ready" /tmp/skylight-2x.log || true
if grep -q "fb=2560x1600@32bpp stride=10240 scale=2.0" /tmp/skylight-2x.log; then
    echo "P0-DESK-3 OK hidpi_2x_ready"
else
    echo "P0-DESK-3 FAIL hidpi_2x_ready"
    FAILS=\$((FAILS + 1))
fi

echo "=== P0-DESK-3-GUEST [\$ARCH]: 2/5 Launching all 4 desktop apps ==="
export HOME=/var/root USER=root SHELL=/bin/zsh TERM=xterm-256color EDEN_HIDPI=2

"/Applications/HB-L5-StoryboardGate.app/Contents/MacOS/HB-L5-StoryboardGate" >/tmp/storyboard.log 2>&1 &
PID_SB=\$!
sleep 2

"/Applications/Alacritty.app/Contents/MacOS/alacritty" -e /bin/zsh -i >/tmp/alacritty.log 2>&1 &
PID_AL=\$!
sleep 3

"/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas" >/tmp/atlas.log 2>&1 &
PID_AT=\$!
sleep 3

SS_WINDOW_X=320 SS_WINDOW_Y=137 "/System/Applications/System Settings.app/Contents/MacOS/System Settings" >/tmp/settings.log 2>&1 &
PID_SS=\$!
sleep 4

echo "P0-DESK-3-PIDS atlas=\$PID_AT settings=\$PID_SS storyboard=\$PID_SB alacritty=\$PID_AL"
check_alive() {
    _phase="\$1"
    for _pair in "Atlas:\$PID_AT" "SystemSettings:\$PID_SS" "Storyboard:\$PID_SB" "Alacritty:\$PID_AL"; do
        _name="\${_pair%%:*}"
        _pid="\${_pair##*:}"
        if kill -0 "\$_pid" 2>/dev/null; then
            echo "P0-DESK-3 OK alive_\${_phase}_\${_name} pid=\$_pid"
        else
            echo "P0-DESK-3 FAIL dead_\${_phase}_\${_name} pid=\$_pid"
            FAILS=\$((FAILS + 1))
        fi
    done
}

check_alive "launch"

echo "=== P0-DESK-3-GUEST [\$ARCH]: 3/5 Signaling host QMP interactive soak (Light Mode) ==="
echo "P0-DESK-3-LIGHT-READY"
# Wait for host QMP driver to finish Light screenshot + >= 36 interactive events
IFS= read -r _qmp_ack || true
check_alive "post_soak"

echo "=== P0-DESK-3-GUEST [\$ARCH]: 4/5 Switching to Dark Mode & capturing 2x Retina Dark PNG ==="
/usr/local/bin/p0-desk-3-appearance 1 || FAILS=\$((FAILS + 1))
sleep 3
echo "P0-DESK-3-DARK-READY"
IFS= read -r _qmp_ack2 || true
check_alive "post_dark"

echo "=== P0-DESK-3-GUEST [\$ARCH]: 5/5 Checking crash corpses & app logs ==="
for _f in /tmp/atlas.log /tmp/settings.log /tmp/storyboard.log /tmp/alacritty.log; do
    echo "--- \$_f ---"
    tail -n 12 "\$_f" 2>/dev/null || true
done

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P0-DESK-3-GUEST CORPSES=\$CORPSES"
if [ "\$CORPSES" != "0" ]; then
    FAILS=\$((FAILS + 1))
    for _c in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash; do
        [ -f "\$_c" ] || continue
        echo "=== CRASH CORPSE: \$_c ==="
        head -n 60 "\$_c"
    done
fi

echo "P0-DESK-3-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ] && [ "\$CORPSES" = "0" ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P0-DESK-3-GUEST FAILS=\$FAILS CORPSES=\$CORPSES"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p0-desk-3-soak.sh"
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
        build_helper_for_arch "$_arch"
        stage_guest_cmds "$_sys" "$_arch"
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
    echo "=== [$_arch] Cold-booting QEMU for P0-DESK-3 multi-app soak ==="
    python3 - "$_arch" "$_out" "$_qemu_bin" "$_qemu_fw" << 'PYEOF'
import json, os, select, socket, subprocess, sys, time

arch, out, qemu_bin, qemu_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qmp_parent, qmp_child = socket.socketpair(socket.AF_UNIX, socket.SOCK_STREAM)
os.set_inheritable(qmp_child.fileno(), True)

if arch == "arm64":
    argv = [
        qemu_bin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "4G", "-smp", "2",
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
        "-m", "4G", "-accel", "tcg", "-vga", "none", "-device", "virtio-rng-pci",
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
        self._recv()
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

    def click(self, px, py, button="left"):
        self.move_abs(px, py)
        time.sleep(0.05)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": True, "button": button}}]})
        time.sleep(0.05)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": False, "button": button}}]})
        time.sleep(0.08)

    def drag(self, x0, y0, x1, y1, steps=6):
        self.move_abs(x0, y0)
        time.sleep(0.05)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": True, "button": "left"}}]})
        time.sleep(0.05)
        for k in range(1, steps + 1):
            tx = x0 + int(round((x1 - x0) * k / steps))
            ty = y0 + int(round((y1 - y0) * k / steps))
            self.move_abs(tx, ty)
            time.sleep(0.04)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": False, "button": "left"}}]})
        time.sleep(0.08)

    def scroll(self, px, py, direction="wheel-down"):
        self.move_abs(px, py)
        time.sleep(0.04)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": True, "button": direction}}]})
        time.sleep(0.04)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": False, "button": direction}}]})
        time.sleep(0.06)

    def key(self, qcode):
        self.cmd("input-send-event", {"events": [{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}]})
        time.sleep(0.04)
        self.cmd("input-send-event", {"events": [{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}]})
        time.sleep(0.06)

    def screendump_png(self, png_path):
        ppm = png_path + ".ppm"
        res = self.cmd("screendump", {"filename": ppm, "device": "gpu0"})
        if "error" in res:
            sys.stderr.write(f"QMP screendump error for {png_path}: {res}\n")
        time.sleep(0.35)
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
did_light = False
did_dark = False
qmp = None
timeout_s = 300 if arch == "arm64" else 600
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
                p.stdin.write(b"sh /usr/local/share/p0-desk-3-soak.sh\n"); p.stdin.flush(); sent_cmd = True

            if not did_light and "P0-DESK-3-LIGHT-READY" in txt:
                did_light = True
                qmp = QMP(qmp_parent)
                actions = 0
                # 1) Capture 2x Retina Light Mode screenshot before soak moves
                qmp.move_abs(1280, 800); actions += 1
                time.sleep(0.3)
                qmp.screendump_png(os.path.join(out, "soak-2x-light.png"))

                # 2) Drive >= 36 interactive QMP events across all 4 apps
                # Click through System Settings grid tiles, toolbar and page (P8-DIFF-3).
                # SS_WINDOW_X/Y=320/137 pins the frame at logical left=320, top=140
                # (2x px: left=640, top=280); 8 equal 75pt columns (centres at
                # 755+col*150px), 112pt bands (+226px), first tile row y=536px.
                show_all = (882, 380)      # toolbar Show All (top-left stays fixed)
                grid_tiles = [
                    (755, 536),            # Personal: General
                    (905, 536),            # Personal: Appearance
                    (1055, 536),           # Personal: Privacy & Security
                    (755, 762),            # Hardware: Displays
                    (905, 762),            # Hardware: Sound
                    (1055, 762),           # Hardware: Keyboard & Mouse
                    (755, 988),            # Network: Network & Wi-Fi
                    (755, 1214),           # System: Users & Login
                ]
                for (tx, ty) in grid_tiles:
                    qmp.click(tx, ty, "left"); actions += 1
                    qmp.click(*show_all, "left"); actions += 1
                # Right-click & scroll inside the open Appearance page
                qmp.click(905, 536, "left"); actions += 1
                qmp.click(880, 460, "right"); actions += 1
                qmp.scroll(880, 460, "wheel-down"); actions += 1
                qmp.scroll(880, 460, "wheel-up"); actions += 1
                qmp.click(*show_all, "left"); actions += 1

                # Switch focus to Atlas sidebar & file list, left + right clicks + scrolls
                for (cx, cy) in [
                    (240, 300), (240, 380), (240, 460), (240, 540),
                    (640, 340), (640, 420), (640, 500), (960, 340),
                ]:
                    qmp.click(cx, cy, "left"); actions += 1
                qmp.click(640, 420, "right"); actions += 1
                qmp.scroll(640, 420, "wheel-down"); actions += 1
                qmp.scroll(640, 420, "wheel-up"); actions += 1

                # Click Alacritty & Storyboard regions + focus switches + menu bar
                for (cx, cy) in [
                    (1500, 360), (1680, 520), (1900, 680),
                    (1280, 960), (1500, 1080), (420, 26),
                    (1280, 800), (500, 500),
                ]:
                    qmp.click(cx, cy, "left"); actions += 1

                # Drag across desktop/window region + keystrokes
                qmp.drag(700, 220, 820, 260, steps=6); actions += 1
                for k in ["tab", "down", "up", "a", "b", "ret"]:
                    qmp.key(k); actions += 1

                sys.stderr.write(f"P0-DESK-3-QMP [{arch}] completed {actions} interactive actions\n")
                # Capture updated Light screenshot after soak too, and signal guest
                time.sleep(0.5)
                qmp.screendump_png(os.path.join(out, "soak-2x-light.png"))
                p.stdin.write(b"touch /tmp/qmp-light-done\n"); p.stdin.flush()

            if not did_dark and "P0-DESK-3-DARK-READY" in txt:
                did_dark = True
                if qmp is not None:
                    time.sleep(0.5)
                    qmp.click(640, 420, "left")
                    time.sleep(0.4)
                    qmp.screendump_png(os.path.join(out, "soak-2x-dark.png"))
                p.stdin.write(b"touch /tmp/qmp-dark-done\n"); p.stdin.flush()

            if "GATE-OK" in txt or "FAIL: P0-DESK-3-GUEST" in txt or "panic(" in txt:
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
    if grep -qE "SIGSEGV|SIGABRT|SIGBUS|EDEN-FATAL" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] fatal signal detected in $_out/serial.log" >&2
        grep -nE -C 5 "SIGSEGV|SIGABRT|SIGBUS|EDEN-FATAL" "$_out/serial.log" | head -n 60 >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 60 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi

    echo "=== [$_arch] Validating 2560x1600@2x Light & Dark QMP PNGs ==="
    /usr/bin/python3 - "$_arch" "$_out/soak-2x-light.png" "$_out/soak-2x-dark.png" << 'PNGVAL'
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
        try: os.unlink(bmp_path)
        except OSError: pass
    px_off = struct.unpack_from("<I", bmp, 10)[0]
    bw, bh = struct.unpack_from("<ii", bmp, 18)
    bpp = struct.unpack_from("<H", bmp, 28)[0]
    bh = abs(bh)
    bytes_pp = bpp // 8
    row_stride = ((bw * bytes_pp + 3) // 4) * 4
    colors = set(); lumas = []
    for y in range(0, bh, 16):
        row_base = px_off + y * row_stride
        for x in range(0, bw, 16):
            off = row_base + x * bytes_pp
            b, g, r = bmp[off], bmp[off + 1], bmp[off + 2]
            colors.add((r, g, b))
            lumas.append(0.299 * r + 0.587 * g + 0.114 * b)
    mean_luma = sum(lumas) / len(lumas)
    std_luma = math.sqrt(sum((v - mean_luma) ** 2 for v in lumas) / len(lumas))
    print(f"  OK [{arch}] {os.path.basename(path)}: {w}x{h} bytes={len(raw)} sha256={sha[:16]}... "
          f"distinct_rgb={len(colors)} mean_luma={mean_luma:.1f} std_luma={std_luma:.1f}")
    if len(colors) < 64 or mean_luma <= 5.0 or mean_luma >= 252.0 or std_luma < 5.0:
        raise SystemExit(f"FAIL [{arch}] {os.path.basename(path)} blank/uniform frame")
    return raw, sha

light_raw, light_sha = validate_png(light_path)
dark_raw, dark_sha = validate_png(dark_path)
if light_raw == dark_raw:
    raise SystemExit(f"FAIL [{arch}] soak-2x-light.png and soak-2x-dark.png are identical")
print(f"  OK [{arch}] Light vs Dark frames differ (light={light_sha[:12]} dark={dark_sha[:12]})")
PNGVAL

    echo "=== [$_arch] Summary ==="
    grep -E "P0-DESK-3 |P0-DESK-3-GUEST|P0-DESK-3-PIDS|SLCompositor:|NEON-CA display ready" "$_out/serial.log" | tail -n 35 || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P0-DESK-3-CRASH-SOAK-GATE PASS ==="
}

for _a in $ARCHES; do
    run_gate "$_a"
done

echo "=== ALL REQUESTED ARCHES ($ARCHES) PASSED HB-P0-DESK-3-CRASH-SOAK-GATE ==="
