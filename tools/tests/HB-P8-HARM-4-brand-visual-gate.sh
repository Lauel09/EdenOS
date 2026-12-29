#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-HARM-4-brand-visual-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification & visual capture gate for P8-HARM-4:
#   - Static trademark-hygiene grep gate across all 7 owned CoreServices UI dirs
#   - Dual-arch build, staging, symlink (Atlas.app + Filer.app/Finder.app),
#     and binary hygiene (lipo -archs, otool -L)
#   - Dual-arch QEMU live desktop boot (SkyLightServer, SystemUIServer, Dock,
#     Atlas.app, System Settings.app --pane appearance)
#   - Live 8-state Harmony visual matrix (Modern/Classic x Light/Dark x Blur OFF/ON
#     + 6 Eden Accents) with QMP PNG screendump capture
#
# Usage:
#   sh tools/tests/HB-P8-HARM-4-brand-visual-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-harm4}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-harm4 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

echo "=== Static trademark-hygiene & polling grep gate across 7 owned CoreServices ==="
OWNED_DIRS="
$ROOT/CoreServices/Filer
$ROOT/CoreServices/SystemSettings
$ROOT/CoreServices/Dock
$ROOT/CoreServices/SystemUIServer
$ROOT/CoreServices/loginwindow
$ROOT/CoreServices/DiskImageMounter
$ROOT/CoreServices/Installer
"
STATIC_FAILS=0

check_zero_matches() {
    _label="$1"
    _pattern="$2"
    shift 2
    if grep -rnE "$_pattern" "$@" --include='*.c' --include='*.m' --include='*.h' --include='*.plist' 2>/dev/null; then
        echo "FAIL static hygiene [$_label]: forbidden pattern found" >&2
        STATIC_FAILS=$((STATIC_FAILS + 1))
    else
        echo "OK static hygiene [$_label]: 0 matches"
    fi
}

check_zero_matches "Macintosh HD" 'Macintosh HD' $OWNED_DIRS
check_zero_matches "Apple Silicon" 'Apple Silicon' $OWNED_DIRS
# #155: red/yellow/green traffic-light colors are required in both AppKit and SkyLightServer.
for _tl_file in "$ROOT/Frameworks/AppKit/NSThemeFrame.m" "$ROOT/CoreServices/SkyLightServer/SLChromeRender.c"; do
    for _tl_hex in FF5F57 FFBD2E 28C840; do
        if ! grep -q "$_tl_hex" "$_tl_file"; then
            echo "FAIL static check: missing traffic-light color $_tl_hex in $_tl_file" >&2
            STATIC_FAILS=$((STATIC_FAILS + 1))
        fi
    done
done
check_zero_matches "Apple menu title" '"Apple"' "$ROOT/CoreServices/SystemUIServer"
check_zero_matches "Finder UI fallback" '"Finder"' "$ROOT/CoreServices/Filer" "$ROOT/CoreServices/SystemUIServer" "$ROOT/CoreServices/Dock"
check_zero_matches "Duplicated AppleInterfaceStyle polling" 'CFPreferencesCopy(App)?Value.*AppleInterfaceStyle|objectForKey:@"AppleInterfaceStyle"' $OWNED_DIRS

if [ "$STATIC_FAILS" -ne 0 ]; then
    echo "FAIL: static trademark-hygiene gate failed ($STATIC_FAILS checks)" >&2
    exit 1
fi

build_gnu_apps() {
    echo "=== Building & staging GNU-Make CoreServices (Atlas/Filer, SystemSettings, DiskImageMounter, Installer) ==="
    for d in Filer SystemSettings DiskImageMounter Installer; do
        make -C "$ROOT/CoreServices/$d" stage
    done
}

