#!/bin/sh
# D5 item 1 gate: guest md5(1) is byte-identical to Apple's /usr/bin/md5 for
# every form in the backlog -- md5, md5 -q, md5 -s, md5 -r, stdin, a 0-byte
# file and a 1 MiB file -- plus sizes 55..65 that straddle the RFC 1321
# 56..63-byte long-tail padding boundary (the sprint-9 CC_MD5 fix, c2859e4362).
#
# The defect D6 handed off ("guest md5 -q SIGSEGV") was fixed by that merge;
# this gate pins the parity so it cannot regress.  The probe script and its
# host output are committed beside this gate; the gate re-runs the probe on
# the host and requires it to match the committed reference as well as the
# guest, so a changed fixture or host tool cannot silently re-baseline it.
#
# Takes/releases a shared bootslot.  Markers are 'D5:' / 'D5DONE'; the typed
# command line never contains them (COMMON.md section 4).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$ROOT/out/D5-md5
SERIAL=$ROOT/out/D5-md5.serial.txt
FX=$ROOT/out/D5-md5.fx
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
REF=$ROOT/tools/tests/D5-md5.host.txt
PROBE=$ROOT/tools/tests/D5-md5-probe.sh
cd "$ROOT" || exit 1

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/D5-*/root.img "$ROOT"/out/D5-*/vars.fd \
          "$ROOT"/out/D5-*/fat "$ROOT"/out/D5-*/root 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then
    echo "D5 md5: disk under 10 GB, refusing to boot" >&2; exit 2
fi

# 1. Fixtures: identical bytes on host and in the guest (staged under the
#    usr/local/bin tree, which xnu-boot stages wholesale).
rm -rf "$FX" "$SYS/usr/local/bin/d5fx"
mkdir -p "$FX/d5fx" "$SYS/usr/local/bin/d5fx"
python3 - "$FX/d5fx" <<'PY'
import os, sys
d = sys.argv[1]
open(os.path.join(d, 'empty'), 'wb').close()
open(os.path.join(d, 'one'), 'wb').write(b'a')
open(os.path.join(d, 'txt'), 'wb').write(b'hello ravyn world\n')
for n in (55, 56, 57, 63, 64, 65, 1000):
    open(os.path.join(d, 's%d' % n), 'wb').write(
        bytes((i * 7 + 3) & 0xff for i in range(n)))
open(os.path.join(d, '1m'), 'wb').write(
    bytes((i * 31 + 7) & 0xff for i in range(1024 * 1024)))
PY
cp -R "$FX/d5fx/." "$SYS/usr/local/bin/d5fx/"
cp "$PROBE" "$SYS/usr/local/bin/d5-md5-probe.sh"
chmod 755 "$SYS/usr/local/bin/d5-md5-probe.sh"

# 2. Rebuild md5 from this worktree with the private build dir.  w3-build.sh's
#    export list is broken by its comment block, so spell out the env here
#    (the values are exactly the helper's intended ones).
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
(
  export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$SYS \
    RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 \
    MK_SYSROOT=yes SYSROOT=$SDK MK_TESTS=no \
    CFLAGS_LAST="-mmacos-version-min=10.15 -Wno-nullability-completeness -Wno-incompatible-sysroot" \
    MACHINE=amd64 MACHINE_ARCH=amd64 MACHINE_CPUARCH=amd64 TARGET_ARCH=x86_64 \
    TOOLCHAIN=$TC TOOLS=$TC/usr/bin LD=$TC/usr/bin/ld64 \
    YACC="/usr/bin/bison -y" LEX=/usr/bin/flex \
    MAKEOBJDIRPREFIX=$BUILD
  bmake -j2 -m "$ROOT/BSD/share/mk" -C "$ROOT/BSD/usr.bin/md5" all
) > "$OUT.build.log" 2>&1 || {
    echo "D5 md5 FAIL: build failed (see $OUT.build.log)"; exit 1; }

# 3. Host ground truth: same probe script, host md5, host fixtures.
D5_FXDIR="$FX" sh "$PROBE" > "$OUT.host-now.txt" 2>&1
grep -v '^D5DONE$' "$OUT.host-now.txt" > "$OUT.host-now.clean"
grep -v '^D5DONE$' "$REF" > "$OUT.host-ref.clean"
if ! cmp -s "$OUT.host-now.clean" "$OUT.host-ref.clean"; then
    echo "D5 md5 FAIL: host no longer matches committed $REF"
    diff -u "$OUT.host-ref.clean" "$OUT.host-now.clean" | head -20
    exit 1
fi
echo "D5 md5: committed host output verified"

# 4. Boot the guest.
cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
sh /usr/local/bin/d5-md5-probe.sh
EOF
SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
printf 'D5 %s %s md5-gate\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D5 md5: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'D5DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1; then
    :
else
    echo "D5 md5 FAIL: boot command failed (see $OUT-run.log)"; exit 1
fi
release
trap - EXIT HUP INT TERM

# 5. Per-check comparison, never by totals.
python3 - "$OUT/serial.log" "$OUT.host-now.clean" <<'PY'
import re, sys
log, hostfile = sys.argv[1:3]
data = open(log, errors='replace').read().replace('\r', '')
got = {}
for m in re.finditer(r'D5:([A-Za-z0-9_]+):(\d+):([^\n]*)', data):
    got[m.group(1)] = (int(m.group(2)), m.group(3).rstrip())
exp = {}
for line in open(hostfile, errors='replace'):
    m = re.match(r'D5:([A-Za-z0-9_]+):(\d+):(.*)$', line.rstrip('\n'))
    if m:
        exp[m.group(1)] = (int(m.group(2)), m.group(3))
fail = 0
for name in exp:
    e = exp[name]
    g = got.get(name)
    if g == e:
        print('%-10s PASS  %s' % (name, e[1]))
    else:
        print('%-10s DIFF  host=%r guest=%r' % (name, e, g)); fail += 1
extra = sorted(set(got) - set(exp))
if extra:
    print('DIFF unexpected guest checks: %s' % ', '.join(extra)); fail += 1
if fail:
    print('D5-MD5-GATE: FAIL (%d checks differ)' % fail); sys.exit(1)
print('D5-MD5-GATE: PASS (%d checks byte-identical to host)' % len(exp))
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
