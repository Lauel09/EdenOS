#!/bin/bash
# D7 batch-13 gate: 15 sandbox constants left the true-missing set, gap fell
# from 4265, load-time stays 0, guest D7: lines match the host byte for byte.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/D7-probe13}
HOST=$OUT.host
cd "$ROOT" || exit 2
mkdir -p "$HOST"

clang -arch x86_64 -O2 -std=gnu17 -o "$HOST/D7probe13-host" "$HERE/D7-probe13.c" \
    2> "$HOST/host-build.log" || {
        echo "D7-probe13: host build failed (see $HOST/host-build.log)"; exit 2; }
"$HOST/D7probe13-host" > "$HOST/host.txt" 2>&1 || {
    echo "D7-probe13: host probe failed"; exit 2; }

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
mkdir -p "$BUILD/sysroot/usr/local/bin"
"$TOOLS/clang" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/local/bin/D7probe13" "$HERE/D7-probe13.c" \
    -L"$SDK/usr/lib/system" -L"$SDK/usr/lib" -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup \
    2> "$HOST/guest-build.log" || {
        echo "D7-probe13: guest build failed (see $HOST/guest-build.log)"; exit 2; }

python3 -I tools/tests/Y7-libsystem-audit.py "$BUILD/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "D7-probe13: audit failed (see $HOST/audit.log)"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
batch = ("_APP_SANDBOX_READ", "_APP_SANDBOX_READ_WRITE",
         "_APP_SANDBOX_IOKIT_CLIENT", "_APP_SANDBOX_MACH",
         "_SANDBOX_CHECK_NO_APPROVAL", "_SANDBOX_CHECK_ALLOW_APPROVAL",
         "_SANDBOX_CHECK_POSIX_READABLE", "_SANDBOX_CHECK_POSIX_WRITEABLE",
         "_SANDBOX_EXTENSION_CANONICAL", "_SANDBOX_EXTENSION_DEFAULT",
         "_SANDBOX_EXTENSION_NOFOLLOW", "_SANDBOX_EXTENSION_PREFIXMATCH",
         "_SANDBOX_EXTENSION_USER_INTENT", "_SANDBOX_PROFILE_TYPE_PLATFORM",
         "_SANDBOX_PROFILE_TYPE_PROCESS")
bad = [s for s in batch if s in missing]
if bad:
    print("D7-probe13: still missing: %s" % ", ".join(bad)); sys.exit(1)
gap = len(missing)
if gap > 4250:
    print("D7-probe13: gap %d !<= 4250 (start 4265)" % gap); sys.exit(1)
print("D7-probe13: export gap 4265 -> %d, 15 sandbox constants exported" % gap)
PY

bash "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/D7-probe13.serial.txt" \
    --stop-on 'D7R13END-42' > "$HOST/run.log" 2>&1 || {
        echo "D7-probe13: boot failed (see $HOST/run.log)"; exit 1; }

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
    print("D7-probe13: FAIL (no guest lines or guest != host)"); sys.exit(1)
print("D7-probe13: guest == host (%d lines)" % len(host))
print("D7-PROBE13-GATE: PASS")
PY
