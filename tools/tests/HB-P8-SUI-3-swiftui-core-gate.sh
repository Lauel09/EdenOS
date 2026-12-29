#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-SUI-3-swiftui-core-gate.sh — Dual-arch (arm64 HVF + amd64 TCG) ABI,
# functional, crash, and 2x Retina Light+Dark QMP visual gate for P8-SUI-3:
#   - SwiftUICore.framework + SwiftUI.framework (OpenSwiftUI MIT + AppKit/Harmony Bridge)
#
# Usage:
#   sh tools/tests/HB-P8-SUI-3-swiftui-core-gate.sh [--arch arm64|amd64|both] [--skip-build]

set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
SKIP_BUILD=0
SKIP_IMAGE=0
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        --skip-image) SKIP_IMAGE=1; shift ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--skip-build] [--skip-image]"
            exit 0
            ;;
        *) echo "FAIL: unknown argument: $1" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
COORD="${EDEN_COORD_DIR:-$PARENT/coord}"
LOCK="$COORD/buildlock"
OUT_BASE="${P8_SUI3_OUT:-/tmp/hb-p8-sui-3-gate}"
SDK=$(xcrun --show-sdk-path)
APP_SRC="$ROOT/tools/tests/HB-P8-SUI-3-swiftui-app.swift"
OAG_SRC="$ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
OC_INC="$ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
SUICORE_INC="$ROOT/Frameworks/SwiftUICore/EdenSwiftUICore/include"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"

mkdir -p "$OUT_BASE" "$COORD"

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$LOCK"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    [ "$CREATED_X86_ALLOW" = 0 ] || { rm -f "$X86_ALLOW"; CREATED_X86_ALLOW=0; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$LOCK"; continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-SUI-3 FAIL: buildlock timeout" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-SUI-3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$LOCK"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-SUI-3 FAIL: bootslot timeout" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-SUI-3 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P8-SUI-3: acquired bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

if [ "$SKIP_BUILD" = 0 ]; then
    echo "=== HB-P8-SUI-3: 1/4 Building SwiftUICore + SwiftUI ($ARCH_MODE) ==="
    sh "$ROOT/tools/build-swiftui.sh" --arch "$ARCH_MODE"
fi

echo "=== HB-P8-SUI-3: 2/4 ABI & Hygiene Audit ($ARCHES) ==="
for _a in $ARCHES; do
    _want="arm64"; [ "$_a" = "amd64" ] && _want="x86_64"
    _sr="$BUILD/sysroot-$_a"
    _sdk="$BUILD/sdk-edenos-$_a"

    _core_bin="$_sr/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"
    _ui_bin="$_sr/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"

    for entry in \
        "$_core_bin|/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore" \
        "$_ui_bin|/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"
    do
        _path="${entry%%|*}"
        _exp_id="${entry#*|}"
        [ -f "$_path" ] || { echo "FAIL [$_a]: missing $_path" >&2; exit 1; }
        _la=$(lipo -archs "$_path")
        [ "$_la" = "$_want" ] || { echo "FAIL [$_a]: $_path lipo=$_la != $_want" >&2; exit 1; }
        _id=$(otool -D "$_path" | tail -n +2 | head -n 1)
        [ "$_id" = "$_exp_id" ] || { echo "FAIL [$_a]: $_path id=$_id != $_exp_id" >&2; exit 1; }
        if otool -L "$_path" | tail -n +2 | grep -qE '/Users/|/opt/homebrew|/usr/local|@rpath|/Library/Developer|/Applications/Xcode'; then
            echo "FAIL [$_a]: $_path has forbidden host library leak:" >&2
            otool -L "$_path" >&2
            exit 1
        fi
    done

    for modfile in \
        "$_sr/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules/SwiftUICore.swiftmodule/${_want}-apple-macos.swiftmodule" \
        "$_sr/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules/SwiftUICore.swiftmodule/${_want}-apple-macos.swiftinterface" \
        "$_sr/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules/SwiftUI.swiftmodule/${_want}-apple-macos.swiftmodule" \
        "$_sr/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules/SwiftUI.swiftmodule/${_want}-apple-macos.swiftinterface"
    do
        [ -s "$modfile" ] || { echo "FAIL [$_a]: missing module artifact $modfile" >&2; exit 1; }
    done

    echo "  [$_a] SwiftUICore + SwiftUI ABI hygiene (arch=$_want, ids=ok, modules=ok, host_leaks=0): PASS"
done