build_bmake_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _ep=""
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"; _ep="$ROOT/out/amd64-bringup/bin"
    fi
    _wd="$_obj/tools"; mkdir -p "$_wd"
    for tool in clang clang++; do
        if [ -n "$CCACHE_BIN" ]; then
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexport CCACHE_DIR="%s/ccache"\nexec "%s" "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$BUILD" "$CCACHE_BIN" "$TC" "$tool" "$_tr" > "$_wd/$tool-$_arch"
        else
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$TC" "$tool" "$_tr" > "$_wd/$tool-$_arch"
        fi
        chmod +x "$_wd/$tool-$_arch"
    done

    echo "=== [$_arch] Building bmake CoreServices (loginwindow, SystemUIServer, Dock) + probe ==="
    (
        [ -n "$_ep" ] && [ -d "$_ep" ] && export PATH="$_ep:$PATH"
        export CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch"
        export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
        export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
        export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ CFLAGS="-Wno-incompatible-sysroot"
        unset MACOSX_DEPLOYMENT_TARGET

        if [ "$_arch" = "arm64" ]; then
            VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
            set --; export SUBDIR=""
            for v in $VARS; do val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && set -- "$@" "$v=$val"; done
            unset SUBDIR
            set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" MAKEOBJDIRPREFIX="$_obj" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
            for sub in loginwindow SystemUIServer Dock; do
                bmake -C "$ROOT/CoreServices/$sub" "$@" -j4 all
            done
        else
            for sub in loginwindow SystemUIServer Dock; do
                bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                    MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                    -j4 TOP_SUBDIR="CoreServices/$sub" all
            done
        fi
    )

    mkdir -p "$_sys/usr/local/bin"
    "$_wd/clang-$_arch" -O2 -Wall -Wextra \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -Wno-nullability-completeness \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -o "$_sys/usr/local/bin/HB-P8-HARM-4-probe" \
        "$ROOT/tools/tests/HB-P8-HARM-4-probe.c" \
        -framework SkyLight -framework CoreFoundation -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-HARM-4-probe"

    echo "=== [$_arch] Symlink & binary hygiene check (lipo -archs, otool -L) ==="
    _cs="$_sys/System/Library/CoreServices"
    for sym in Filer.app Finder.app; do
        _tgt=$(readlink "$_cs/$sym" 2>/dev/null || true)
        if [ "$_tgt" != "Atlas.app" ]; then
            echo "FAIL [$_arch] $_cs/$sym -> '$_tgt' (expected Atlas.app)" >&2
            exit 1
        fi
    done

    for f in \
        "$_cs/Atlas.app/Contents/MacOS/Atlas" \
        "$_sys/System/Applications/System Settings.app/Contents/MacOS/System Settings" \
        "$_cs/Dock.app/Contents/MacOS/Dock" \
        "$_cs/SystemUIServer" \
        "$_cs/loginwindow" \
        "$_cs/DiskImageMounter.app/Contents/MacOS/DiskImageMounter" \
        "$_cs/Installer.app/Contents/MacOS/Installer" \
        "$_sys/usr/local/bin/HB-P8-HARM-4-probe"; do
        if [ ! -f "$f" ]; then
            echo "FAIL [$_arch] missing staged binary: $f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        if otool -L "$f" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/"; then
            echo "FAIL [$_arch] host library path leak in $f:" >&2
            otool -L "$f" >&2
            exit 1
        fi
    done
    echo "OK [$_arch] all 7 CoreServices + probe staged cleanly (lipo=$_lipo_want, 0 host leaks, Atlas.app + Filer.app/Finder.app symlinks OK)"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-HARM4-GUEST: Verifying Atlas.app & symlinks ==="
for sym in Filer.app Finder.app; do
    T=$(readlink "/System/Library/CoreServices/$sym" 2>/dev/null || true)
    if [ "$T" = "Atlas.app" ]; then
        echo "P8-HARM4 OK symlink_$sym=Atlas.app"
    else
        echo "P8-HARM4 FAIL symlink_$sym=$T"
        FAILS=$((FAILS + 1))
    fi
done

echo "=== P8-HARM4-GUEST: Starting desktop session ==="
sleep 2
launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
pkill -x loginwindow 2>/dev/null || true
sleep 1

PID_BEFORE=$(pgrep -x SkyLightServer | head -n 1 || true)
echo "P8-HARM4-GUEST skylight_pid_before=${PID_BEFORE:-none}"
if [ -z "$PID_BEFORE" ]; then
    echo "P8-HARM4 FAIL skylight_not_running"
    FAILS=$((FAILS + 1))
