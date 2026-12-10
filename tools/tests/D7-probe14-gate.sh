#!/bin/bash
# D7 batch-14 gate: 12 sandbox constants left the true-missing set, gap fell
# from 4250, load-time stays 0, guest D7: lines match the host byte for byte.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/D7-probe14}
HOST=$OUT.host
cd "$ROOT" || exit 2
mkdir -p "$HOST"

clang -arch x86_64 -O2 -std=gnu17 -o "$HOST/D7probe14-host" "$HERE/D7-probe14.c" \
    2> "$HOST/host-build.log" || {
        echo "D7-probe14: host build failed (see $HOST/host-build.log)"; exit 2; }
"$HOST/D7probe14-host" > "$HOST/host.txt" 2>&1 || {
    echo "D7-probe14: host probe failed"; exit 2; }

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
mkdir -p "$BUILD/sysroot/usr/local/bin"
"$TOOLS/clang" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/local/bin/D7probe14" "$HERE/D7-probe14.c" \
    -L"$SDK/usr/lib/system" -L"$SDK/usr/lib" -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup \
    2> "$HOST/guest-build.log" || {
        echo "D7-probe14: guest build failed (see $HOST/guest-build.log)"; exit 2; }

python3 -I tools/tests/Y7-libsystem-audit.py "$BUILD/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "D7-probe14: audit failed (see $HOST/audit.log)"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
batch = ("_SANDBOX_EXTENSION_MACL_LEARNING", "_SANDBOX_EXTENSION_NOFOLLOW_ANY",
         "_SANDBOX_EXTENSION_NO_REPORT", "_SANDBOX_EXTENSION_NO_STORAGE_CLASS",
         "_SANDBOX_PROFILE_TYPE_AUTOBOX", "_SANDBOX_PROFILE_TYPE_BASTION",
         "_SANDBOX_PROFILE_TYPE_GLOBAL_OVERRIDE",
         "_SANDBOX_STORAGE_CLASS_GROUP_ANY",
         "_SANDBOX_STORAGE_CLASS_PROPERTY_ACCEPTS_USER_APPROVAL",
         "_SANDBOX_STORAGE_CLASS_PROPERTY_READ_RESTRICTED",
         "_SANDBOX_STORAGE_CLASS_PROPERTY_REPLACEMENT_RESTRICTED",
         "_SANDBOX_STORAGE_CLASS_PROPERTY_WRITE_RESTRICTED")
bad = [s for s in batch if s in missing]
if bad:
    print("D7-probe14: still missing: %s" % ", ".join(bad)); sys.exit(1)
gap = len(missing)
if gap > 4238:
    print("D7-probe14: gap %d !<= 4238 (start 4250)" % gap); sys.exit(1)
print("D7-probe14: export gap 4250 -> %d, 12 sandbox constants exported" % gap)
PY

bash "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/D7-probe14.serial.txt" \
    --stop-on 'D7R14END-42' > "$HOST/run.log" 2>&1 || {
        echo "D7-probe14: boot failed (see $HOST/run.log)"; exit 1; }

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
    print("D7-probe14: FAIL (no guest lines or guest != host)"); sys.exit(1)
print("D7-probe14: guest == host (%d lines)" % len(host))
print("D7-PROBE14-GATE: PASS")
PY
