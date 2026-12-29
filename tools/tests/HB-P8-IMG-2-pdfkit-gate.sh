#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-IMG-2-pdfkit-gate.sh — Dual-arch (arm64 HVF + amd64 TCG) verification
# & 2x Retina Light/Dark QMP screenshot capture gate for EdenOS P8-IMG-2
# (Standalone PDFKit.framework over upstream PDFium).
#
# Usage:
#   sh tools/tests/HB-P8-IMG-2-pdfkit-gate.sh [--arch arm64|amd64|both]

set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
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
    *) echo "FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
CLANG="$TC/usr/bin/clang"
LD64="$TC/usr/bin/ld64"
APPLE_SDK=$(xcrun --show-sdk-path)
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"

OUT_BASE="${GATE_OUT:-/tmp/HB-P8-img2}"
mkdir -p "$OUT_BASE" "$COORD"

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup_all() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    [ "$CREATED_X86_ALLOW" = 0 ] || { rm -f "$X86_ALLOW"; CREATED_X86_ALLOW=0; }
}
trap cleanup_all EXIT INT TERM

acquire_lock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$COORD/buildlock"; continue; }
        [ "$(date +%s)" -lt "$_dl" ] || { echo "FAIL: buildlock timeout" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-img2 %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}
release_lock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "FAIL: bootslot timeout" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-img2 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() { [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }; }

build_and_stage_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"
        _sys="$BUILD/sysroot-arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _arch_cflags=""
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"
        _sys="$BUILD/sysroot-amd64"
        _sdk="$ROOT/out/amd64-sdk"
        _arch_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2"
    fi

    if [ "${SKIP_BUILD:-0}" != "1" ]; then
        sh "$ROOT/tools/build-pdfkit.sh" --arch "$_arch"
    fi

    echo "=== [$_arch] Compiling HB-P8-IMG-2-pdfkit-probe ==="
    mkdir -p "$_sys/usr/local/bin" "$OUT_BASE/objs"
    unset MACOSX_DEPLOYMENT_TARGET
    "$CLANG" -x objective-c -fobjc-arc -fblocks -O2 \
        -Wall -Wno-deprecated-declarations -Wno-nullability-completeness \
        -arch "$_ta" --target="$_tr" $_arch_cflags \
        -isysroot "$APPLE_SDK" -mmacos-version-min=11.0 \
        -I"$_sys/System/Library/Frameworks/PDFKit.framework/Headers" \
        -c "$ROOT/tools/tests/HB-P8-IMG-2-pdfkit-probe.m" \
        -o "$OUT_BASE/objs/probe-$_arch.o"

    "$CLANG" -arch "$_ta" --target="$_tr" $_arch_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$LD64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        "$OUT_BASE/objs/probe-$_arch.o" \
        -framework PDFKit -framework AppKit -framework CoreGraphics \
        -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem -lm \
        -o "$_sys/usr/local/bin/HB-P8-IMG-2-pdfkit-probe"
    chmod 755 "$_sys/usr/local/bin/HB-P8-IMG-2-pdfkit-probe"

    _pbin="$_sys/usr/local/bin/HB-P8-IMG-2-pdfkit-probe"
    _la=$(lipo -archs "$_pbin")
    [ "$_la" = "$_ta" ] || { echo "FAIL [$_arch]: probe lipo=$_la want=$_ta" >&2; exit 1; }
    if otool -L "$_pbin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/|@rpath'; then
        echo "FAIL [$_arch]: probe has forbidden host/@rpath leak:" >&2
        otool -L "$_pbin" >&2
        exit 1
    fi
    if ! otool -L "$_pbin" | tail -n +2 | grep -q '/System/Library/Frameworks/PDFKit.framework/Versions/A/PDFKit'; then
        echo "FAIL [$_arch]: probe does not link PDFKit.framework:" >&2
        otool -L "$_pbin" >&2
        exit 1
    fi
    echo "  [$_arch] probe hygiene (arch=$_la, PDFKit=linked, host_leaks=0): PASS"
}

stage_guest_cmds() {
    _sys="$1"
    _capture_gui="$2"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-pdfkit.sh" << GUEST
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-IMG-2-GUEST: Running PDFKit verification probe ==="
/usr/local/bin/HB-P8-IMG-2-pdfkit-probe
PROBE_RC=\$?
echo "P8-IMG-2-GUEST probe_rc=\$PROBE_RC"
[ "\$PROBE_RC" -eq 0 ] || FAILS=\$((FAILS + 1))

if [ "$_capture_gui" = "1" ]; then
    echo "=== P8-IMG-2-GUEST: Capturing 2x Retina Light & Dark GUI screenshots ==="
    sleep 1
    launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
    pkill -x loginwindow 2>/dev/null || true
    sleep 1
    if ! pgrep -x SystemUIServer >/dev/null 2>&1; then
        /System/Library/CoreServices/SystemUIServer >/tmp/sui.log 2>&1 &
    fi
    if ! pgrep -x Dock >/dev/null 2>&1; then
        /System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 &
    fi
    sleep 2

    # Light Mode
    if [ -x /usr/local/bin/HB-P8-HARM-4-probe ]; then
        /usr/local/bin/HB-P8-HARM-4-probe set modern 0 0 0 >/dev/null 2>&1 || true
    fi
    defaults delete NSGlobalDomain AppleInterfaceStyle 2>/dev/null || true
    /usr/local/bin/HB-P8-IMG-2-pdfkit-probe --gui >/tmp/pdfkit-gui-light.log 2>&1 &
    GUI_PID=\$!
    sleep 5
    cat /tmp/pdfkit-gui-light.log 2>/dev/null || true
    echo "P8-IMG2-CAPTURE pdfkit-light-2x"
    sleep 2
    kill "\$GUI_PID" 2>/dev/null || true
    wait "\$GUI_PID" 2>/dev/null || true

    # Dark Mode
    if [ -x /usr/local/bin/HB-P8-HARM-4-probe ]; then
        /usr/local/bin/HB-P8-HARM-4-probe set modern 1 0 0 >/dev/null 2>&1 || true
    fi
    defaults write NSGlobalDomain AppleInterfaceStyle Dark 2>/dev/null || true
    /usr/local/bin/HB-P8-IMG-2-pdfkit-probe --gui --dark >/tmp/pdfkit-gui-dark.log 2>&1 &
    GUI_PID=\$!
    sleep 5
    cat /tmp/pdfkit-gui-dark.log 2>/dev/null || true
    echo "P8-IMG2-CAPTURE pdfkit-dark-2x"
    sleep 2
    kill "\$GUI_PID" 2>/dev/null || true
    wait "\$GUI_PID" 2>/dev/null || true
fi

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-IMG-2-GUEST crash_corpses=\$CORPSES"
[ "\$CORPSES" = "0" ] || FAILS=\$((FAILS + 1))

echo "P8-IMG-2-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-IMG-2-GUEST FAILS=\$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-pdfkit.sh"
}

