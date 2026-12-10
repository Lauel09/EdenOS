#!/bin/bash
# Y3-parity.sh -- compile Y3-fprobe for host + guest, boot the guest under a
# shared QEMU bootslot lock and diff the deterministic Y3_ lines.
# Usage: Y3-parity.sh [n]   (n = out suffix)
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}
OUT=out/Y3-parity-$N
cd "$ROOT" || exit 2

export SUBDIR=""
for v in ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
    PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
    LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
    PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
    MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
    XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
    RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
    MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
    MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR

# Stage a minimal .app so -[NSBundle mainBundle] has real behaviour on both
# host and guest (same absolute path, same Info.plist, same resource).
APP=/tmp/Y3.app
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
echo '<?xml version="1.0"?><plist version="1.0"><dict><key>CFBundleIdentifier</key><string>org.ravyn.Y3</string><key>CFBundleName</key><string>Y3</string></dict></plist>' > "$APP/Contents/Info.plist"
printf 'resource-y3' > "$APP/Contents/Resources/test.txt"
HOSTBIN=/tmp/Y3-fprobe-host
echo "Y3: compiling host probe (Apple Foundation = spec)"
clang -DY3_HOST -mmacos-version-min=10.15 -framework Foundation \
    -o "$HOSTBIN" "$HERE/Y3-fprobe.m" 2>"$HERE/Y3-host-compile.err" || {
        echo "Y3: HOST COMPILE FAILED"; head -30 "$HERE/Y3-host-compile.err"; exit 2; }
"$HOSTBIN" > "$HERE/Y3-host.txt" || { echo "Y3: host probe crashed"; exit 2; }
echo "Y3: host keys: $(grep -c '^Y3_' "$HERE/Y3-host.txt")"

echo "Y3: compiling guest probe"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot="$RAVYN_SDKROOT" \
    -F"$SYSROOT_DIR/System/Library/Frameworks" \
    -o "$SYSROOT_DIR/usr/local/bin/Y3-fprobe" "$HERE/Y3-fprobe.m" \
    -framework Foundation -lSystem 2>"$HERE/Y3-guest-compile.err" || {
        echo "Y3: GUEST COMPILE FAILED"; head -40 "$HERE/Y3-guest-compile.err"; exit 2; }
echo "Y3: guest compiled"

free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
echo "Y3: disk free=${free}GB"
while [ "${free:-0}" -lt 10 ]; do
    echo "Y3: disk < 10GB, waiting 300s"; sleep 300
    free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
done
if [ "${free:-0}" -lt 20 ]; then
    echo "Y3: disk < 20GB, cleaning own old boot outputs"
    rm -rf "$ROOT"/out/Y3-*/root.img "$ROOT"/out/Y3-*/vars.fd \
           "$ROOT"/out/Y3-*/fat "$ROOT"/out/Y3-*/root
fi

SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
while true; do
    for s in 1 2 3; do
        if mkdir "$COORD/bootslot.$s" 2>/dev/null; then SLOT=bootslot.$s; break 2; fi
    done
    echo "Y3: waiting for bootslot"; sleep 20
done
echo "Y3 $(date +%s)" > "$COORD/$SLOT/owner"
echo "Y3: boot in $SLOT -> $OUT"

sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/Y3-serial.txt" \
    --stop-on '^Y3PROBE-42-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
echo "Y3: boot rc=$?"

grep -a '^Y3_' "$OUT/serial.log" 2>/dev/null > "$HERE/Y3-guest.txt" || true
cleanup; SLOT=""

python3 - "$HERE/Y3-host.txt" "$HERE/Y3-guest.txt" <<'PY'
import sys, collections
def load(p):
    d = collections.OrderedDict()
    try:
        for line in open(p, encoding='utf-8', errors='replace'):
            if line.startswith('Y3_'):
                k, _, v = line.rstrip('\n').partition(' ')
                d[k] = v
    except FileNotFoundError:
        pass
    return d
h, g = load(sys.argv[1]), load(sys.argv[2])
tp = tn = 0
for k in list(h.keys()) + [k for k in g if k not in h]:
    a, b = h.get(k, '(missing)'), g.get(k, '(missing)')
    ok = (a == b); tn += 1; tp += ok
    print(('PASS' if ok else 'DIFF') + ' ' + k)
    if not ok:
        print('    host: ' + a[:300])
        print('    guest:' + b[:300])
print('TOTAL %d/%d' % (tp, tn))
PY