fi

# Start SystemUIServer & Dock if not already running
if ! pgrep -x SystemUIServer >/dev/null 2>&1; then
    /System/Library/CoreServices/SystemUIServer >/tmp/sui.log 2>&1 &
fi
if ! pgrep -x Dock >/dev/null 2>&1; then
    /System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 &
fi
sleep 2

# Launch Atlas.app and System Settings.app (Appearance pane) side-by-side
ATLAS_WINDOW_X=20 ATLAS_WINDOW_Y=110 /System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas >/tmp/atlas.log 2>&1 &
sleep 2
SS_WINDOW_X=400 SS_WINDOW_Y=90 "/System/Applications/System Settings.app/Contents/MacOS/System Settings" --pane appearance >/tmp/settings.log 2>&1 &
sleep 5

_ss_pid=$(pgrep -f "System Settings" | head -n 1 || true)
echo "P8-HARM4-GUEST apps_running sui=$(pgrep -x SystemUIServer | head -n 1 || echo none) dock=$(pgrep -x Dock | head -n 1 || echo none) atlas=$(pgrep -x Atlas | head -n 1 || echo none) settings=${_ss_pid:-none}"
if [ -z "$_ss_pid" ]; then
    echo "=== /tmp/settings.log ==="
    cat /tmp/settings.log 2>/dev/null || true
    echo "=== System Settings crash ==="
    head -n 60 /Library/Logs/DiagnosticReports/System_Settings*.crash 2>/dev/null || true
fi

run_state() {
    _name="$1"
    _fam="$2"
    _dark="$3"
    _acc="$4"
    _blur="$5"
    /usr/local/bin/HB-P8-HARM-4-probe set "$_fam" "$_dark" "$_acc" "$_blur"
    _rc=$?
    if [ "$_rc" -ne 0 ]; then
        echo "P8-HARM4 FAIL state_$_name rc=$_rc"
        FAILS=$((FAILS + 1))
    else
        echo "P8-HARM4 OK state_$_name"
    fi
    sleep 3
    echo "P8-HARM4-CAPTURE $_name"
    sleep 2
}

run_state modern-light-blur-off   modern  0 0 0
run_state modern-light-blur-on    modern  0 1 1
run_state modern-dark-blur-off    modern  1 2 0
run_state modern-dark-blur-on     modern  1 3 1
run_state classic-light-blur-off  classic 0 4 0
run_state classic-light-blur-on   classic 0 5 1
run_state classic-dark-blur-off   classic 1 0 0
run_state classic-dark-blur-on    classic 1 1 1

# Return to default Harmony Modern Light Blur OFF and verify cache_bytes == 0
/usr/local/bin/HB-P8-HARM-4-probe set modern 0 0 0 || FAILS=$((FAILS + 1))

PID_AFTER=$(pgrep -x SkyLightServer | head -n 1 || true)
echo "P8-HARM4-GUEST skylight_pid_after=${PID_AFTER:-none}"
if [ -n "$PID_BEFORE" ] && [ "$PID_BEFORE" = "$PID_AFTER" ]; then
    echo "P8-HARM4 OK live_ipc_no_server_restart"