echo "=== HB-P8-SUI-3: 3/4 Cross-compiling live SwiftUI test app ($ARCHES) ==="
for _a in $ARCHES; do
    if [ "$_a" = "arm64" ]; then
        _want="arm64"
        _target="arm64-apple-macos14.0"
        _swift_extra=""
    else
        _want="x86_64"
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi
    _sr="$BUILD/sysroot-$_a"
    _sdk="$BUILD/sdk-edenos-$_a"
    _obj="$BUILD/obj-swiftui-$_a"
    _out="$OUT_BASE/$_a"
    mkdir -p "$_out"
    _bin="$_out/HB-P8-SUI-3-swiftui-app"

    xcrun swiftc -O -parse-as-library \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -target "$_target" -sdk "$SDK" $_swift_extra \
        -F "$_sdk/System/Library/PrivateFrameworks" \
        -I "$_sdk/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules" \
        -I "$_sdk/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules" \
        -I "$_sdk/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$_sdk/System/Library/Frameworks/Combine.framework/Versions/A/Modules" \
        -I "$_sdk/usr/lib/swift" \
        -I "$OC_INC" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -I "$SUICORE_INC" \
        -I "$_obj/spi_inc" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        "$APP_SRC" \
        "$_sr/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI" \
        "$_sr/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore" \
        "$_sr/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph" \
        "$_sr/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
        "$_sr/usr/lib/swift/libswiftObservation.dylib" \
        -framework AppKit -framework QuartzCore -framework CoreGraphics -framework CoreText -framework Foundation \
        -o "$_bin"

    for dep in libswiftCore.dylib libswiftDarwin.dylib libswiftDispatch.dylib libswiftObjectiveC.dylib \
               libswiftCoreFoundation.dylib libswiftCoreGraphics.dylib libswiftFoundation.dylib \
               libswiftObservation.dylib libswiftQuartzCore.dylib libswiftAppKit.dylib \
               libswift_Concurrency.dylib libswift_StringProcessing.dylib libswift_errno.dylib; do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$_bin" 2>/dev/null || true
    done
    codesign -f -s - "$_bin" 2>/dev/null || true

    _la=$(lipo -archs "$_bin")
    [ "$_la" = "$_want" ] || { echo "FAIL [$_a]: app lipo=$_la != $_want" >&2; exit 1; }
    if otool -L "$_bin" | tail -n +2 | grep -qE '/Users/|/opt/homebrew|/usr/local|@rpath|/Library/Developer|/Applications/Xcode'; then
        echo "FAIL [$_a]: app has forbidden host library leak:" >&2
        otool -L "$_bin" >&2
        exit 1
    fi
    echo "  [$_a] compiled HB-P8-SUI-3-swiftui-app (arch=$_la, host_leaks=0): PASS"
done

