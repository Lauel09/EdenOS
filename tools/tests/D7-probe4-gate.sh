#!/bin/bash
# D7 batch-4 gate: eight libcache exports left the true-missing set, gap fell
# from 4319, load-time unresolved stays 0, and the guest probe's D7: lines
# match the host probe byte for byte.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/D7-probe4}
HOST=$OUT.host
cd "$ROOT" || exit 2
mkdir -p "$HOST"

clang -arch x86_64 -O2 -std=gnu17 -o "$HOST/D7probe4-host" "$HERE/D7-probe4.c" \
    2> "$HOST/host-build.log" || {
        echo "D7-probe4: host build failed (see $HOST/host-build.log)"; exit 2; }
"$HOST/D7probe4-host" > "$HOST/host.txt" 2>&1 || {
    echo "D7-probe4: host probe failed"; exit 2; }

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
mkdir -p "$BUILD/sysroot/usr/local/bin"
"$TOOLS/clang" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/local/bin/D7probe4" "$HERE/D7-probe4.c" \
    -L"$SDK/usr/lib/system" -lcache -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup \
    2> "$HOST/guest-build.log" || {
        echo "D7-probe4: guest build failed (see $HOST/guest-build.log)"; exit 2; }

python3 -I tools/tests/Y7-libsystem-audit.py "$BUILD/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "D7-probe4: audit failed (see $HOST/audit.log)"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
batch = ("_cache_create", "_cache_set_and_retain", "_cache_get_and_retain",
         "_cache_release_value", "_cache_destroy", "_cache_release_cb_free",
         "_cache_value_make_purgeable_cb",
         "_cache_value_make_nonpurgeable_cb")
bad = [s for s in batch if s in missing]
if bad:
    print("D7-probe4: still missing: %s" % ", ".join(bad)); sys.exit(1)
gap = len(missing)
if gap > 4311:
    print("D7-probe4: gap %d !<= 4311 (start 4319)" % gap); sys.exit(1)
print("D7-probe4: export gap 4319 -> %d, 8 batch-4 symbols exported" % gap)
PY

bash "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/D7-probe4.serial.txt" \
    --stop-on 'D7R4END-42' > "$HOST/run.log" 2>&1 || {
        echo "D7-probe4: boot failed (see $HOST/run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$HOST" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
guest = [l for l in lines if l.startswith("D7:")]
host = [l.strip() for l in open(sys.argv[2] + "/host.txt") if l.strip()]
print("host :", host)
print("guest:", guest)
if not guest or guest != host:
    print("D7-probe4: FAIL (no guest lines or guest != host)"); sys.exit(1)
print("D7-probe4: guest == host (%d lines)" % len(host))
print("D7-PROBE4-GATE: PASS")
PY
