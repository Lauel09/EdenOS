#!/bin/bash
# D7 batch-1 gate: the eight new exports left the true-missing set, the true
# ABI gap dropped from 4346, load-time unresolved stays 0, and a guest probe
# prints exactly the same D7: lines as the same probe run on the Apple host.
# Host reference needs no bootslot; the boot is foreground via Y5-boot.sh.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/D7-probe}
HOST=$OUT.host		# xnu-boot.sh removes OUT; keep host refs beside it
cd "$ROOT" || exit 2
mkdir -p "$HOST"

# Host reference: same probe source, Apple SDK.
clang -arch x86_64 -O2 -std=gnu17 -o "$HOST/D7probe-host" "$HERE/D7-probe.c" -ldl \
    2> "$HOST/host-build.log" || {
        echo "D7-probe: host probe build failed (see $HOST/host-build.log)"; exit 2; }
"$HOST/D7probe-host" > "$HOST/host.txt" 2>&1 || {
    echo "D7-probe: host probe failed"; exit 2; }

# Guest probe: cross clang into the private sysroot.
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
mkdir -p "$BUILD/sysroot/usr/local/bin"
"$TOOLS/clang" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/local/bin/D7probe" "$HERE/D7-probe.c" \
    -L"$SDK/usr/lib/system" -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup \
    2> "$HOST/guest-build.log" || {
        echo "D7-probe: guest probe build failed (see $HOST/guest-build.log)"; exit 2; }

# Export audit: every batch-1 symbol left the missing set; gap dropped.
python3 -I tools/tests/Y7-libsystem-audit.py "$BUILD/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "D7-probe: audit failed (see $HOST/audit.log)"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
batch = ("_sbrk", "_sigaltstack", "_os_variant_is_basesystem",
         "_os_boot_mode_query", "_XPC_COALITION_INFO_KEY_NAME",
         "_XPC_COALITION_INFO_KEY_BUNDLE_IDENTIFIER",
         "_xpc_string_create_no_copy", "_xpc_copy_entitlement_for_self")
bad = [s for s in batch if s in missing]
if bad:
    print("D7-probe: still missing: %s" % ", ".join(bad)); sys.exit(1)
gap = len(missing)
if gap > 4338:
    print("D7-probe: gap %d !<= 4338 (start 4346)" % gap); sys.exit(1)
print("D7-probe: export gap 4346 -> %d, 8 batch-1 symbols exported" % gap)
PY

bash "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/D7-probe.serial.txt" \
    --stop-on 'D7RUNEND-42' > "$HOST/run.log" 2>&1 || {
        echo "D7-probe: boot failed (see $HOST/run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$HOST" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
guest = [l for l in lines if l.startswith("D7:")]
host = [l.strip() for l in open(sys.argv[2] + "/host.txt") if l.strip()]
print("host :", host)
print("guest:", guest)
if not guest:
    print("D7-probe: no D7: lines in serial log"); sys.exit(1)
if guest != host:
    print("D7-probe: FAIL guest != host"); sys.exit(1)
print("D7-probe: guest == host (%d lines)" % len(host))
print("D7-PROBE-GATE: PASS")
PY
