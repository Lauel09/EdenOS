#!/bin/bash
# D7 macho gate: 9 dyld exports present, gap 4200 -> <=4191, load-time=0,
# guest probe output == host probe output for thin/fat Mach-O inputs.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/D7-macho}
HOST=$OUT.host
cd "$ROOT" || exit 2
mkdir -p "$HOST"

clang -fblocks -arch x86_64 -O2 -o "$HOST/D7macho-host" "$HERE/D7-macho-probe.c" \
     2> "$HOST/host-build.log" || {
        echo "D7-macho: host build failed (see $HOST/host-build.log)"; exit 2; }
"$HOST/D7macho-host" > "$HOST/host.txt" 2>&1 || {
    echo "D7-macho: host probe failed"; exit 2; }
diff -u "$HERE/D7-macho-probe.host.txt" "$HOST/host.txt" > "$HOST/host-diff.log" || {
    echo "D7-macho: host output drifted from committed .host.txt"; exit 2; }

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
DYLD=$BUILD/sysroot/usr/lib/system/libdyld.dylib

for s in __dyld_shared_cache_contains_path _macho_arch_name_for_cpu_type \
         _macho_arch_name_for_mach_header _macho_best_slice _macho_best_slice_in_fd \
         _macho_cpu_type_for_arch_name _macho_dylib_install_name \
         _macho_for_each_slice _macho_for_each_slice_in_fd; do
    nm -gU "$DYLD" | awk '{print $NF}' | grep -qx "$s" || {
        echo "D7-macho: $s missing from libdyld"; exit 2; }
done
echo "D7-macho: 9 exports present in nm -gU libdyld"

python3 -I tools/tests/Y7-libsystem-audit.py "$BUILD/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "D7-macho: audit failed (see $HOST/audit.log)"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
batch = ("__dyld_shared_cache_contains_path", "_macho_arch_name_for_cpu_type",
         "_macho_arch_name_for_mach_header", "_macho_best_slice",
         "_macho_best_slice_in_fd", "_macho_cpu_type_for_arch_name",
         "_macho_dylib_install_name", "_macho_for_each_slice",
         "_macho_for_each_slice_in_fd")
bad = [s for s in batch if s in missing]
if bad:
    print("D7-macho: still missing: %s" % ", ".join(bad)); sys.exit(1)
gap = len(missing)
if gap > 4191:
    print("D7-macho: gap %d !<= 4191 (start 4200)" % gap); sys.exit(1)
print("D7-macho: export gap 4200 -> %d, 9 dyld exports added" % gap)
PY

bash tools/tests/Y7-symaudit-triage.sh "$BUILD/sysroot" > "$HOST/symaudit.txt" 2>&1 || {
    echo "D7-macho: symaudit triage failed"; exit 2; }
grep -q 'load-time=0' "$HOST/symaudit.txt" || {
    echo "D7-macho: new load-time gap"; exit 2; }
echo "D7-macho: $(grep -m1 '^# load-time' "$HOST/symaudit.txt")"

mkdir -p "$BUILD/sysroot/usr/local/bin"
"$TOOLS/clang" -fblocks -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/local/bin/D7macho" "$HERE/D7-macho-probe.c" \
    -L"$SDK/usr/lib/system" -L"$SDK/usr/lib" -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup \
    2> "$HOST/guest-build.log" || {
        echo "D7-macho: guest build failed (see $HOST/guest-build.log)"; exit 2; }

bash "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/D7-macho.serial.txt" \
    --stop-on 'D7MACHOEND-42' > "$HOST/run.log" 2>&1 || {
        echo "D7-macho: boot failed (see $HOST/run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$HOST" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
guest = [l[4:].strip() for l in lines if l.startswith("D7:")]
host = [l.strip() for l in open(sys.argv[2] + "/host.txt") if l.strip()]
print("host :", host)
print("guest:", guest)
if not guest or guest != host:
    print("D7-macho: FAIL (no guest lines or guest != host)"); sys.exit(1)
print("D7-macho: guest == host (%d lines)" % len(host))
print("D7-MACHO-GATE: PASS")
PY
