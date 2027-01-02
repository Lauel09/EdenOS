#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-colorsync-gamut-gate.sh -- Host macOS ColorSync reference + cold-boot
# dual-arch (arm64 HVF + amd64 TCG) verification gate for Phase 8 P8-UX-1
# (LittleCMS 2 ColorSync backend, GPU matrix+33^3 LUT export, Onyx2D >256
# ColorSpace table, CoreGraphics CGColorConversionInfo & CGDirectDisplay gamma
# fixes, and ImageIO PNG cICP Display-P3 precedence).
#
# Usage:
#   sh tools/tests/HB-P8-colorsync-gamut-gate.sh [--arch arm64|amd64|both]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p8-colorsync-gamut-gate"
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
    *) echo "HB-P8-COLORSYNC FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-COLORSYNC FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-colorsync %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
            _o=$(awk '{print $2; exit}' "$COORD/bootslot.$n/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -f "$COORD/bootslot.$n/owner" && rmdir "$COORD/bootslot.$n" 2>/dev/null || true
                if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P8-COLORSYNC FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-colorsync %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P8-colorsync: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

PROBE_SRC="$ROOT/tools/tests/HB-P8-colorsync-gamut-probe.m"

echo "=== HB-P8-colorsync: 1/5 host macOS ColorSync reference baseline ==="
/usr/bin/clang -O2 -fno-objc-arc \
    -framework ColorSync -framework CoreGraphics -framework ImageIO \
    -framework Foundation -framework CoreFoundation -lz \
    "$PROBE_SRC" -o "$WORK/colorsync-probe-host"

"$WORK/colorsync-probe-host" > "$WORK/host-ref.txt" 2>&1 || {
    echo "FAIL: host macOS reference probe failed" >&2
    cat "$WORK/host-ref.txt" >&2
    exit 1
}
grep -q "=== SUMMARY: FAILS=0 PASS ===" "$WORK/host-ref.txt" || {
    echo "FAIL: host macOS reference probe did not report FAILS=0" >&2
    cat "$WORK/host-ref.txt" >&2
    exit 1
}
HOST_SAMPLES=$(grep -c '^SAMPLE ' "$WORK/host-ref.txt" || true)
echo "  [host-macOS] PASS (samples=$HOST_SAMPLES, FAILS=0)"

echo "=== HB-P8-colorsync: 2/5 verifying staged binary hygiene & ABI ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"

    _lcms="$_sr/usr/lib/liblcms2.2.dylib"
    [ -f "$_lcms" ] || { echo "FAIL: missing $_lcms" >&2; exit 1; }
    _la=$(lipo -archs "$_lcms")
    [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_lcms arch=$_la want=$_want_arch" >&2; exit 1; }
    _id=$(otool -D "$_lcms" | tail -n 1)
    [ "$_id" = "/usr/lib/liblcms2.2.dylib" ] || { echo "FAIL: bad liblcms2 install_name '$_id'" >&2; exit 1; }
    if otool -L "$_lcms" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: forbidden host path link in $_lcms" >&2
        otool -L "$_lcms" >&2
        exit 1
    fi

    for _fw in ColorSync Onyx2D CoreGraphics ImageIO; do
        _p="$_sr/System/Library/Frameworks/$_fw.framework/Versions/A/$_fw"
        [ -f "$_p" ] || { echo "FAIL: missing $_p" >&2; exit 1; }
        _la=$(lipo -archs "$_p")
        [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_p arch=$_la want=$_want_arch" >&2; exit 1; }
        _id=$(otool -D "$_p" | tail -n 1)
        _want_id="/System/Library/Frameworks/$_fw.framework/Versions/A/$_fw"
        [ "$_id" = "$_want_id" ] || { echo "FAIL: bad $_fw install_name '$_id'" >&2; exit 1; }
        if otool -L "$_p" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
            echo "FAIL: forbidden host path link in $_p" >&2
            otool -L "$_p" >&2
            exit 1
        fi
    done

    _cs="$_sr/System/Library/Frameworks/ColorSync.framework/Versions/A/ColorSync"
    for _sym in \
        _ColorSyncTransformGetLinearMatrix3x3 \
        _ColorSyncTransformCopyGPULUT \
        _ColorSyncProfileCreateWithDisplayID \
        _ColorSyncProfileCreateFromEDIDPrimaries; do
        if ! nm -gU "$_cs" | grep -q " $_sym\$"; then
            echo "FAIL: [$_a] ColorSync missing exported symbol $_sym" >&2
            exit 1
        fi
    done
    _cg="$_sr/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    for _sym in \
        _CGColorConversionInfoCreate \
        _CGColorConversionInfoConvertData \
        _CGDisplayCopyColorSpace \
        _CGSetDisplayTransferByTable \
        _CGGetDisplayTransferByTable; do
        if ! nm -gU "$_cg" | grep -q " $_sym\$"; then
            echo "FAIL: [$_a] CoreGraphics missing exported symbol $_sym" >&2
            exit 1
        fi
    done
    echo "  [$_a] liblcms2 + ColorSync + Onyx2D + CoreGraphics + ImageIO hygiene & ABI: PASS"
done

echo "=== HB-P8-colorsync: 3/5 compiling HB-P8-colorsync-gamut-probe (ZERO AppKit) ==="
for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    _extra=""
    [ "$_carch" = "x86_64" ] && _extra="-mno-avx -mno-avx2"
    /usr/bin/clang -x objective-c -arch "$_carch" $_extra -O2 -fno-objc-arc \
        -fno-objc-msgsend-selector-stubs -D__EDENOS__=1 -D__RAVYNOS__=1 \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -I"$ROOT/Frameworks/ColorSync" \
        -I"$ROOT/Frameworks/CoreGraphics" \
        -I"$ROOT/Libraries/zlib" \
        -mmacosx-version-min=11.0 \
        -c "$PROBE_SRC" -o "$WORK/colorsync-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/colorsync-probe-$_carch.o" \
        -framework ImageIO -framework ColorSync -framework CoreGraphics -framework Onyx2D \
        -framework Foundation -framework CoreFoundation -lz \
        -o "$WORK/colorsync-probe-$_carch"
    [ "$(lipo -archs "$WORK/colorsync-probe-$_carch")" = "$_carch" ]
    if otool -L "$WORK/colorsync-probe-$_carch" | tail -n +2 | grep -qE 'AppKit|/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: probe links forbidden library (AppKit or host path)" >&2
        otool -L "$WORK/colorsync-probe-$_carch" >&2
        exit 1
    fi
    echo "  [$_a] compiled colorsync-probe-$_carch (zero AppKit): PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P8-colorsync: 4/5 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/colorsync-probe-$_carch" "$_sysroot/usr/local/bin/hb-p8-colorsync-gamut-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p8-colorsync-gamut-probe"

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

    echo "=== HB-P8-colorsync: 4/5 [$_arch] cold-booting QEMU & running probe ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P8-colorsync %s\n' "$$" > "$X86_ALLOW"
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
        TIMEOUT_S="${P8_TIMEOUT_AMD64:-460}"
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

    /usr/bin/python3 -u - "$_arch" "$_out" "$QB" "$TIMEOUT_S" "$WORK/host-ref.txt" "$@" << 'PY'
import json, math, os, re, select, subprocess, sys, time

arch, out, qb, timeout_s, host_ref_path = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
cmd = sys.argv[6:]
is_arm = (arch == "arm64")

def srgb_to_lin(v):
    v = max(0.0, min(1.0, v))
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4

def rgb_to_lab(r, g, b, case_name):
    rl, gl, bl = srgb_to_lin(r), srgb_to_lin(g), srgb_to_lin(b)
    if case_name == "srgb_to_p3":
        X = 0.4865709486*rl + 0.2656676932*gl + 0.1982172852*bl
        Y = 0.2289745641*rl + 0.6917385218*gl + 0.0792869141*bl
        Z = 0.0000000000*rl + 0.0451133819*gl + 1.0439443689*bl
    elif case_name == "p3_to_rec2020":
        X = 0.6369580483*rl + 0.1446169036*gl + 0.1688809752*bl
        Y = 0.2627002120*rl + 0.6779980715*gl + 0.0593017165*bl
        Z = 0.0000000000*rl + 0.0280726930*gl + 1.0609850577*bl
    else:
        X = 0.4124564*rl + 0.3575761*gl + 0.1804375*bl
        Y = 0.2126729*rl + 0.7151522*gl + 0.0721750*bl
        Z = 0.0193339*rl + 0.1191920*gl + 0.9503041*bl
    xn, yn, zn = 0.95047, 1.0, 1.08883
    e, k = 216.0/24389.0, 24389.0/27.0
    def f(t): return t**(1.0/3.0) if t > e else (k*t + 16.0)/116.0
    fx, fy, fz = f(X/xn), f(Y/yn), f(Z/zn)
    return 116.0*fy - 16.0, 500.0*(fx - fy), 200.0*(fy - fz)

def deltaE2000(L1, a1, b1, L2, a2, b2):
    rad, deg = math.pi/180.0, 180.0/math.pi
    C1, C2 = math.hypot(a1, b1), math.hypot(a2, b2)
    Cbar = 0.5*(C1 + C2)
    G = 0.5*(1.0 - math.sqrt((Cbar**7) / (Cbar**7 + 25.0**7)))
    ap1, ap2 = (1.0 + G)*a1, (1.0 + G)*a2
    Cp1, Cp2 = math.hypot(ap1, b1), math.hypot(ap2, b2)
    hp1 = 0.0 if Cp1 < 1e-12 else (math.atan2(b1, ap1)*deg + 360.0) % 360.0
    hp2 = 0.0 if Cp2 < 1e-12 else (math.atan2(b2, ap2)*deg + 360.0) % 360.0
    dLp, dCp = L2 - L1, Cp2 - Cp1
    dhp = 0.0
    if Cp1*Cp2 > 1e-12:
        d = hp2 - hp1
        if d > 180.0: d -= 360.0
        elif d < -180.0: d += 360.0
        dhp = d
    dHp = 2.0*math.sqrt(Cp1*Cp2)*math.sin(0.5*dhp*rad)
    Lpbar, Cpbar = 0.5*(L1 + L2), 0.5*(Cp1 + Cp2)
    if Cp1*Cp2 <= 1e-12:
        hpbar = hp1 + hp2
    elif abs(hp1 - hp2) <= 180.0:
        hpbar = 0.5*(hp1 + hp2)
    elif hp1 + hp2 < 360.0:
        hpbar = 0.5*(hp1 + hp2 + 360.0)
    else:
        hpbar = 0.5*(hp1 + hp2 - 360.0)
    T = (1.0 - 0.17*math.cos((hpbar - 30.0)*rad)
             + 0.24*math.cos((2.0*hpbar)*rad)
             + 0.32*math.cos((3.0*hpbar + 6.0)*rad)
             - 0.20*math.cos((4.0*hpbar - 63.0)*rad))
    dTheta = 30.0*math.exp(-(((hpbar - 275.0)/25.0)**2))
    RC = 2.0*math.sqrt((Cpbar**7)/(Cpbar**7 + 25.0**7))
    SL = 1.0 + (0.015*((Lpbar - 50.0)**2))/math.sqrt(20.0 + (Lpbar - 50.0)**2)
    SC = 1.0 + 0.045*Cpbar
    SH = 1.0 + 0.015*Cpbar*T
    RT = -math.sin(2.0*dTheta*rad)*RC
    tL, tC, tH = dLp/SL, dCp/SC, dHp/SH
    return math.sqrt(tL*tL + tC*tC + tH*tH + RT*tC*tH)

def parse_samples(text):
    d = {}
    for m in re.finditer(r"(?m)^SAMPLE\s+(\S+)\s+(\d+)\s+([-0-9.]+)\s+([-0-9.]+)\s+([-0-9.]+)\r*$", text):
        d[(m.group(1), int(m.group(2)))] = (float(m.group(3)), float(m.group(4)), float(m.group(5)))
    return d

host_samples = parse_samples(open(host_ref_path).read())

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

def run_cmd(sh_cmd, tag, max_s=120):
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

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

try:
    boot_dl = time.monotonic() + (90 if is_arm else 320)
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
    pump(0.4 if is_arm else 1.0)

    rc, txt = run_cmd("/usr/local/bin/hb-p8-colorsync-gamut-probe", "probe", 120 if is_arm else 360)
    with open(os.path.join(out, "probe.txt"), "w") as f:
        f.write(txt)

    for ln in txt.splitlines():
        if re.match(r"^(=== |CHECK )", ln):
            print(f"  [{arch}-probe] {ln}")

    for chk in [
        "PROFILES_LOADED",
        "GAMUT_TRANSFORMS_FLOAT32",
        "EXTENDED_LINEAR_FP16_TO_SRGB",
        "CMYK_V4_MAB_BPC_TO_SRGB",
        "PIXEL_LAYOUTS_AND_ALPHA",
        "MALFORMED_ICC_FUZZ",
        "GPU_LINEAR_MATRIX_3X3",
        "GPU_33CUBE_FP16_LUT",
        "CG_COLOR_CONVERSION_INFO",
        "CGDISPLAY_COPY_COLORSPACE",
        "CGDISPLAY_GAMMA_50X_STRESS",
        "COLORSPACE_320_PROFILE_RETENTION",
        "PNG_CICP_DISPLAY_P3_PRECEDENCE",
    ]:
        check(chk, f"CHECK {chk}: PASS" in txt, "probe assertion")
    check("PROBE_SUMMARY", rc == 0 and "=== SUMMARY: FAILS=0 PASS ===" in txt, f"rc={rc}")

    guest_samples = parse_samples(txt)
    per_case_max = {}
    overall_max = 0.0
    missing = 0
    for key, hrgb in sorted(host_samples.items()):
        if key not in guest_samples:
            missing += 1
            continue
        grgb = guest_samples[key]
        cname, idx = key
        L1, a1, b1 = rgb_to_lab(*hrgb, cname)
        L2, a2, b2 = rgb_to_lab(*grgb, cname)
        de = deltaE2000(L1, a1, b1, L2, a2, b2)
        if de > per_case_max.get(cname, 0.0):
            per_case_max[cname] = de
        if de > overall_max:
            overall_max = de

    summary_str = " ".join(f"{k}={v:.4f}" for k, v in sorted(per_case_max.items()))
    check("HOST_MACOS_DE2000_PARITY",
          missing == 0 and len(guest_samples) == len(host_samples) and overall_max < 0.5,
          f"max_dE2000={overall_max:.4f} (<0.5) missing={missing} [{summary_str}]")

    rc, crash_txt = run_cmd("N=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' '); printf '\\nCRASH_COUNT=%s\\n' \"$N\"", "crashes", 30 if is_arm else 60)
    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Debugger called:" in sbuf)
    m_cr = re.search(r"CRASH_COUNT=(\d+)", crash_txt)
    crash_n = int(m_cr.group(1)) if m_cr else -1
    check("ZERO_PANICS", not has_panic, "0 kernel panics in serial log")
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

print(f"=== HB-P8-colorsync [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    release_bootslot
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

if [ "$ARCH_MODE" = "both" ]; then
    echo "=== HB-P8-colorsync: 5/5 dual-arch arm64 vs amd64 sample parity check ==="
    /usr/bin/python3 - "$WORK/arm64/probe.txt" "$WORK/amd64/probe.txt" << 'PY'
import re, sys
def parse(p):
    d = {}
    for m in re.finditer(r"(?m)^SAMPLE\s+(\S+)\s+(\d+)\s+([-0-9.]+)\s+([-0-9.]+)\s+([-0-9.]+)\r*$", open(p).read()):
        d[(m.group(1), int(m.group(2)))] = (float(m.group(3)), float(m.group(4)), float(m.group(5)))
    return d
a, b = parse(sys.argv[1]), parse(sys.argv[2])
if not a or a.keys() != b.keys():
    print(f"  [both] FAIL DUAL_ARCH_PARITY: key mismatch arm64={len(a)} amd64={len(b)}")
    sys.exit(1)
max_diff = max(abs(x - y) for k in a for x, y in zip(a[k], b[k]))
ok = max_diff < 1e-4
print(f"  [both] {'PASS' if ok else 'FAIL'} DUAL_ARCH_PARITY: samples={len(a)} max_channel_diff={max_diff:.6f} (limit <1e-4)")
sys.exit(0 if ok else 1)
PY
fi

echo "=== HB-P8-colorsync-gamut-gate ($ARCH_MODE): FAILS=0 PASS ==="
