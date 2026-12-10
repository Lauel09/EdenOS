#!/bin/bash
# X5-parity.sh -- compile X5-fprobe for host + guest, boot the guest under a
# shared QEMU bootslot lock, and diff the deterministic `X5_KEY value` lines.
# The host's output is the spec (Apple Foundation).  Prints PASS/DIFF per key
# and a PASS count per section.  Usage: X5-parity.sh [n]   (n = out suffix)
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}
OUT=out/X5-parity-$N
cd "$ROOT" || exit 2

# Resolve the private clone's toolchain / SDK / sysroot from bmake.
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

HOSTBIN=/tmp/X5-fprobe-host
echo "X5: compiling host probe (Apple Foundation = spec)"
clang -DX5_HOST -mmacos-version-min=10.15 -framework Foundation \
    -o "$HOSTBIN" "$HERE/X5-fprobe.m" 2>"$HERE/X5-host-compile.err" || {
        echo "X5: HOST COMPILE FAILED"; head -30 "$HERE/X5-host-compile.err"; exit 2; }
"$HOSTBIN" > "$HERE/X5-host.txt" || { echo "X5: host probe crashed"; exit 2; }
echo "X5: host keys: $(grep -c '^X5_' "$HERE/X5-host.txt")"

echo "X5: compiling guest probe"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot="$RAVYN_SDKROOT" \
    -F"$SYSROOT_DIR/System/Library/Frameworks" \
    -o "$SYSROOT_DIR/usr/local/bin/X5-fprobe" "$HERE/X5-fprobe.m" \
    -framework Foundation -lSystem 2>"$HERE/X5-guest-compile.err" || {
        echo "X5: GUEST COMPILE FAILED"; head -40 "$HERE/X5-guest-compile.err"; exit 2; }

# Disk guard: under 10 GB wait; under 20 GB clean our own old outputs.
free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
echo "X5: disk free=${free}GB"
while [ "${free:-0}" -lt 10 ]; do
    echo "X5: disk < 10GB, waiting 300s"; sleep 300
    free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
done
if [ "${free:-0}" -lt 20 ]; then
    echo "X5: disk < 20GB, cleaning own old boot outputs"
    rm -rf "$ROOT"/out/X5-*/root.img "$ROOT"/out/X5-*/vars.fd \
           "$ROOT"/out/X5-*/fat "$ROOT"/out/X5-*/root
fi

# Shared bootslot lock (foreground only).
SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do
    echo "X5: waiting for bootslot"; sleep 20
done
if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
echo "X5 $(date +%s)" > "$COORD/$SLOT/owner"
echo "X5: boot in $SLOT -> $OUT"

sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/X5-serial.txt" \
    --stop-on '^X5PROBE-42-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
echo "X5: boot rc=$rc"

grep -a '^X5_' "$OUT/serial.log" 2>/dev/null > "$HERE/X5-guest.txt" || true
grep -a 'X5PROBE-42-DONE' "$OUT/serial.log" 2>/dev/null | head -1 || true
echo "X5: guest keys: $(wc -l < "$HERE/X5-guest.txt")"

# Release the slot before diffing (diff can be slow to read).
cleanup; SLOT=""

python3 - "$HERE/X5-host.txt" "$HERE/X5-guest.txt" <<'PY'
import sys, collections
def load(p):
    d = collections.OrderedDict()
    try:
        for line in open(p, encoding='utf-8', errors='replace'):
            if line.startswith('X5_'):
                k, _, v = line.rstrip('\n').partition(' ')
                d[k] = v
    except FileNotFoundError:
        pass
    return d
h, g = load(sys.argv[1]), load(sys.argv[2])
sec = collections.OrderedDict()
order = []
for k in list(h.keys()) + [k for k in g if k not in h]:
    if k in order: continue
    order.append(k)
    s = k.split('_')[1] if '_' in k else 'other'
    a, b = h.get(k, '(missing)'), g.get(k, '(missing)')
    ok = (a == b)
    st = sec.setdefault(s, [0,0])
    st[1] += 1
    if ok: st[0] += 1
    print(('PASS' if ok else 'DIFF') + ' ' + k)
    if not ok:
        print('    host: ' + a.replace('\n','\\n')[:300])
        print('    guest:' + b.replace('\n','\\n')[:300])
print('--- PASS counts per section ---')
tp = tn = 0
for s,(p,n) in sec.items():
    print('%s %d/%d' % (s,p,n)); tp+=p; tn+=n
print('TOTAL %d/%d' % (tp,tn))
PY