run_gate_arch() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    _shots="$_out/screenshots"
    mkdir -p "$_out" "$_shots"
    rm -f "$_out/serial.log" "$_out/qemu.log" "$_out/qmp.sock" "$_shots"/*.ppm "$_shots"/*.png

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
        _cap_gui="${CAPTURE_GUI:-1}"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
        _cap_gui="0"
    fi

    if [ "${REUSE_IMG:-0}" = "1" ] && [ -s "$_out/gate.esp.img" ] && [ -s "$_out/gate.hfs.img" ]; then
        echo "=== [$_arch] Reusing existing disk images in $_out ==="
    else
        acquire_lock
        stage_guest_cmds "$_sys" "$_cap_gui"
        sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
            --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
        release_lock
    fi

    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-img2 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    echo "=== [$_arch] Cold-booting QEMU (gui_capture=$_cap_gui) ==="
    eden_qemu_select "$_arch" --firmware
    python3 -u - "$_arch" "$_out" "$_shots" "$_cap_gui" "$QB" << 'PYEOF'
import hashlib, json, os, re, select, subprocess, sys, time

arch, out, shots, cap_gui, qb = sys.argv[1], sys.argv[2], sys.argv[3], (sys.argv[4] == "1"), sys.argv[5]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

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
        "-device", "virtio-gpu-pci,xres=2560,yres=1600",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-vga", "none", "-device", "VGA,xres=1280,yres=800",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-chardev", f"pipe,id=qmp0,path={qb}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)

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

def qmp_screendump(name):
    ppm_path = os.path.join(shots, f"{name}.ppm")
    png_path = os.path.join(shots, f"{name}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm_path}})
    if os.path.exists(ppm_path):
        subprocess.run(["sips", "-s", "format", "png", ppm_path, "--out", png_path], capture_output=True)
        h = hashlib.sha256(open(ppm_path, "rb").read()).hexdigest()[:12]
        os.remove(ppm_path)
        return (png_path, h)
    return None

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
captured = {}
scan_pos = 0
timeout_s = 240 if arch == "arm64" else 480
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
                p.stdin.write(b"sh /usr/local/share/gate-pdfkit.sh\n"); p.stdin.flush(); sent_cmd = True
            if cap_gui:
                for m in re.finditer(r"P8-IMG2-CAPTURE ([a-z0-9-]+)\r*\n", txt[scan_pos:]):
                    st_name = m.group(1)
                    if st_name not in captured:
                        res = qmp_screendump(st_name)
                        if res:
                            captured[st_name] = res[1]
                            print(f"[{arch}] captured {st_name}.png sha256={res[1]}", flush=True)
            scan_pos = max(0, len(txt) - 64)
            if "GATE-OK" in txt or "FAIL: P8-IMG-2-GUEST" in txt or "panic(" in txt:
                break
finally:
    try:
        qcmd({"execute": "quit"})
    except Exception:
        pass
    try: p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    try: os.close(qw)
    except Exception: pass
    try: os.close(qr)
    except Exception: pass
    ser.close()
PYEOF

    rm -f "${QB}.in" "${QB}.out"
    release_bootslot

    if grep -qE "panic\(|EXC_CORPSE_NOTIFY|Fatal trap|Segmentation fault|Abort trap" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] panic/crash detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        exit 1
    fi
    grep -E "^(CHECK |=== HB-P8-IMG-2|P8-IMG-2-GUEST|PDFKIT_GUI_READY)" "$_out/serial.log" || true
    if [ "$_cap_gui" = "1" ]; then
        for st in pdfkit-light-2x pdfkit-dark-2x; do
            if [ ! -s "$_shots/$st.png" ]; then
                echo "FAIL [$_arch] missing screenshot $_shots/$st.png" >&2
                exit 1
            fi
        done
        echo "  [$_arch] 2x Retina Light/Dark screenshots saved in $_shots"
    fi
    echo "=== [$_arch] HB-P8-IMG-2-PDFKIT-GATE PASS ==="
}

if [ "${REUSE_IMG:-0}" != "1" ]; then
    acquire_lock
    for _a in $ARCHES; do
        build_and_stage_arch "$_a"
    done
    release_lock
fi

for _a in $ARCHES; do
    run_gate_arch "$_a"
done

echo "HB-P8-IMG-2-PDFKIT-GATE-ALL-PASS"
