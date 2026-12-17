#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L4-privfw-gate.sh -- Cold-boot BULKTEST gate for HB-L4-privateframeworks-wiring.
# Builds & stages CoreAutoLayout, UIFoundation, and CoreUI into sysroot-arm64 and
# ravynOS-arm64.sdk under ../coord/buildlock, builds an arm64 image, cold-boots
# QEMU HVF, verifies R1-R9 boot markers + in-guest probe for all 3 frameworks.
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
OBJDIR="$BUILD/out/arm64-obj"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
FW="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
OUT="${1:-$ROOT/out/hb-l4-privfw-gate}"
TIMEOUT_S="${PRIVFW_TIMEOUT_S:-300}"

mkdir -p "$OUT" "$COORD" "$OBJDIR/tools"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"; continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L4-PRIVFW FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-L4-privfw %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L4-PRIVFW FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L4-privfw %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-L4-privfw: took bootslot.$SLOT"
}

acquire_buildlock

_wrapdir="$OBJDIR/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"

set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
    MAKEOBJDIRPREFIX="$OBJDIR" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++

export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJDIR"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot -Wno-missing-method-return-type"
unset MACOSX_DEPLOYMENT_TARGET

echo "HB-L4-privfw: 1/4 building & staging CoreAutoLayout, UIFoundation, CoreUI"
for fw in CoreAutoLayout UIFoundation CoreUI; do
    bmake -C "$ROOT/PrivateFrameworks/$fw" "$@" all > "$OUT/build-$fw.log" 2>&1 || {
        echo "HB-L4-PRIVFW FAIL: bmake PrivateFrameworks/$fw failed (see $OUT/build-$fw.log)" >&2
        tail -n 30 "$OUT/build-$fw.log" >&2
        exit 1
    }
    bin="$SYSROOT/System/Library/PrivateFrameworks/$fw.framework/Versions/A/$fw"
    sdkbin="$SDK/System/Library/PrivateFrameworks/$fw.framework/Versions/A/$fw"
    want="/System/Library/PrivateFrameworks/$fw.framework/Versions/A/$fw"
    got=$(otool -D "$bin" | tail -n 1)
    [ "$got" = "$want" ] || { echo "HB-L4-PRIVFW FAIL: $fw install_name=$got want=$want" >&2; exit 1; }
    [ -f "$sdkbin" ] || { echo "HB-L4-PRIVFW FAIL: $fw missing in SDK" >&2; exit 1; }
done

echo "HB-L4-privfw: 2/4 compiling probe & staging runtime fixtures"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/HB-L4-privfw"
"$_wrapdir/clang-arm64" -O2 -fobjc-arc -Wall -Wextra -Wno-unused-parameter \
    -Wno-missing-method-return-type -Wno-nullability-completeness \
    --sysroot="$SDK" -mmacos-version-min=10.15 \
    -fuse-ld="$TC/usr/bin/ld64.lld" \
    -L"$SDK/usr/lib/system" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -F"$SYSROOT/System/Library/PrivateFrameworks" \
    -o "$SYSROOT/usr/local/bin/HB-L4-privfw-probe" \
    "$ROOT/tools/tests/HB-L4-privfw-probe.m" \
    -framework CoreAutoLayout -framework UIFoundation -framework CoreUI \
    -framework Foundation -framework CoreFoundation \
    -lobjc -lSystem > "$OUT/probe-build.log" 2>&1 || {
    echo "HB-L4-PRIVFW FAIL: probe compile failed (see $OUT/probe-build.log)" >&2
    cat "$OUT/probe-build.log" >&2
    exit 1
}
chmod 755 "$SYSROOT/usr/local/bin/HB-L4-privfw-probe"

