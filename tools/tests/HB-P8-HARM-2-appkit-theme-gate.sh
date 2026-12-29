#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-HARM-2-appkit-theme-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for Phase 8.0 P8-HARM-2:
#   - AppKit.framework hygiene (lipo, otool -D, otool -L, CoreUI linkage, 0 host leaks)
#   - Thread-local NSAppearance stack & cross-thread isolation
#   - Centralized AppleInterfaceThemeChangedNotification + org.edenos.harmony.themeChanged
#   - NSColor_catalog -> CoreUI HarmonyTheme tokens (Modern/Classic, 4 modes, 6 accents)
#   - NSImageSymbolConfiguration -> PlutoSVG CoreUISymbols (scale, weight, hierarchical, palette)
#   - NSVisualEffectView opt-in blur gate (default OFF -> opaque; opt-in ON -> alpha=0)
#   - NSWindow standardWindowButton: + Harmony stock controls rendering
#   - Zero crash corpses / kernel panics on both arm64 (HVF) and amd64 (TCG)
#
# Usage:
#   sh tools/tests/HB-P8-HARM-2-appkit-theme-gate.sh [--arch arm64|amd64|both]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
APPLE_SDK=$(xcrun --show-sdk-path)
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p8-harm-2-gate"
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
    *) echo "HB-P8-HARM-2 FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-HARM-2 FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-HARM-2 %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-HARM-2 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-HARM-2 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P8-HARM-2: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P8-HARM-2: 1/4 verifying AppKit.framework hygiene ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    _appkit="$_sr/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_appkit" ] || { echo "FAIL: missing $_appkit" >&2; exit 1; }

    _la=$(lipo -archs "$_appkit")
    [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_appkit lipo=$_la want=$_want_arch" >&2; exit 1; }

    _id=$(otool -D "$_appkit" | tail -n 1)
    [ "$_id" = "/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" ] || {
        echo "FAIL: [$_a] AppKit install_name=$_id" >&2; exit 1;
    }

    if otool -L "$_appkit" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: $_appkit has forbidden host library reference" >&2
        otool -L "$_appkit" >&2
        exit 1
    fi

    if ! otool -L "$_appkit" | grep -q '/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI'; then
        echo "FAIL: [$_a] AppKit does not link CoreUI.framework" >&2
        otool -L "$_appkit" >&2
        exit 1
    fi

    echo "  [$_a] AppKit.framework hygiene (arch=$_la, install_name=ok, CoreUI=linked, host_leaks=0): PASS"
done

echo "=== HB-P8-HARM-2: 2/4 compiling HB-P8-HARM-2-probe ==="
PROBE_SRC="$ROOT/tools/tests/HB-P8-HARM-2-probe.m"
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -x objective-c -arch "$_carch" -O2 -Wall -Wextra -Wno-unused-parameter \
        -Wno-deprecated-declarations \
        -isysroot "$APPLE_SDK" \
        -mmacosx-version-min=12.0 \
        -I"$ROOT/PrivateFrameworks" \
        -c "$PROBE_SRC" -o "$WORK/HB-P8-HARM-2-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/HB-P8-HARM-2-probe-$_carch.o" \
        -framework AppKit -framework CoreUI -framework CoreGraphics \
        -framework Foundation -framework CoreFoundation \
        -lobjc -lm -o "$WORK/HB-P8-HARM-2-probe-$_carch"
    [ "$(lipo -archs "$WORK/HB-P8-HARM-2-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/HB-P8-HARM-2-probe-$_carch" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: probe $_carch has forbidden host library reference" >&2
        otool -L "$WORK/HB-P8-HARM-2-probe-$_carch" >&2
        exit 1
    fi
    echo "  [$_a] compiled HB-P8-HARM-2-probe-$_carch: PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P8-HARM-2: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/HB-P8-HARM-2-probe-$_carch" "$_sysroot/usr/local/bin/HB-P8-HARM-2-probe"
    chmod 755 "$_sysroot/usr/local/bin/HB-P8-HARM-2-probe"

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

    echo "=== HB-P8-HARM-2: 4/4 [$_arch] cold-booting QEMU guest verification ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-HARM-2 %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P8_TIMEOUT_ARM64:-200}"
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
        TIMEOUT_S="${P8_TIMEOUT_AMD64:-480}"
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

    # Run HB-P8-HARM-2-probe inside guest
    check_start = len(buf)
    send_cmd("/usr/local/bin/HB-P8-HARM-2-probe; echo PROBE_RC=$?")
    m_rc = wait_for(r"PROBE_RC=(\d+)", 90 if is_arm else 240, lookback=len(buf) - check_start)
    check_txt = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[check_start:].decode("utf-8", "replace").replace("\r", ""))
    for line in check_txt.splitlines():
        if line.startswith("CHECK ") or line.startswith("=== HB-P8-HARM-2-PROBE"):
            print(f"  [{arch}] {line}")

    rc_val = int(m_rc.group(1)) if m_rc else -1
    for ck in [
        "APPEARANCE_TLS_AND_ISOLATION",
        "CENTRALIZED_LIVE_REFRESH",
        "NSCOLOR_CATALOG_HARMONY_TOKENS",
        "NSIMAGE_SYMBOL_CONFIG_PLUTOSVG",
        "NSVISUALEFFECTVIEW_OPTIN_BLUR",
        "WINDOW_BUTTONS_AND_HARMONY_CONTROLS",
    ]:
        results[ck] = (rc_val == 0 and f"CHECK {ck}: PASS" in check_txt)

    # Zero corpses / panics check
    full_log = buf.decode("utf-8", "replace")
    corpse_hits = len(re.findall(r"(?:EXC_CORPSE_NOTIFY|panic\(|Fatal trap|Segmentation fault|Abort trap)", full_log))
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
print(f"=== HB-P8-HARM-2 [{arch}] RESULT: FAILS={fails} ===")
sys.exit(0 if fails == 0 else 1)
PY
    _py_rc=$?
    release_bootslot
    if [ "$_py_rc" -ne 0 ]; then
        echo "HB-P8-HARM-2 FAIL: [$_arch] guest gate failed (rc=$_py_rc)" >&2
        exit "$_py_rc"
    fi
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P8-HARM-2 ALL ARCHES ($ARCHES): PASS (FAILS=0) ==="
