#!/bin/bash
# D7 macho SPI gate: 3 more exports (gap 4191 -> <=4188), no load-time gap,
# guest SPI probe output == host output.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/D7-macho-spi}
HOST=$OUT.host
cd "$ROOT" || exit 2
mkdir -p "$HOST"

clang -fblocks -arch x86_64 -O2 -o "$HOST/D7machospi-host" "$HERE/D7-macho-spi-probe.c" \
     2> "$HOST/host-build.log" || {
        echo "D7-macho-spi: host build failed"; exit 2; }
"$HOST/D7machospi-host" > "$HOST/host2.txt" 2>&1 || {
    echo "D7-macho-spi: host probe failed"; exit 2; }
diff -u "$HERE/D7-macho-spi-probe.host.txt" "$HOST/host2.txt" > "$HOST/host-diff.log" || {
    echo "D7-macho-spi: host output drifted from committed .host.txt"; exit 2; }
clang -fblocks -arch x86_64 -O2 -o "$HOST/D7macho-host" "$HERE/D7-macho-probe.c" \
     2>> "$HOST/host-build.log" || {
        echo "D7-macho-spi: host build of macho probe failed"; exit 2; }
"$HOST/D7macho-host" > "$HOST/host1.txt" 2>&1 || {
    echo "D7-macho-spi: host macho probe failed"; exit 2; }

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
DYLD=$BUILD/sysroot/usr/lib/system/libdyld.dylib
for s in _macho_for_each_dependent_dylib _macho_for_each_defined_rpath _macho_source_version; do
    nm -gU "$DYLD" | awk '{print $NF}' | grep -qx "$s" || {
        echo "D7-macho-spi: $s missing from libdyld"; exit 2; }
done
echo "D7-macho-spi: 3 exports present in nm -gU libdyld"

python3 -I tools/tests/Y7-libsystem-audit.py "$BUILD/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "D7-macho-spi: audit failed"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
batch = ("_macho_for_each_dependent_dylib", "_macho_for_each_defined_rpath",
         "_macho_source_version")
bad = [s for s in batch if s in missing]
if bad:
    print("D7-macho-spi: still missing: %s" % ", ".join(bad)); sys.exit(1)
gap = len(missing)
if gap > 4188:
    print("D7-macho-spi: gap %d !<= 4188" % gap); sys.exit(1)
print("D7-macho-spi: export gap 4191 -> %d, 3 SPIs added" % gap)
PY

bash tools/tests/Y7-symaudit-triage.sh "$BUILD/sysroot" > "$HOST/symaudit.txt" 2>&1 || {
    echo "D7-macho-spi: symaudit triage failed"; exit 2; }
grep -q 'load-time=0' "$HOST/symaudit.txt" || {
    echo "D7-macho-spi: new load-time gap"; exit 2; }

mkdir -p "$BUILD/sysroot/usr/local/bin"
for pair in "D7macho:D7-macho-probe.c" "D7machospi:D7-macho-spi-probe.c"; do
    name=${pair%%:*}; src=${pair#*:}
    "$TOOLS/clang" -fblocks -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
        -o "$BUILD/sysroot/usr/local/bin/$name" "$HERE/$src" \
        -L"$SDK/usr/lib/system" -L"$SDK/usr/lib" -lSystem \
        -Wl,-flat_namespace -undefined dynamic_lookup \
        2> "$HOST/guest-build-$name.log" || {
            echo "D7-macho-spi: guest build $name failed"; exit 2; }
done

bash "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/D7-macho-spi.serial.txt" \
    --stop-on 'D7MACHSPIEND-42' > "$HOST/run.log" 2>&1 || {
        echo "D7-macho-spi: boot failed (see $HOST/run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$HOST" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
guest1 = [l[4:].strip() for l in lines if l.startswith("D7:")]
guest2 = [l[5:].strip() for l in lines if l.startswith("D7S:")]
host1 = [l.strip() for l in open(sys.argv[2] + "/host1.txt") if l.strip()]
host2 = [l.strip() for l in open(sys.argv[2] + "/host2.txt") if l.strip()]
print("host macho :", host1)
print("guest macho:", guest1)
print("host spi   :", host2)
print("guest spi  :", guest2)
if not guest1 or guest1 != host1:
    print("D7-macho-spi: FAIL (macho probe guest != host)"); sys.exit(1)
if not guest2 or guest2 != host2:
    print("D7-macho-spi: FAIL (spi probe guest != host)"); sys.exit(1)
print("D7-macho-spi: guest == host (%d + %d lines)" % (len(host1), len(host2)))
print("D7-MACHO-SPI-GATE: PASS")
PY