run_guest_arch() {
    _arch="$1"
    _mka="arm64"; [ "$_arch" = "amd64" ] && _mka="x86_64"
    _sr="$BUILD/sysroot-$_arch"
    _out="$OUT_BASE/$_arch"
    _shots="$_out/screenshots"
    mkdir -p "$_out" "$_shots"
    rm -f "$_out/serial.log" "$_out/qemu.log" "$_out/qmp.sock" "$_shots"/*.png "$_shots"/*.ppm

    echo "=== HB-P8-SUI-3: 4/4 [$_arch] Staging app, building image & cold-booting QEMU ==="
    acquire_buildlock
    mkdir -p "$_sr/usr/local/bin" "$_sr/usr/local/share"
    cp -f "$_out/HB-P8-SUI-3-swiftui-app" "$_sr/usr/local/bin/HB-P8-SUI-3-swiftui-app"
    chmod 755 "$_sr/usr/local/bin/HB-P8-SUI-3-swiftui-app"

    cat > "$_sr/usr/local/share/hb-p8-sui-3-guest.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
pkill -x loginwindow 2>/dev/null || true
sleep 1

echo "=== HB-P8-SUI-3-GUEST: 1/3 Running functional & AttributeGraph self-test ==="
/usr/local/bin/HB-P8-SUI-3-swiftui-app --self-test > /tmp/sui3-selftest.log 2>&1
RC=$?
cat /tmp/sui3-selftest.log
if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" /tmp/sui3-selftest.log || ! grep -q "^HB-P8-SUI-3-SELF-TEST-DONE$" /tmp/sui3-selftest.log; then
    echo "HB-P8-SUI-3-GUEST FAIL selftest rc=$RC"
    FAILS=$((FAILS + 1))
fi

echo "=== HB-P8-SUI-3-GUEST: 2/3 Launching live SwiftUI GUI (Harmony Light) ==="
case "$(uname -m)" in
    arm64|aarch64) GUI_WAIT=45 ;;
    *)             GUI_WAIT=150 ;;
esac
if ! pgrep -x SystemUIServer >/dev/null 2>&1; then
    /System/Library/CoreServices/SystemUIServer >/tmp/sui.log 2>&1 &
fi
if ! pgrep -x Dock >/dev/null 2>&1; then
    /System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 &
fi
sleep 2

# Ensure Harmony Modern Light, backdrop_blur=off
if [ -x /usr/local/bin/HB-P8-HARM-4-probe ]; then
    /usr/local/bin/HB-P8-HARM-4-probe set modern 0 0 0 >/dev/null 2>&1 || true
fi
sleep 1

/usr/local/bin/HB-P8-SUI-3-swiftui-app --appearance light >/tmp/sui3-gui-light.log 2>&1 &
GUI_PID=$!
_w=0
while [ "$_w" -lt "$GUI_WAIT" ]; do
    if grep -q "HB-P8-SUI-3-GUI-READY count=3" /tmp/sui3-gui-light.log 2>/dev/null; then
        break
    fi
    kill -0 "$GUI_PID" 2>/dev/null || break
    sleep 1
    _w=$((_w + 1))
done
sleep 2
cat /tmp/sui3-gui-light.log
if ! kill -0 "$GUI_PID" 2>/dev/null || ! grep -q "HB-P8-SUI-3-GUI-READY count=3" /tmp/sui3-gui-light.log; then
    echo "HB-P8-SUI-3-GUEST FAIL gui_light_not_ready"
    FAILS=$((FAILS + 1))
fi
echo "HB-P8-SUI-3-CAPTURE light"
sleep 3
kill "$GUI_PID" 2>/dev/null || true
wait "$GUI_PID" 2>/dev/null || true

echo "=== HB-P8-SUI-3-GUEST: 3/3 Launching live SwiftUI GUI (Harmony Dark) ==="
if [ -x /usr/local/bin/HB-P8-HARM-4-probe ]; then
    /usr/local/bin/HB-P8-HARM-4-probe set modern 1 0 0 >/dev/null 2>&1 || true
fi
sleep 1

/usr/local/bin/HB-P8-SUI-3-swiftui-app --appearance dark >/tmp/sui3-gui-dark.log 2>&1 &
GUI_PID=$!
_w=0
while [ "$_w" -lt "$GUI_WAIT" ]; do
    if grep -q "HB-P8-SUI-3-GUI-READY count=3" /tmp/sui3-gui-dark.log 2>/dev/null; then
        break
    fi
    kill -0 "$GUI_PID" 2>/dev/null || break
    sleep 1
    _w=$((_w + 1))
done
sleep 2
cat /tmp/sui3-gui-dark.log
if ! kill -0 "$GUI_PID" 2>/dev/null || ! grep -q "HB-P8-SUI-3-GUI-READY count=3" /tmp/sui3-gui-dark.log; then
    echo "HB-P8-SUI-3-GUEST FAIL gui_dark_not_ready"
    FAILS=$((FAILS + 1))
fi
echo "HB-P8-SUI-3-CAPTURE dark"
sleep 3
kill "$GUI_PID" 2>/dev/null || true
wait "$GUI_PID" 2>/dev/null || true

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "HB-P8-SUI-3-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "HB-P8-SUI-3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "HB-P8-SUI-3-GUEST-PASS"
    exit 0
fi
echo "HB-P8-SUI-3-GUEST-FAIL"
exit 1
GUEST
    chmod 755 "$_sr/usr/local/share/hb-p8-sui-3-guest.sh"

    if [ "$SKIP_IMAGE" = 0 ] || [ ! -s "$_out/gate.esp.img" ] || [ ! -s "$_out/gate.hfs.img" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
            --root "$_sr" --boot-args "serial=3" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
            echo "FAIL [$_arch]: mkimage failed" >&2
            tail -n 30 "$_out/mkimage.log" >&2
            exit 1
        }
    else
        echo "  [$_arch] reusing existing gate.esp.img + gate.hfs.img (--skip-image)"
    fi
    release_buildlock

    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-SUI-3 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" "$_shots" << 'PYEOF'
import hashlib, json, os, re, select, subprocess, sys, time

arch, out, shots = sys.argv[1], sys.argv[2], sys.argv[3]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qmp_base = os.path.join(out, "qmp_pipe")
qmp_in = qmp_base + ".in"
qmp_out = qmp_base + ".out"
for pth in (qmp_in, qmp_out):
    if os.path.exists(pth):
        os.unlink(pth)
    os.mkfifo(pth)

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "4G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,id=gpu0,xres=2560,yres=1600",
    ]
    timeout_s = 240
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-vga", "none", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-device", "virtio-gpu-pci,id=gpu0,xres=1280,yres=800",
    ]
    timeout_s = 540

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-chardev", f"pipe,id=qmp0,path={qmp_base}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

qmp_r_fd = os.open(qmp_out, os.O_RDONLY | os.O_NONBLOCK)
qmp_w_fd = os.open(qmp_in, os.O_RDWR | os.O_NONBLOCK)

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)

qmp_ready = False
qmp_rbuf = bytearray()
def qmp_readline(timeout=15.0):
    dl = time.time() + timeout
    while time.time() < dl:
        nl = qmp_rbuf.find(b"\n")
        if nl >= 0:
            line = bytes(qmp_rbuf[:nl + 1])
            del qmp_rbuf[:nl + 1]
            return line
        r, _, _ = select.select([qmp_r_fd], [], [], 0.2)
        if r:
            try:
                chunk = os.read(qmp_r_fd, 4096)
                if chunk:
                    qmp_rbuf.extend(chunk)
            except BlockingIOError:
                pass
    return b""

def connect_qmp():
    global qmp_ready
    if qmp_ready:
        return True
    greeting = qmp_readline(15.0)
    if not greeting:
        return False
    os.write(qmp_w_fd, b'{"execute":"qmp_capabilities"}\n')
    resp = qmp_readline(15.0)
    qmp_ready = bool(resp)
    return qmp_ready

def qmp_screendump(name):
    if not connect_qmp():
        return None
    ppm_path = os.path.join(shots, f"{name}.ppm")
    png_path = os.path.join(shots, f"{name}.png")
    cmd = json.dumps({"execute": "screendump", "arguments": {"filename": ppm_path, "device": "gpu0"}}) + "\n"
    os.write(qmp_w_fd, cmd.encode("utf-8"))
    for _ in range(20):
        line = qmp_readline(15.0)
        if not line:
            break
        obj = json.loads(line.decode("utf-8", "replace"))
        if "return" in obj or "error" in obj:
            break
    if os.path.exists(ppm_path):
        subprocess.run(["sips", "-s", "format", "png", ppm_path, "--out", png_path], capture_output=True)
        h = hashlib.sha256(open(ppm_path, "rb").read()).hexdigest()[:12]
        os.remove(ppm_path)
        return (png_path, h)
    return None

buf = bytearray()
sent_login = False
login_t = 0.0
last_poke_t = 0.0
sent_cmd = False
captured = {}
scan_pos = 0
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        now = time.time()
        if sent_login and not sent_cmd and (now - login_t) > 10.0 and (now - last_poke_t) > 8.0:
            p.stdin.write(b"\n"); p.stdin.flush(); last_poke_t = now
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt[-2000:]:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True; login_t = time.time(); last_poke_t = login_t
            elif sent_login and not sent_cmd and ("root@localhost" in txt[-500:] or "#" in txt[-160:] or "$" in txt[-160:]):
                p.stdin.write(b"sh /usr/local/share/hb-p8-sui-3-guest.sh\n"); p.stdin.flush(); sent_cmd = True
            for m in re.finditer(r"HB-P8-SUI-3-CAPTURE ([a-z0-9_-]+)\r*\n", txt[scan_pos:]):
                st = m.group(1)
                if st not in captured:
                    res = qmp_screendump(st)
                    if res:
                        captured[st] = res[1]
                        print(f"  [{arch}] captured {st}.png sha256={res[1]}", flush=True)
            scan_pos = max(0, len(txt) - 64)
            if "HB-P8-SUI-3-GUEST-PASS" in txt or "HB-P8-SUI-3-GUEST-FAIL" in txt or "panic(" in txt:
                break
finally:
    for fd in (qmp_r_fd, qmp_w_fd):
        try: os.close(fd)
        except Exception: pass
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()

with open(os.path.join(shots, "manifest.json"), "w") as mf:
    json.dump(captured, mf, indent=2, sort_keys=True)
print(f"  [{arch}] total_screenshots={len(captured)}", flush=True)
PYEOF
    release_bootslot

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch]: kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        exit 1
    fi
    if ! grep -q "HB-P8-SUI-3-GUEST-PASS" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch]: guest gate failed (see $_out/serial.log)" >&2
        tail -n 60 "$_out/serial.log" >&2
        exit 1
    fi
    for st in light dark; do
        [ -s "$_shots/$st.png" ] || { echo "FAIL [$_arch]: missing $_shots/$st.png" >&2; exit 1; }
    done
    grep -E "CHECK |HB-P8-SUI-3-" "$_out/serial.log" || true
    echo "=== HB-P8-SUI-3 [$_arch]: PASS (FAILS=0, CORPSES=0, screenshots=$_shots) ==="
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P8-SUI-3 ALL ARCHES ($ARCHES): PASS (FAILS=0) ==="