else
    echo "P8-HARM4 FAIL live_ipc_no_server_restart (before=$PID_BEFORE after=$PID_AFTER)"
    FAILS=$((FAILS + 1))
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-HARM4-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-HARM4-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-HARM4-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    _shots="$_out/screenshots"
    mkdir -p "$_out" "$_shots"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/qmp.sock"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log" "$_shots"/*.ppm "$_shots"/*.png

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    if [ "${REUSE_IMG:-0}" != "1" ] || [ ! -f "$_out/gate.hfs.img" ]; then
        acquire_lock
        stage_guest_cmds "$_sys"
        sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
            --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
        release_lock
    fi

    echo "=== [$_arch] Cold-booting QEMU with QMP screenshot capture ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" "$_shots" << 'PYEOF'
import hashlib, json, os, re, select, socket, subprocess, sys, time

arch, out, shots = sys.argv[1], sys.argv[2], sys.argv[3]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qmp_sock_path = os.path.join(out, "qmp.sock")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "6G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=2560,yres=1600",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "4G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-qmp", f"unix:{qmp_sock_path},server=on,wait=off",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

qmp = None
qmp_f = None
def connect_qmp():
    global qmp, qmp_f
    for _ in range(50):
        if os.path.exists(qmp_sock_path):
            try:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.settimeout(10.0)
                s.connect(qmp_sock_path)
                f = s.makefile("rwb", buffering=0)
                f.readline() # greeting
                f.write(b'{"execute":"qmp_capabilities"}\n')
                f.readline()
                qmp, qmp_f = s, f
                return True
            except Exception as e:
                last_err = str(e)
                time.sleep(0.1)
        else:
            time.sleep(0.1)
    print(f"[{arch}] connect_qmp FAILED: {locals().get('last_err', 'no socket')}", flush=True)
    return False

def qmp_screendump(name):
    if qmp_f is None and not connect_qmp():
        return None
    ppm_path = os.path.join(shots, f"{name}.ppm")
    png_path = os.path.join(shots, f"{name}.png")
    cmd = json.dumps({"execute": "screendump", "arguments": {"filename": ppm_path}}) + "\n"
    qmp_f.write(cmd.encode("utf-8"))
    for _ in range(20):
        line = qmp_f.readline()
        if not line:
            break
        obj = json.loads(line.decode("utf-8", "replace"))
        if "return" in obj or "error" in obj:
            if "error" in obj:
                print(f"[{arch}] qmp screendump error: {obj}", flush=True)
            break
    if os.path.exists(ppm_path):
        r = subprocess.run(["sips", "-s", "format", "png", ppm_path, "--out", png_path],
                           capture_output=True)
        if r.returncode != 0 or not os.path.exists(png_path):
            print(f"[{arch}] sips failed rc={r.returncode}: {r.stderr.decode('utf-8','replace')}", flush=True)
        h = hashlib.sha256(open(ppm_path, "rb").read()).hexdigest()[:12]
        os.remove(ppm_path)
        return (png_path, h)
    print(f"[{arch}] qmp screendump did not create {ppm_path}", flush=True)
    return None

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
captured = {}
scan_pos = 0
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
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            for m in re.finditer(r"P8-HARM4-CAPTURE ([a-z0-9-]+)\r*\n", txt[scan_pos:]):
                st_name = m.group(1)
                if st_name not in captured:
                    res = qmp_screendump(st_name)
                    if res:
                        captured[st_name] = res[1]
                        print(f"[{arch}] captured {st_name}.png sha256={res[1]}", flush=True)
            scan_pos = max(0, len(txt) - 64)
            if "GATE-OK" in txt or "FAIL: P8-HARM4-GUEST" in txt or "panic(" in txt:
                break
finally:
    if qmp is not None:
        try: qmp.close()
        except Exception: pass
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()

with open(os.path.join(shots, "manifest.json"), "w") as mf:
    json.dump(captured, mf, indent=2, sort_keys=True)
print(f"[{arch}] total_captured={len(captured)}", flush=True)
PYEOF

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 60 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    for st in modern-light-blur-off modern-light-blur-on modern-dark-blur-off modern-dark-blur-on \
              classic-light-blur-off classic-light-blur-on classic-dark-blur-off classic-dark-blur-on; do
        if [ ! -s "$_shots/$st.png" ]; then
            echo "FAIL [$_arch] missing or empty screenshot $_shots/$st.png" >&2
            cleanup_gate
            exit 1
        fi
    done
    grep "P8-HARM4" "$_out/serial.log" || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-HARM-4-BRAND-VISUAL-GATE PASS (8 screenshots in $_shots) ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    build_gnu_apps
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_bmake_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_bmake_arch amd64
    release_lock
fi

if [ "${BUILD_ONLY:-0}" = "1" ]; then
    echo "HB-P8-HARM4-BUILD-PASS"
    exit 0
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-HARM-4-BRAND-VISUAL-GATE-ALL-PASS"