CAR_META="$OUT/car-meta.env"
python3 - "$CAR_META" "$SYSROOT/usr/local/share/HB-L4-privfw" <<'PY'
import glob, json, os, shutil, subprocess, sys
meta_path, stage_dir = sys.argv[1], sys.argv[2]
candidates = [
    '/System/Library/ExtensionKit/Extensions/Appearance.appex/Contents/Resources/Assets.car',
    '/System/Library/CoreServices/ControlCenter.app/Contents/Resources/Assets.car',
    '/System/Library/CoreServices/Spotlight.app/Contents/Resources/Assets.car',
    '/System/Library/CoreServices/Automator Application Stub.app/Contents/Resources/Assets.car',
]
chosen = None
for p in candidates:
    if not os.path.exists(p): continue
    data = json.loads(subprocess.check_output(['assetutil', '-I', p], stderr=subprocess.DEVNULL))
    colors = [x for x in data if x.get('AssetType') == 'Color' and 'Name' in x and len(x.get('Color components', [])) == 4]
    imgs = [x for x in data if x.get('AssetType') == 'Image' and x.get('PixelWidth', 0) > 0 and x.get('Encoding') in ('ARGB', 'Gray') and 'Name' in x]
    if colors and imgs:
        chosen = (p, colors[0], imgs[0])
        break
if not chosen:
    sys.exit("No host Assets.car with named color + bitmap image found")
car_src, col, img = chosen
shutil.copyfile(car_src, os.path.join(stage_dir, 'Assets.car'))
nib_src = ''
for np in glob.glob('/System/Library/CoreServices/*.app/Contents/Resources/Base.lproj/*.nib') + \
          glob.glob('/System/Library/CoreServices/*.app/Contents/Resources/English.lproj/*.nib'):
    if os.path.isfile(np) and os.path.getsize(np) < 200_000:
        with open(np, 'rb') as f:
            if f.read(10) == b'NIBArchive':
                shutil.copyfile(np, os.path.join(stage_dir, 'HostSample.nib'))
                nib_src = '/usr/local/share/HB-L4-privfw/HostSample.nib'
                break
cc = col['Color components']
with open(meta_path, 'w') as f:
    f.write(f"COLOR_NAME='{col['Name']}'\n")
    f.write(f"COLOR_R='{cc[0]}'\nCOLOR_G='{cc[1]}'\nCOLOR_B='{cc[2]}'\nCOLOR_A='{cc[3]}'\n")
    f.write(f"IMG_NAME='{img['Name']}'\n")
    f.write(f"IMG_W='{img['PixelWidth']}'\nIMG_H='{img['PixelHeight']}'\nIMG_SCALE='{img.get('Scale', 1)}'\n")
    f.write(f"HOST_NIB='{nib_src}'\n")
PY
. "$CAR_META"

echo "HB-L4-privfw: 3/4 building arm64 disk image"
ESP_IMG="$OUT/privfw.esp.img"
HFS_IMG="$OUT/privfw.hfs.img"
RAW_IMG="$OUT/privfw.img"
sh "$ROOT/tools/mkimage.sh" \
    --arch arm64 --format real --root "$SYSROOT" \
    --boot-args "serial=3" -o "$RAW_IMG" --verify \
    > "$OUT/mkimage.log" 2>&1 || {
    echo "HB-L4-PRIVFW FAIL: mkimage failed (see $OUT/mkimage.log)" >&2
    tail -n 30 "$OUT/mkimage.log" >&2
    exit 1
}
rm -rf "$COORD/buildlock"; BL=0

acquire_bootslot
SERIAL="$OUT/serial.log"
: > "$SERIAL"; : > "$OUT/qemu.log"

echo "HB-L4-privfw: 4/4 cold-booting QEMU HVF & verifying R1-R9 + in-guest probe"
python3 -u - "$SERIAL" "$OUT/qemu.log" "$TIMEOUT_S" \
    "$COLOR_NAME" "$COLOR_R" "$COLOR_G" "$COLOR_B" "$COLOR_A" \
    "$IMG_NAME" "$IMG_W" "$IMG_H" "$IMG_SCALE" "$HOST_NIB" \
    qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 2G -smp 2 -bios "$FW" \
    -drive "if=none,id=esp,format=raw,file=$ESP_IMG" \
    -device virtio-blk-device,drive=esp \
    -device ahci,id=ahci0 \
    -drive "if=none,id=root,format=raw,file=$HFS_IMG" \
    -device ide-hd,drive=root,bus=ahci0.0 \
    -device virtio-rng-device -display none \
    -serial stdio -monitor none -no-reboot <<'PY'
