#!/bin/bash
# D7 batch-5 gate: ten sandbox/XPC exports left the true-missing set, gap fell
# from 4311, load-time unresolved stays 0, and the guest probe's D7: lines
# match the host probe byte for byte.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/D7-probe5}
HOST=$OUT.host
cd "$ROOT" || exit 2
mkdir -p "$HOST"

clang -arch x86_64 -O2 -std=gnu17 -Wno-nonnull \
    -o "$HOST/D7probe5-host" "$HERE/D7-probe5.c" 2> "$HOST/host-build.log" || {
        echo "D7-probe5: host build failed (see $HOST/host-build.log)"; exit 2; }
"$HOST/D7probe5-host" > "$HOST/host.txt" 2>&1 || {
    echo "D7-probe5: host probe failed"; exit 2; }

BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
mkdir -p "$BUILD/sysroot/usr/local/bin"
"$TOOLS/clang" -O2 -std=gnu17 -Wno-nonnull --sysroot="$SDK" \
    -mmacos-version-min=10.15 -o "$BUILD/sysroot/usr/local/bin/D7probe5" \
    "$HERE/D7-probe5.c" -L"$SDK/usr/lib/system" -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup \
    2> "$HOST/guest-build.log" || {
        echo "D7-probe5: guest build failed (see $HOST/guest-build.log)"; exit 2; }

python3 -I tools/tests/Y7-libsystem-audit.py "$BUILD/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "D7-probe5: audit failed (see $HOST/audit.log)"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
batch = ("_SANDBOX_CHECK_NOFOLLOW", "_sandbox_container_path_for_pid",
         "_sandbox_extension_consume", "_sandbox_note",
         "_xpc_get_service_identifier_for_token",
         "_xpc_set_event_stream_handler", "_xpc_create_from_serialization",
         "_xpc_create_from_plist_with_string_cache",
         "_xpc_pipe_create_from_port", "_xpc_dictionary_set_fd")
bad = [s for s in batch if s in missing]
if bad:
    print("D7-probe5: still missing: %s" % ", ".join(bad)); sys.exit(1)
gap = len(missing)
if gap > 4301:
    print("D7-probe5: gap %d !<= 4301 (start 4311)" % gap); sys.exit(1)
print("D7-probe5: export gap 4311 -> %d, 10 batch-5 symbols exported" % gap)
PY

bash "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/D7-probe5.serial.txt" \
    --stop-on 'D7R5END-42' > "$HOST/run.log" 2>&1 || {
        echo "D7-probe5: boot failed (see $HOST/run.log)"; exit 1; }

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
    print("D7-probe5: FAIL (no guest lines or guest != host)"); sys.exit(1)
print("D7-probe5: guest == host (%d lines)" % len(host))
print("D7-PROBE5-GATE: PASS")
PY