import os, pty, re, select, subprocess, sys, time

serial_path, qemu_log, timeout_s = sys.argv[1], sys.argv[2], int(sys.argv[3])
cname, cr, cg, cb, ca = sys.argv[4:9]
iname, iw, ih, iscale, host_nib = sys.argv[9:14]
cmd = sys.argv[14:]

master, slave = pty.openpty()
proc = subprocess.Popen(cmd, stdin=slave, stdout=slave, stderr=open(qemu_log, 'wb'), close_fds=True)
os.close(slave)

buf = bytearray()
sf = open(serial_path, 'wb')
t0 = time.monotonic()
logged_in = False
sent_probe = False
done = False

def send_line(s):
    os.write(master, (s + '\r').encode())

while time.monotonic() - t0 < timeout_s:
    r, _, _ = select.select([master], [], [], 0.5)
    if master in r:
        try:
            chunk = os.read(master, 4096)
        except OSError:
            break
        if not chunk:
            break
        sf.write(chunk); sf.flush()
        buf.extend(chunk)
        txt = buf.decode('latin1', errors='replace')
        if not logged_in and ('login:' in txt[-200:]):
            logged_in = True
            time.sleep(0.5)
            send_line('root')
        elif logged_in and not sent_probe and (re.search(r'[#$]\s*$', txt[-120:]) or 'root@' in txt[-120:]):
            sent_probe = True
            time.sleep(0.3)
            extra = f" '{host_nib}'" if host_nib else ""
            probe_cmd = (
                f"/usr/local/bin/HB-L4-privfw-probe "
                f"/usr/local/share/HB-L4-privfw/Assets.car "
                f"'{cname}' {cr} {cg} {cb} {ca} "
                f"'{iname}' {iw} {ih} {iscale}{extra}; "
                f"echo HB-L4-PRIVFW-$((6*7))-RC=$?; sync; halt -q"
            )
            send_line(probe_cmd)
        if re.search(r'HB-L4-PRIVFW-42-RC=\d+', txt):
            done = True
            time.sleep(1.0)
            break
    if proc.poll() is not None:
        break

proc.terminate()
try:
    proc.wait(timeout=5)
except subprocess.TimeoutExpired:
    proc.kill()
os.close(master)
sf.close()

txt = buf.decode('latin1', errors='replace')
r_checks = [
    ('R1_uefi',     bool(re.search(r'loader|EFI|UEFI|Booting', txt, re.I))),
    ('R2_xnu',      'Darwin Kernel Version' in txt or 'XNU' in txt),
    ('R3_vm',       'vm_page' in txt or 'BSD root' in txt or 'root device' in txt),
    ('R4_bsd',      'rooting via' in txt or 'BSD root' in txt),
    ('R5_launchd',  'launchd' in txt or '/sbin/launchd' in txt),
    ('R6_login',    'login:' in txt),
    ('R7_shell',    sent_probe),
    ('R8_probe_rc', 'HB-L4-PRIVFW-42-RC=0' in txt),
    ('R9_no_panic', 'panic(' not in txt and 'Debugger called' not in txt),
]
for k, ok in r_checks:
    print(f"LADDER {k:<14} {'PASS' if ok else 'FAIL'}")

for line in txt.splitlines():
    if 'HB-L4-PRIVFW-' in line and '6*7' not in line and not line.strip().startswith('/usr/local/bin/'):
        print(line.strip())

sys.exit(0 if (done and all(ok for _, ok in r_checks)) else 1)
PY
RC=$?

echo "=== Promoted Framework SHA-256s ==="
for fw in CoreAutoLayout UIFoundation CoreUI; do
    shasum -a 256 "$SYSROOT/System/Library/PrivateFrameworks/$fw.framework/Versions/A/$fw"
done

rm -f "$ESP_IMG" "$HFS_IMG" "$RAW_IMG"
if [ "$RC" = 0 ]; then
    echo "HB-L4-PRIVFW-GATE: PASS"
    exit 0
fi
echo "HB-L4-PRIVFW-GATE: FAIL (see $SERIAL)"
exit 1
